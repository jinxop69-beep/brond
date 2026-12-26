#include "audio/engine.h"
#include "core/cover.h"
#include "core/text.h"
#include "miniaudio.h"
#include <chrono>
#include <utility>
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
    size_t id = kNone;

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
    bool seek(double seconds) {
        const uint64_t at = uint64_t(std::max(0.0, seconds) * kRate);
        if (ma_decoder_seek_to_pcm_frame(&dec, at) != MA_SUCCESS) return false;
        ahead.clear();
        head = 0;
        eof = false;
        played = at;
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
    desk_thread_ = std::thread([this] { run_desk(); });
    thread_ = std::thread([this] { run(); });
}

Engine::~Engine() { stop(); }

void Engine::stop() {
    quit_ = true;
    { std::lock_guard l(mu_); }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join(); // su última tarea es encargar que se guarde la sesión
    desk_quit_ = true;
    { std::lock_guard l(desk_mu_); }
    desk_cv_.notify_all();
    if (desk_thread_.joinable()) desk_thread_.join();
}

void Engine::post(std::function<void()> f, bool droppable) {
    {
        std::lock_guard l(mu_);
        if (droppable && queue_.size() >= 8) return; // solo se descartan saltos repetidos
        queue_.push_back(std::move(f));
    }
    cv_.notify_one();
}

// ---- Disco ------------------------------------------------------------------------------------

void Engine::desk(std::function<void()> f) {
    { std::lock_guard l(desk_mu_); desk_jobs_.push_back(std::move(f)); }
    desk_cv_.notify_one();
}

void Engine::run_desk() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
    for (;;) {
        std::function<void()> f;
        {
            std::unique_lock l(desk_mu_);
            const auto ready = [&] { return desk_quit_ || !desk_jobs_.empty(); };
            if (retired_.empty()) desk_cv_.wait(l, ready);
            else desk_cv_.wait_for(l, std::chrono::seconds(2), ready);
            if (!desk_jobs_.empty()) { f = std::move(desk_jobs_.front()); desk_jobs_.pop_front(); }
            else if (desk_quit_) return; // antes de salir se termina lo encargado
        }
        try { if (f) f(); } catch (...) {} // sin memoria o disco: lo que había sigue valiendo
        std::erase_if(retired_, [](auto& p) { return p.use_count() == 1; });
    }
}

void Engine::shelve(LibraryPtr lib, const Session* resume) {
    if (shelf_) retired_.push_back(shelf_);
    shelf_ = lib;
    { std::lock_guard l(mu_); shown_ = lib; }
    post([this, lib = std::move(lib), again = resume != nullptr, s = resume ? *resume : Session{}] { adopt(lib, again ? &s : nullptr); });
}

void Engine::edit(std::function<bool(Library&, std::string&)> f) {
    desk([this, f = std::move(f)] {
        if (!shelf_) return;
        auto next = std::make_shared<Library>(*shelf_);
        std::string text;
        if (f(*next, text)) {
            next->refresh_favorites();
            shelve(std::move(next), nullptr);
        }
        if (!text.empty()) note(std::move(text));
    });
}

static TrackList* editable(Library& lib, const std::string& name, std::string& text) {
    for (auto& l : lib.lists) if (l.name == name) {
        if (!l.editable) text = "Solo se pueden cambiar las listas .m3u8";
        return l.editable ? &l : nullptr;
    }
    text = "Esa lista ya no existe";
    return nullptr;
}

// Añade a lib una lista recién creada en disco.
static TrackList& adopt_file(Library& lib, const std::filesystem::path& f) {
    TrackList l{path_to_utf8(f.stem()), f, {}, true};
    while (lib.list(l.name)) l.name += " (lista)";
    lib.lists.push_back(std::move(l));
    return lib.lists.back();
}

void Engine::set_library(Path dir, std::string key, Path state) {
    { std::lock_guard l(mu_); status_.scanning = true; }
    post([this, k = std::move(key)] { key_ = k; });
    desk([this, d = std::move(dir), s = std::move(state)] {
        if (!s.empty()) state_ = s;
        Session resume;
        const bool first = !restored_ && !state_.empty();
        if (first) {
            resume = read_session(state_ / "sesion.txt");
            auto h = std::make_shared<std::vector<Played>>(read_history(state_ / "historial.txt"));
            std::lock_guard l(mu_);
            history_ = std::move(h);
        }
        restored_ = true;
        LibraryPtr lib;
        try { lib = std::make_shared<Library>(load_library(d, quit_, shelf_ && shelf_->dir == d ? shelf_.get() : nullptr)); }
        catch (...) { post([this] { std::lock_guard l(mu_); status_.scanning = false; }); throw; }
        if (shelf_ && lib->epoch <= shelf_->epoch) { auto again = std::make_shared<Library>(*lib); again->epoch = shelf_->epoch + 1; lib = std::move(again); }
        shelve(std::move(lib), first ? &resume : nullptr);
    });
}

void Engine::toggle_favorite(Path song) {
    edit([p = std::move(song)](Library& lib, std::string& text) {
        const size_t id = lib.find(p);
        if (id == kNone) return false;
        TrackList* l = nullptr;
        for (auto& x : lib.lists) if (is_favorites(x)) l = &x;
        if (!l) {
            const auto f = lib.dir / (std::string(kFavorites) + ".m3u8");
            if (!m3u_create(f)) { text = "No se pudo crear la lista de favoritos"; return false; }
            l = &adopt_file(lib, f);
        }
        const bool had = lib.favorite[id];
        if (!(had ? m3u_remove(l->file, p) : m3u_add(l->file, lib.tracks[id]))) { text = "No se pudo guardar en Favoritos"; return true; }
        if (had) std::erase(l->items, id); else l->items.push_back(id);
        text = had ? "Quitada de Favoritos" : "Añadida a Favoritos";
        return true;
    });
}

void Engine::create_list(std::string name, Path song) {
    edit([n = std::move(name), p = std::move(song)](Library& lib, std::string& text) {
        const std::string safe = safe_file_name(n);
        if (!n.empty() && safe.empty()) { text = "Ese nombre no vale"; return false; }
        const auto f = safe.empty() ? free_list_name(lib.dir) : lib.dir / path_from_utf8(safe + ".m3u8");
        std::error_code ec;
        if (std::filesystem::exists(f, ec)) { text = "Ya existe " + safe; return false; }
        if (f.empty() || !m3u_create(f)) { text = "No se pudo crear la lista"; return false; }
        TrackList& l = adopt_file(lib, f);
        text = "Creada " + l.name;
        if (const size_t id = lib.find(p); id != kNone && m3u_add(f, lib.tracks[id])) l.items.push_back(id);
        return true;
    });
}

void Engine::edit_list(std::string name, Path song, bool add) {
    edit([n = std::move(name), p = std::move(song), add](Library& lib, std::string& text) {
        const size_t id = lib.find(p);
        TrackList* l = id == kNone ? nullptr : editable(lib, n, text);
        if (!l) return false;
        const bool has = std::find(l->items.begin(), l->items.end(), id) != l->items.end();
        if (has == add) { text = add ? "Ya estaba en " + n : "No estaba en " + n; return false; }
        if (!(add ? m3u_add(l->file, lib.tracks[id]) : m3u_remove(l->file, p))) { text = "No se pudo guardar " + n; return false; }
        if (add) l->items.push_back(id); else std::erase(l->items, id);
        text = (add ? "Añadida a " : "Quitada de ") + n;
        return true;
    });
}

void Engine::move_in_list(std::string name, Path song, int dir) {
    edit([n = std::move(name), p = std::move(song), dir](Library& lib, std::string& text) {
        const size_t id = lib.find(p);
        TrackList* l = id == kNone ? nullptr : editable(lib, n, text);
        if (!l) return false;
        const auto at = std::find(l->items.begin(), l->items.end(), id);
        if (at == l->items.end() || (dir < 0 ? at == l->items.begin() : at + 1 == l->items.end())) return false;
        if (!m3u_move(l->file, p, dir)) { text = "No se pudo guardar " + n; return false; }
        std::iter_swap(at, dir < 0 ? at - 1 : at + 1);
        return true;
    });
}

void Engine::rename_list(std::string name, std::string to) {
    edit([this, n = std::move(name), to = std::move(to)](Library& lib, std::string& text) {
        TrackList* l = editable(lib, n, text);
        const std::string safe = safe_file_name(to);
        if (!l) return false;
        if (safe.empty()) { text = "Ese nombre no vale"; return false; }
        const auto f = l->file.parent_path() / path_from_utf8(safe + ".m3u8");
        std::error_code ec;
        if (std::filesystem::exists(f, ec) || lib.list(safe)) { text = "Ya existe " + safe; return false; }
        std::filesystem::rename(l->file, f, ec);
        if (ec) { text = "No se pudo cambiar el nombre"; return false; }
        l->file = f;
        l->name = safe;
        post([this, n, safe] { if (key_ == n) key_ = safe; }); // llega antes que la biblioteca nueva
        text = "Ahora se llama " + safe;
        return true;
    });
}

void Engine::delete_list(std::string name) {
    edit([n = std::move(name)](Library& lib, std::string& text) {
        TrackList* l = editable(lib, n, text);
        if (!l) return false;
        Path keep = l->file;
        keep += ".bak";
        std::error_code ec;
        std::filesystem::rename(l->file, keep, ec);
        if (ec) { text = "No se pudo eliminar " + n; return false; }
        lib.lists.erase(lib.lists.begin() + (l - lib.lists.data()));
        text = "Eliminada " + n + ". Queda una copia .bak";
        return true;
    });
}

void Engine::clear_history() {
    desk([this] {
        { std::lock_guard l(mu_); history_ = std::make_shared<std::vector<Played>>(); }
        if (!state_.empty()) write_history(state_ / "historial.txt", {});
        note("Historial borrado");
    });
}

void Engine::search(std::string query) {
    const uint32_t ticket = ++search_ticket_;
    desk([this, ticket, q = std::move(query)] {
        if (ticket != search_ticket_ || !shelf_) return; // ya se ha escrito otra letra
        auto h = std::make_shared<const Hits>(search_library(shelf_, q));
        std::lock_guard l(mu_);
        hits_ = std::move(h);
    });
}

void Engine::want_art(Path song) {
    const uint32_t ticket = ++art_ticket_;
    if (song.empty()) { std::lock_guard l(mu_); art_ = nullptr; art_of_.clear(); return; }
    desk([this, ticket, p = std::move(song)] {
        if (ticket != art_ticket_) return;
        Cover c = read_cover(p);
        std::lock_guard l(mu_);
        if (ticket == art_ticket_) { art_ = std::move(c); art_of_ = p; }
    });
}

Cover Engine::art(const Path& song) const {
    std::lock_guard l(mu_);
    return art_of_ == song ? art_ : nullptr;
}
LibraryPtr Engine::library() const { std::lock_guard l(mu_); return shown_; }
std::shared_ptr<const Upcoming> Engine::upcoming() const { std::lock_guard l(mu_); return upcoming_; }
HistoryPtr Engine::history() const { std::lock_guard l(mu_); return history_; }
std::shared_ptr<const Hits> Engine::hits() const { std::lock_guard l(mu_); return hits_; }

void Engine::note(std::string text) {
    std::lock_guard l(mu_);
    status_.note = std::move(text);
    ++status_.note_serial;
}

// ---- Órdenes para el hilo de sonido -----------------------------------------------------------

void Engine::play(std::string key, Path song) {
    post([this, k = std::move(key), p = std::move(song)] {
        if (!lib_) return;
        const auto* items = lib_->resolve(k);
        const size_t id = p.empty() ? kNone : lib_->find(p);
        if (!p.empty() && id == kNone) { note("Esa canción ya no está"); return; }
        if (!items || (id != kNone && std::find(items->begin(), items->end(), id) == items->end())) { items = &lib_->lists[0].items; key_ = lib_->lists[0].name; }
        else key_ = k;
        if (items->empty()) { note("La lista está vacía"); return; }
        list_.set(*items);
        if (id != kNone && !list_.jump(id)) { list_.set({id}); } // canción de fuera de la carpeta de música
        from_queue_ = ended_ = last_ = cueing_ = false;
        { std::lock_guard l(mu_); status_.list = key_; }
        begin(open_list(1), short_fade());
    });
}
void Engine::skip(int dir) {
    if (!list_.size() && user_queue_.empty()) return;
    cueing_ = ended_ = last_ = false;
    // "Anterior" reinicia la canción si ya lleva más de 3 s, como en cualquier reproductor.
    if (dir < 0 && cur_ && cur_->played > 3 * kRate && cur_id_ != kNone) begin(open(cur_id_), short_fade());
    else begin(pick(dir, true), short_fade());
}
void Engine::next() { post([this] { skip(1); }, true); }
void Engine::prev() { post([this] { skip(-1); }, true); }
void Engine::replay() { post([this] { ended_ = false; }, true); }

void Engine::seek(double seconds) {
    if (!std::isfinite(seconds)) return;
    post([this, seconds] {
        if (!cur_ || cur_id_ == kNone) return;
        const double end = cur_->duration > 0 ? cur_->duration - 1 : 1e9;
        cue(cur_id_, std::clamp(seconds, 0.0, std::max(0.0, end)), false);
    });
}

// Buscar un punto de un MP3 largo obliga a recorrerlo: lo hace el otro hilo y mientras tanto sigue sonando.
void Engine::cue(size_t id, double at, bool fresh) {
    const uint32_t ticket = ++seek_ticket_;
    if (fresh) cueing_ = true;
    desk([this, ticket, id, at, fresh, t = lib_->tracks[id], lib = lib_] {
        auto d = std::make_shared<std::unique_ptr<Deck>>();
        if (ticket == seek_ticket_ && !quit_) try {
            *d = std::make_unique<Deck>();
            if (!(*d)->load(t) || !(*d)->seek(at)) d->reset();
            else if ((*d)->fill(4096); !(*d)->available()) d->reset();
        } catch (...) { d->reset(); }
        post([this, ticket, id, fresh, lib, d] {
            if (ticket != seek_ticket_) return;
            if (fresh) {
                if (!std::exchange(cueing_, false) || cur_) return; // el jugador ya ha elegido otra cosa
                if (lib != lib_ && lib->epoch != lib_->epoch) { begin(open_list(1), 0); return; }
                begin(*d ? std::move(*d) : open_list(1), 0);
            } else if (*d && cur_ && cur_id_ == id && lib->epoch == lib_->epoch) begin(std::move(*d), kSoft, false);
        });
    });
}

void Engine::set_shuffle(bool on) { post([this, on] { list_.set_shuffle(on); publish_next(); }); }
void Engine::set_repeat(Repeat r) { post([this, r] { repeat_ = r; publish_next(); }); }
void Engine::set_crossfade_ms(int ms) {
    post([this, ms] { crossfade_frames_ = int(int64_t(std::clamp(ms, 0, 8000)) * kRate / 1000); });
}

void Engine::enqueue(Path song, bool first) {
    post([this, p = std::move(song), first] {
        const size_t id = lib_ ? lib_->find(p) : kNone;
        if (id == kNone) return;
        if (user_queue_.size() >= 200) { note("La cola está llena"); return; }
        first ? user_queue_.push_front(id) : user_queue_.push_back(id);
        note(first ? "Sonará a continuación" : "Añadida a la cola");
        publish_next();
        save_session();
    });
}
bool Engine::drop_queued(size_t at, const Path& song) {
    const size_t id = lib_ ? lib_->find(song) : kNone;
    auto it = at < user_queue_.size() && user_queue_[at] == id ? user_queue_.begin() + std::ptrdiff_t(at) : std::find(user_queue_.begin(), user_queue_.end(), id);
    if (id == kNone || it == user_queue_.end()) return false;
    user_queue_.erase(it);
    return true;
}
void Engine::unqueue(size_t at, Path song) {
    post([this, at, p = std::move(song)] {
        if (!drop_queued(at, p)) return;
        publish_next();
        save_session();
    });
}
void Engine::play_queued(size_t at, Path song) {
    post([this, at, p = std::move(song)] {
        if (!drop_queued(at, p)) return; // ha empezado a sonar justo ahora
        user_queue_.push_front(lib_->find(p));
        skip(1);
    });
}
void Engine::clear_queue() { post([this] { user_queue_.clear(); publish_next(); save_session(); }); }

void Engine::want_cover(bool on) {
    post([this, on] {
        if (want_cover_ == on) return;
        want_cover_ = on;
        load_cover();
    });
}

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
    float master = volume_;
    if (const int64_t gone = beat ? now_ms() - beat : 0; gone > 1500) {
        const float level = gone > 600000 ? 0 : idle_level_.load(std::memory_order_relaxed);
        if (level <= 0) want = false;
        else master *= level;
    }
    if (!want && fade_ <= 0) {
        std::memset(out, 0, size_t(frames) * 8);
        spatial_.process(out, frames, master);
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
    spatial_.process(out, frames, master);
}

std::unique_ptr<Engine::Deck> Engine::open(size_t id) {
    auto d = std::make_unique<Deck>();
    if (!lib_ || id >= lib_->tracks.size() || !d->load(lib_->tracks[id])) return nullptr;
    d->fill(4096);
    return d->available() ? std::move(d) : nullptr;
}

std::unique_ptr<Engine::Deck> Engine::open_list(int direction) {
    // Salta archivos dañados sin quedarse en bucle si todos fallan.
    const size_t tries = std::min<size_t>(list_.size(), 50);
    for (size_t i = 0; i < tries && !quit_; ++i) {
        if (auto d = open(list_.current())) return d;
        direction < 0 ? list_.prev() : void(list_.next());
    }
    std::lock_guard l(mu_);
    status_.error = list_.size() ? "No se pudo abrir ningún archivo" : "No hay música en la carpeta";
    return nullptr;
}

// La siguiente o la anterior. manual: lo ha pedido el jugador. Sin nada más que tocar, nulo y ended_.
std::unique_ptr<Engine::Deck> Engine::pick(int dir, bool manual) {
    if (dir > 0 && !manual && repeat_ == Repeat::One)
        if (auto d = open(cur_id_)) return d;
    while (dir > 0 && !user_queue_.empty()) {
        const size_t id = user_queue_.front();
        user_queue_.pop_front();
        if (auto d = open(id)) { from_queue_ = true; return d; }
    }
    if (dir > 0) {
        if (!list_.next(manual || repeat_ != Repeat::Off)) { ended_ = true; return nullptr; }
    } else if (!from_queue_) list_.prev(); // desde una de la cola se vuelve a la que sonaba en la lista
    from_queue_ = false;
    return open_list(dir);
}

void Engine::begin(std::unique_ptr<Deck> d, int fade_frames, bool fresh) {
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
    fade_len_ = out_deck_ ? std::min<size_t>(size_t(fade_frames), out_deck_->available()) : 0;
    cur_->fill(reserve());
    if (cur_->eof) fade_len_ = std::min(fade_len_, cur_->available() / 2); // canción más corta que el fundido
    if (!fade_len_) out_deck_.reset();
    cur_id_ = cur_->id;
    if (fresh) {
        ++seek_ticket_; // un salto pedido para la canción anterior ya no vale
        heard_ = 0;
        counted_ = last_ = ended_ = false;
        load_cover();
    }
    {
        std::lock_guard l(mu_);
        status_.track = cur_->info;
        status_.duration = cur_->duration;
        status_.position = double(cur_->played) / kRate;
        status_.index = list_.position() + 1;
        status_.count = list_.size();
        status_.has_track = true;
        status_.ended = false;
        status_.from_queue = from_queue_;
        status_.id = cur_id_;
        status_.error.clear();
        if (fresh) ++status_.serial;
    }
    publish_next();
    if (fresh) save_session();
}

void Engine::load_cover() {
    const uint32_t ticket = ++cover_ticket_;
    if (!want_cover_ || !cur_ || cur_id_ == kNone) { std::lock_guard l(mu_); status_.cover = nullptr; return; }
    desk([this, ticket, p = lib_->tracks[cur_id_].path] {
        if (ticket != cover_ticket_) return;
        Cover c = read_cover(p);
        std::lock_guard l(mu_);
        if (ticket == cover_ticket_) status_.cover = std::move(c);
    });
}

void Engine::publish_next() {
    auto u = std::make_shared<Upcoming>();
    u->lib = lib_;
    u->queue.assign(user_queue_.begin(), user_queue_.end());
    u->next = list_.upcoming(20, repeat_ == Repeat::List);
    std::lock_guard l(mu_);
    upcoming_ = std::move(u);
}

void Engine::save_session() {
    saved_at_ = clock_type::now();
    if (!lib_ || (cur_id_ == kNone && user_queue_.empty())) return;
    Session s;
    if (cur_id_ != kNone) s.song = lib_->tracks[cur_id_].path;
    for (size_t i : user_queue_) s.queue.push_back(lib_->tracks[i].path);
    { std::lock_guard l(mu_); s.position = status_.position; }
    desk([this, s = std::move(s)] { if (!state_.empty()) write_session(state_ / "sesion.txt", s); });
}

// Cuenta como escuchada a los 20 segundos, o a la mitad si es más corta.
void Engine::count_play() {
    if (counted_ || cur_id_ == kNone) return;
    const double need = cur_->duration > 0 ? std::min(20.0, cur_->duration / 2) : 20;
    if (double(heard_) < need * kRate) return;
    counted_ = true;
    const int64_t when = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    desk([this, p = lib_->tracks[cur_id_].path, when] {
        auto h = std::make_shared<std::vector<Played>>(*history());
        std::erase_if(*h, [&](auto& x) { return x.path == p; });
        h->insert(h->begin(), {p, when});
        if (h->size() > kMaxHistory) h->resize(kMaxHistory);
        { std::lock_guard l(mu_); history_ = h; }
        if (!state_.empty()) write_history(state_ / "historial.txt", *h);
    });
}

void Engine::apply_list(size_t keep) {
    const auto* items = lib_->resolve(key_);
    if (!items) { items = &lib_->lists[0].items; key_ = lib_->lists[0].name; }
    list_.set(*items, keep);
    publish_next();
    std::lock_guard g(mu_);
    status_.list = key_;
    status_.count = list_.size();
    status_.index = list_.size() ? list_.position() + 1 : 0;
}

void Engine::adopt(LibraryPtr next, const Session* resume) {
    // Los índices cambian al volver a buscar: cada canción se reconoce por su ruta.
    const LibraryPtr old = lib_;
    const bool scan = !old || old->epoch != next->epoch;
    const auto now = [&](size_t id) { return !old || id >= old->tracks.size() ? kNone : scan ? next->find(old->tracks[id].path) : id; };
    const size_t anchor = now(from_queue_ ? list_.current() : cur_id_);
    cur_id_ = now(cur_id_);
    for (size_t& i : user_queue_) i = now(i);
    std::erase(user_queue_, kNone);
    lib_ = next;
    if (cur_) cur_->id = cur_id_;
    size_t again = kNone;
    if (resume && !cur_) {
        again = next->find(resume->song);
        for (auto& p : resume->queue) if (const size_t i = next->find(p); i != kNone) user_queue_.push_back(i);
    }
    apply_list(again != kNone ? again : cur_ && anchor == kNone ? kNone - 1 : anchor);
    const bool empty = next->tracks.empty();
    {
        std::lock_guard l(mu_);
        status_.epoch = next->epoch;
        status_.id = cur_id_;
        if (scan) {
            status_.scanning = false;
            status_.error = empty ? "No hay música en la carpeta" : "";
        }
        if (empty) { status_.has_track = false; status_.track = {}; }
    }
    if (empty) { cur_.reset(); out_deck_.reset(); cur_id_ = kNone; }
    else if (again != kNone) cue(again, resume->position, true);
    else if (startable()) begin(open_list(1), 0);
}

// Añade un bloque a la cola. false si no hay sitio o no hay nada que tocar.
bool Engine::produce() {
    if (!cur_ || ring_.writable() < kChunk) return false;
    cur_->fill(reserve());
    if (cur_->eof && !out_deck_ && !last_) {
        const size_t left = cur_->available(), total = size_t(cur_->played) + left;
        if (left <= std::min(size_t(crossfade_frames_), total / 2)) {
            if (auto d = pick(1, false)) begin(std::move(d), crossfade_frames_);
            else if (std::exchange(ended_, false)) last_ = true; // no queda nada: que termine esta
            else { cur_.reset(); std::lock_guard l(mu_); status_.has_track = false; return false; }
        }
    }
    const size_t n = cur_->take(mix_.data(), kChunk);
    if (n == 0) { // la canción entrante acabó antes que el fundido: en la siguiente vuelta avanza
        const bool again = out_deck_ != nullptr;
        out_deck_.reset();
        if (last_) { // fin de la lista; al volver a reproducir, desde el principio
            cur_.reset();
            last_ = false;
            ended_ = true;
            list_.next();
            std::lock_guard l(mu_);
            status_.ended = true;
            status_.position = 0;
        }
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
    heard_ += n;
    count_play();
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
            const bool stuck = playing_ && startable(); // unidad desconectada, archivos movidos...
            if (!ready()) {
                if (playing_ && cur_) cv_.wait_for(l, std::chrono::milliseconds(open_device_ ? 40 : 1));
                else if (device_ || stuck) cv_.wait_for(l, std::chrono::seconds(1));
                else cv_.wait(l, [&] { return ready() || playing_ != was_playing_ || (playing_ && (cur_ || startable())); });
            }
            if (quit_) break;
            if (!queue_.empty()) { job = std::move(queue_.front()); queue_.pop_front(); }
        }
        try {
            if (job) job();
            if (playing_ && startable() && clock_type::now() >= reopen_at_) {
                reopen_at_ = clock_type::now() + std::chrono::seconds(3);
                begin(open_list(1), 0);
            }
            const bool on = playing_;
            if ((was_playing_ && !on) || (on && clock_type::now() - saved_at_ > std::chrono::seconds(60))) save_session();
            was_playing_ = on;
            if (playing_ || ring_.readable() == 0)
                while (!quit_ && produce()) { // una orden no espera a que la reserva se llene
                    std::lock_guard l(mu_);
                    if (!queue_.empty()) break;
                }
            update_device();
        } catch (const std::exception& e) {
            cur_.reset();
            out_deck_.reset();
            cueing_ = last_ = false;
            list_.next(); // la canción que ha fallado no se reintenta de inmediato
            reopen_at_ = clock_type::now() + std::chrono::seconds(3);
            std::lock_guard l(mu_);
            status_.scanning = false;
            status_.error = e.what();
        }
    }
    device_.reset(); // primero se detiene el hilo de audio
    try { save_session(); } catch (...) {}
    cur_.reset();
    out_deck_.reset();
}

} // namespace va
