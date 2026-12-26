#include "audio/engine.h"
#include "core/cover.h"
#include "core/text.h"
#include "miniaudio.h"
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#endif

namespace va {
using clock_type = std::chrono::steady_clock;
constexpr size_t kChunk = 1024;

static int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(clock_type::now().time_since_epoch()).count();
}
void Engine::heartbeat() { beat_.store(now_ms(), std::memory_order_relaxed); }

// Un archivo abierto más una cola de adelanto: permite fundir el final sin conocer la duración.
struct Engine::Deck {
    ma_decoder dec{};
    bool open = false, eof = false;
    std::vector<float> ahead;
    size_t head = 0; // muestras ya consumidas de ahead
    uint64_t played = 0;
    double duration = 0;
    TrackInfo info;
    size_t id = SIZE_MAX;

    ~Deck() { if (open) ma_decoder_uninit(&dec); }
    bool load(const Track& t) {
        ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 2, kRate);
#ifdef _WIN32
        open = ma_decoder_init_file_w(t.path.c_str(), &c, &dec) == MA_SUCCESS;
#else
        open = ma_decoder_init_file(t.path.c_str(), &c, &dec) == MA_SUCCESS;
#endif
        if (!open) return false;
        info = t.info;
        id = t.id;
        duration = estimate_duration(t.path);
        ma_uint64 len = 0;
        if (duration <= 0 && lower_ascii(path_to_utf8(t.path.extension())) != ".mp3" // en MP3 obligaría a leerlo entero
            && ma_decoder_get_length_in_pcm_frames(&dec, &len) == MA_SUCCESS)
            duration = double(len) / kRate;
        return true;
    }
    size_t available() const { return (ahead.size() - head) / 2; }
    void fill(size_t frames) {
        if (eof || available() >= frames) return;
        ahead.erase(ahead.begin(), ahead.begin() + std::ptrdiff_t(head));
        head = 0;
        while (!eof && ahead.size() / 2 < frames) {
            const size_t at = ahead.size();
            ahead.resize(at + 4096 * 2);
            ma_uint64 got = 0;
            const ma_result r = ma_decoder_read_pcm_frames(&dec, ahead.data() + at, 4096, &got);
            ahead.resize(at + size_t(got) * 2);
            for (size_t i = at; i < ahead.size(); ++i) // un WAV en coma flotante puede traer NaN
                ahead[i] = std::isfinite(ahead[i]) ? std::clamp(ahead[i], -1.0f, 1.0f) : 0.0f;
            if (r != MA_SUCCESS || got == 0) eof = true;
        }
    }
    size_t take(float* out, size_t frames) {
        const size_t n = std::min(frames, available());
        std::memcpy(out, ahead.data() + head, n * 8);
        head += n * 2;
        played += n;
        return n;
    }
};

struct Engine::Device {
    ma_context ctx{};
    ma_device dev{};
    bool ctx_ok = false, dev_ok = false;
    std::atomic<bool> lost{false}, closing{false};
    Engine* engine = nullptr;

    ~Device() {
        closing = true;
        if (dev_ok) ma_device_uninit(&dev);
        if (ctx_ok) ma_context_uninit(&ctx);
    }
    bool start(Engine* e) {
        engine = e;
#ifdef _WIN32
        const ma_backend b[] = {ma_backend_wasapi}; // modo compartido: respeta el mezclador de Windows
        ctx_ok = ma_context_init(b, 1, nullptr, &ctx) == MA_SUCCESS;
#else
        ctx_ok = ma_context_init(nullptr, 0, nullptr, &ctx) == MA_SUCCESS;
#endif
        if (!ctx_ok) return false;
        ma_device_config c = ma_device_config_init(ma_device_type_playback);
        c.playback.format = ma_format_f32;
        c.playback.channels = 2;
        c.sampleRate = kRate;
        c.periodSizeInMilliseconds = 10;
        c.pUserData = this;
        c.dataCallback = [](ma_device* d, void* out, const void*, ma_uint32 n) {
            static_cast<Device*>(d->pUserData)->engine->render(static_cast<float*>(out), n);
        };
        c.notificationCallback = [](const ma_device_notification* n) {
            auto* self = static_cast<Device*>(n->pDevice->pUserData);
            if (n->type == ma_device_notification_type_stopped && !self->closing) self->lost = true;
        };
        dev_ok = ma_device_init(&ctx, &c, &dev) == MA_SUCCESS;
        return dev_ok && ma_device_start(&dev) == MA_SUCCESS;
    }
};

Engine::Engine(bool open_device) : mix_(kChunk * 2), tmp_(kChunk * 2), open_device_(open_device) {
    thread_ = std::thread([this] { run(); });
}

Engine::~Engine() { stop(); }

void Engine::stop() {
    quit_ = true;
    { std::lock_guard l(mu_); }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Engine::post(std::function<void()> f, bool droppable) {
    {
        std::lock_guard l(mu_);
        if (droppable && queue_.size() >= 8) return; // solo se descartan saltos repetidos
        queue_.push_back(std::move(f));
    }
    cv_.notify_one();
}

void Engine::set_library(std::filesystem::path dir, std::string list) {
    post([this, d = std::move(dir), l = std::move(list)] { dir_ = d; list_name_ = l; load(); });
}
void Engine::select_list(std::string name) {
    post([this, n = std::move(name)] {
        if (!find_list(n)) return;
        list_name_ = n;
        const size_t before = cur_id_;
        apply_list();
        const Track* t = list_.current();
        if (!t) note("La lista está vacía");
        else if (!cur_ || t->id != before) begin(open_current(1)); // si la canción ya está en la lista, sigue sonando
    }, true);
}
void Engine::edit_list(std::string name, bool add) {
    post([this, n = std::move(name), add] {
        TrackList* l = find_list(n);
        if (!l || !cur_ || cur_id_ >= lib_.tracks.size()) return;
        if (!l->editable) { note("Solo se pueden cambiar las listas .m3u8"); return; }
        const auto at = std::find(l->items.begin(), l->items.end(), cur_id_);
        const bool has = at != l->items.end();
        if (has == add) { note(add ? "Ya estaba en " + n : "No estaba en " + n); return; }
        const Track& t = lib_.tracks[cur_id_];
        if (!(add ? m3u_add(l->file, t) : m3u_remove(l->file, t.path))) { note("No se pudo guardar " + n); return; }
        if (add) l->items.push_back(cur_id_);
        else std::erase(l->items, cur_id_);
        note((add ? "Añadida a " : "Quitada de ") + n);
        if (n == list_name_ && !l->items.empty()) apply_list();
        else publish_lists();
    }, true);
}
void Engine::create_list() {
    post([this] {
        if (!cur_ || cur_id_ >= lib_.tracks.size()) { note("Pon una canción para empezar la lista"); return; }
        const auto f = free_list_name(dir_);
        if (f.empty() || !m3u_add(f, lib_.tracks[cur_id_])) { note("No se pudo crear la lista"); return; }
        TrackList l{path_to_utf8(f.stem()), f, {cur_id_}, true};
        while (find_list(l.name)) l.name += " (lista)";
        note("Creada " + l.name);
        lib_.lists.push_back(std::move(l));
        publish_lists();
    }, true);
}
ListInfos Engine::lists() const {
    std::lock_guard l(mu_);
    return lists_;
}
void Engine::set_shuffle(bool on) { post([this, on] { list_.set_shuffle(on); }); }
void Engine::set_crossfade_ms(int ms) {
    post([this, ms] { crossfade_frames_ = int(int64_t(std::clamp(ms, 0, 8000)) * kRate / 1000); });
}
void Engine::next() { post([this] { handle(Cmd::Next); }, true); }
void Engine::prev() { post([this] { handle(Cmd::Prev); }, true); }

void Engine::set_playing(bool on) {
    if (playing_.exchange(on) == on) return;
    { std::lock_guard l(mu_); }
    cv_.notify_one();
}

EngineStatus Engine::status() const {
    std::lock_guard l(mu_);
    return status_;
}
void Engine::status(EngineStatus& out) const {
    std::lock_guard l(mu_);
    out = status_;
}

void Engine::render(float* out, uint32_t frames) {
    // El fundido de pausa consume audio; una vez en silencio se conserva lo que queda en la cola.
    bool want = playing_.load(std::memory_order_relaxed);
    // Si el juego deja de avanzar (pausa, carga) el latido se detiene y la radio calla sola.
    const int64_t beat = beat_.load(std::memory_order_relaxed);
    if (beat && now_ms() - beat > 1500) want = false;
    if (!want && fade_ <= 0) {
        std::memset(out, 0, size_t(frames) * 8);
        spatial_.process(out, frames, volume_);
        return;
    }
    const size_t got = ring_.read(out, frames);
    if (got < frames) {
        std::memset(out + got * 2, 0, (frames - got) * 8);
        if (want) underruns_.fetch_add(1, std::memory_order_relaxed);
    }
    constexpr float step = 1.0f / (0.12f * kRate);
    for (uint32_t i = 0; i < frames; ++i) {
        fade_ = clamp01(fade_ + (want ? step : -step));
        out[i * 2] *= fade_;
        out[i * 2 + 1] *= fade_;
    }
    spatial_.process(out, frames, volume_);
}

std::unique_ptr<Engine::Deck> Engine::open_current(int direction) {
    // Salta archivos dañados sin quedarse en bucle si todos fallan.
    const size_t tries = std::min<size_t>(list_.size(), 50);
    for (size_t i = 0; i < tries && !quit_; ++i) {
        auto d = std::make_unique<Deck>();
        if (d->load(*list_.current())) {
            d->fill(4096);
            if (d->available()) return d;
        }
        direction < 0 ? list_.prev() : list_.next();
    }
    std::lock_guard l(mu_);
    status_.error = list_.size() ? "No se pudo abrir ningún archivo" : "No hay música en la carpeta";
    return nullptr;
}

void Engine::begin(std::unique_ptr<Deck> d) {
    if (!d) return;
    if (cur_ && out_deck_) // cambio en mitad de un fundido: se hornea lo que quedaba para no cortar en seco
        for (size_t i = 0; fade_pos_ + i < fade_len_ && i < std::min(cur_->available(), out_deck_->available()); ++i) {
            const float x = float(fade_pos_ + i) / float(fade_len_) * 1.57079633f, gi = std::sin(x), go = std::cos(x);
            for (size_t c = 0; c < 2; ++c) {
                float& v = cur_->ahead[cur_->head + i * 2 + c];
                v = std::clamp(v * gi + out_deck_->ahead[out_deck_->head + i * 2 + c] * go, -1.0f, 1.0f);
            }
        }
    out_deck_ = std::move(cur_);
    cur_ = std::move(d);
    fade_pos_ = 0;
    fade_len_ = out_deck_ ? std::min<size_t>(size_t(crossfade_frames_), out_deck_->available()) : 0;
    cur_->fill(size_t(crossfade_frames_) + kChunk);
    if (cur_->eof) fade_len_ = std::min(fade_len_, cur_->available() / 2); // canción más corta que el fundido
    if (!fade_len_) out_deck_.reset();
    cur_id_ = cur_->id;
    publish_lists();
    load_cover();
    std::lock_guard l(mu_);
    status_.track = cur_->info;
    status_.duration = cur_->duration;
    status_.position = 0;
    status_.index = list_.position() + 1;
    status_.count = list_.size();
    status_.has_track = true;
    status_.error.clear();
    ++status_.serial;
}

void Engine::load_cover() {
    Cover c = want_cover_ && cur_ && cur_id_ < lib_.tracks.size() ? read_cover(lib_.tracks[cur_id_].path) : nullptr;
    std::lock_guard l(mu_);
    status_.cover = std::move(c);
}

void Engine::want_cover(bool on) {
    post([this, on] {
        if (want_cover_ == on) return;
        want_cover_ = on;
        load_cover();
    });
}

TrackList* Engine::find_list(const std::string& name) {
    for (auto& l : lib_.lists)
        if (l.name == name) return &l;
    return nullptr;
}

void Engine::note(std::string text) {
    std::lock_guard l(mu_);
    status_.note = std::move(text);
    ++status_.note_serial;
}

void Engine::publish_lists() {
    auto v = std::make_shared<std::vector<ListInfo>>();
    for (auto& l : lib_.lists)
        v->push_back({l.name, l.items.size(), l.editable, std::find(l.items.begin(), l.items.end(), cur_id_) != l.items.end()});
    std::lock_guard l(mu_);
    lists_ = std::move(v);
}

void Engine::apply_list() {
    TrackList* l = find_list(list_name_);
    if (!l && !lib_.lists.empty()) { l = &lib_.lists[0]; list_name_ = l->name; }
    std::vector<Track> v;
    if (l)
        for (size_t i : l->items) v.push_back(lib_.tracks[i]);
    list_.set_tracks(std::move(v));
    publish_lists();
    std::lock_guard g(mu_);
    status_.list = list_name_;
    status_.count = list_.size();
    status_.index = list_.size() ? list_.position() + 1 : 0;
}

void Engine::load() {
    { std::lock_guard l(mu_); status_.scanning = true; }
    // Los identificadores cambian al volver a buscar: la canción que suena se reconoce por su ruta.
    const std::filesystem::path playing = cur_id_ < lib_.tracks.size() ? lib_.tracks[cur_id_].path : std::filesystem::path{};
    lib_ = load_library(dir_, quit_);
    cur_id_ = SIZE_MAX;
    for (auto& t : lib_.tracks)
        if (!playing.empty() && t.path == playing) cur_id_ = t.id;
    if (cur_) cur_->id = cur_id_;
    apply_list();
    const bool empty = list_.size() == 0;
    {
        std::lock_guard l(mu_);
        status_.scanning = false;
        status_.error = empty ? "No hay música en la carpeta" : "";
        if (empty) { status_.has_track = false; status_.track = {}; }
    }
    if (empty) { cur_.reset(); out_deck_.reset(); cur_id_ = SIZE_MAX; }
    else if (!cur_) begin(open_current(1));
}

void Engine::handle(Cmd c) {
    if (!list_.size()) return;
    // "Anterior" reinicia la canción si ya lleva más de 3 s, como en cualquier reproductor.
    if (c == Cmd::Prev && cur_ && cur_->played > 3 * kRate) {
        begin(open_current(-1));
        return;
    }
    c == Cmd::Next ? list_.next() : list_.prev();
    begin(open_current(c == Cmd::Next ? 1 : -1));
}

// Añade un bloque a la cola. false si no hay sitio o no hay nada que tocar.
bool Engine::produce() {
    if (!cur_ || ring_.writable() < kChunk) return false;
    cur_->fill(size_t(crossfade_frames_) + kChunk);
    if (cur_->eof && !out_deck_) {
        const size_t left = cur_->available(), total = size_t(cur_->played) + left;
        if (left <= std::min(size_t(crossfade_frames_), total / 2)) {
            list_.next();
            auto d = open_current(1);
            if (!d) { cur_.reset(); std::lock_guard l(mu_); status_.has_track = false; return false; }
            begin(std::move(d));
        }
    }
    const size_t n = cur_->take(mix_.data(), kChunk);
    if (n == 0) { // la canción entrante acabó antes que el fundido: en la siguiente vuelta avanza
        const bool again = out_deck_ != nullptr;
        out_deck_.reset();
        return again;
    }
    if (out_deck_) {
        const size_t m = out_deck_->take(tmp_.data(), std::min(n, fade_len_ - fade_pos_));
        for (size_t i = 0; i < m; ++i) {
            const float x = float(fade_pos_ + i) / float(fade_len_) * 1.57079633f, gi = std::sin(x), go = std::cos(x);
            for (int c = 0; c < 2; ++c) {
                float& s = mix_[i * 2 + size_t(c)];
                s = std::clamp(s * gi + tmp_[i * 2 + size_t(c)] * go, -1.0f, 1.0f);
            }
        }
        fade_pos_ += m;
        if (m < n || fade_pos_ >= fade_len_) out_deck_.reset();
    }
    ring_.write(mix_.data(), n);
    std::lock_guard l(mu_);
    status_.position = std::max(0.0, (double(cur_->played) - double(ring_.readable())) / kRate);
    return true;
}

void Engine::update_device() {
    if (!open_device_) return;
    const auto now = clock_type::now();
    if (device_ && device_->lost) { device_.reset(); retry_at_ = now + std::chrono::seconds(1); }
    if (playing_) {
        idle_since_ = {};
        if (!device_ && cur_ && now >= retry_at_) {
            device_ = std::make_unique<Device>();
            const bool ok = device_->start(this);
            if (!ok) { device_.reset(); retry_at_ = now + std::chrono::seconds(3); }
            std::lock_guard l(mu_);
            status_.error = ok ? "" : "No hay dispositivo de audio";
        }
    } else if (device_) { // tras 5 s en pausa se libera el dispositivo: coste cero en reposo
        if (idle_since_ == clock_type::time_point{}) idle_since_ = now;
        else if (now - idle_since_ > std::chrono::seconds(5)) device_.reset();
    }
}

void Engine::run() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
#endif
    while (!quit_) {
        std::function<void()> job;
        {
            std::unique_lock l(mu_);
            auto ready = [&] { return quit_ || !queue_.empty(); };
            const bool stuck = playing_ && !cur_ && list_.size(); // unidad desconectada, archivos movidos...
            if (!ready()) {
                if (playing_ && cur_) cv_.wait_for(l, std::chrono::milliseconds(open_device_ ? 40 : 1));
                else if (device_ || stuck) cv_.wait_for(l, std::chrono::seconds(1));
                else cv_.wait(l, [&] { return ready() || (playing_ && (cur_ || list_.size())); });
            }
            if (quit_) break;
            if (!queue_.empty()) { job = std::move(queue_.front()); queue_.pop_front(); }
        }
        try {
            if (job) job();
            if (playing_ && !cur_ && list_.size() && clock_type::now() >= reopen_at_) {
                reopen_at_ = clock_type::now() + std::chrono::seconds(3);
                begin(open_current(1));
            }
            if (playing_ || ring_.readable() == 0)
                while (!quit_ && produce()) {}
            update_device();
        } catch (const std::exception& e) {
            cur_.reset();
            out_deck_.reset();
            list_.next(); // la canción que ha fallado no se reintenta de inmediato
            reopen_at_ = clock_type::now() + std::chrono::seconds(3);
            std::lock_guard l(mu_);
            status_.scanning = false;
            status_.error = e.what();
        }
    }
    device_.reset(); // primero se detiene el hilo de audio
    cur_.reset();
    out_deck_.reset();
}

} // namespace va
