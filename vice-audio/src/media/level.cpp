#include "media/level.h"
#include "core/recovery.h"
#include "core/text.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <locale>
#include <sstream>

namespace va {
namespace fs = std::filesystem;
namespace {
constexpr float kSame = 0.01f; // Windows redondea; por debajo no lo ha movido nadie
bool same(const Levels& a, const Levels& b, float e = kSame) {
    return std::fabs(a.volume - b.volume) < e && std::fabs(a.left - b.left) < e && std::fabs(a.right - b.right) < e;
}
bool sane(const Levels& l) {
    for (float v : {l.volume, l.left, l.right}) if (!(v >= 0 && v <= 1)) return false;
    return true;
}
std::string read_note(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::string s(8192, '\0');
    if (!in) return {};
    in.read(s.data(), std::streamsize(s.size()));
    s.resize(size_t(in.gcount()));
    return s;
}
} // namespace

LevelGoal level_of(const AcousticTarget& t) {
    // A Spotify no se le puede poner el filtro de la música local, así que se baja lo que ese filtro le quitaría de
    // sonoridad: calculado para el mismo filtro con la ponderación K (BS.1770) y un espectro musical típico.
    static constexpr struct { float hz, gain; } kMuffled[] = {{100, 0.31f}, {170, 0.42f}, {250, 0.49f}, {400, 0.57f}, {650, 0.64f}, {1000, 0.71f}, {2500, 0.87f}, {4000, 0.93f}, {9000, 0.98f}, {18000, 1}};
    const float hz = std::isfinite(t.cutoff_hz) ? std::max(t.cutoff_hz, 1.0f) : 20000;
    float k = kMuffled[0].gain;
    for (size_t i = 1; i < std::size(kMuffled); ++i) {
        const auto& a = kMuffled[i - 1]; const auto& b = kMuffled[i];
        if (hz >= a.hz) k = a.gain + (b.gain - a.gain) * clamp01(std::log(hz / a.hz) / std::log(b.hz / a.hz));
    }
    k *= 1 - 0.09f * (1 - clamp01(t.bass)); // los graves que perdería, también en sonoridad
    // La música local se mezcla en mono antes de situarla. Aquí solo hay balance: lo que esté grabado en un único canal
    // desaparecería con él, y por eso no se lleva hasta el extremo.
    return {clamp01(t.gain) * k, std::isfinite(t.pan) ? std::clamp(t.pan, -1.0f, 1.0f) * 0.8f : 0, std::max(t.smooth, 0.08f)};
}

Levels apply(const Levels& user, float gain, float pan) {
    const float a = (std::clamp(pan, -1.0f, 1.0f) + 1) * 0.78539816f; // igual que el panorama de la música local
    return {user.volume * clamp01(gain), user.left * clamp01(std::cos(a) * 1.41421356f), user.right * clamp01(std::sin(a) * 1.41421356f)}; // el coseno de 90° sale negativo por un pelo
}

// ---- LevelKeeper ------------------------------------------------------------------------------

LevelKeeper::Kept& LevelKeeper::keep(const std::string& id, const Levels& now) {
    for (auto& k : kept_) if (k.id == id) {
        const auto is = [&](const Levels& l) { return std::fabs(now.volume - l.volume) < kSame; };
        if (k.from_note) { // si está más alto que lo apuntado, ya lo ha arreglado el usuario
            if (now.volume > k.user.volume + kSame) k.user = now;
            k.from_note = false;
            k.wrote = k.tried = now;
            changed_ = true;
        } else if (is(k.tried)) { k.wrote = k.tried; k.gain = k.next_gain; } // llegó, aunque Windows dijera que no
        else if (!is(k.wrote)) { // el usuario ha movido el mezclador. Si ya se le estaba devolviendo, vale tal cual
            const float g = k.accepted || k.next_gain == 1 ? k.next_gain : k.gain;
            k.user.volume = clamp01(g > 0.2f ? now.volume / g : now.volume);
            k.wrote.volume = now.volume;
            k.gain = g;
            changed_ = true;
        }
        return k;
    }
    changed_ = true;
    Kept k;
    k.id = id;
    k.user = k.wrote = k.tried = now;
    kept_.push_back(std::move(k));
    return kept_.back();
}

// Lo que se quiere ya está en Windows. Si no, queda pedido.
bool LevelKeeper::arrived(Kept& k, const Levels& want, const Levels& now, float gain, bool exact) {
    // Exacto en los extremos; entre medias, sin molestar a Windows por diferencias que no se oyen. Si ya se escribió esto
    // mismo y Windows lo aceptó, lo que falte es su redondeo.
    const bool asked = k.accepted && same(k.tried, want, 1e-6f);
    k.tried = want;
    k.next_gain = gain;
    k.accepted = false;
    if (!same(want, now, exact && !asked ? 1e-5f : 0.003f)) return false;
    k.wrote = k.tried = now;
    k.gain = gain;
    return true;
}

std::optional<Levels> LevelKeeper::step(const std::string& id, const Levels& now, float gain, float pan) {
    if (!sane(now)) return std::nullopt;
    Kept& k = keep(id, now);
    const Levels want = apply(k.user, gain, pan);
    const bool home = same(want, k.user, 1e-5f), done = arrived(k, want, now, clamp01(gain), gain == 0 || home);
    if (const bool off = !(home && done); off != k.off) { k.off = off; changed_ = true; } // pedir la vuelta no es haber vuelto
    return done ? std::nullopt : std::optional(want);
}

std::optional<Levels> LevelKeeper::give_back(const std::string& id, const Levels& now) {
    for (size_t i = 0; i < kept_.size(); ++i) if (kept_[i].id == id) {
        if (!sane(now)) return std::nullopt;
        Kept& k = keep(id, now);
        const Levels user = k.user;
        if (!arrived(k, user, now, 1, true)) return user;
        kept_.erase(kept_.begin() + std::ptrdiff_t(i));
        changed_ = true;
        return std::nullopt;
    }
    return std::nullopt;
}

void LevelKeeper::written(const std::string& id) {
    for (auto& k : kept_) if (k.id == id) k.accepted = true;
}

void LevelKeeper::drop_lost_twins(const std::vector<std::string>& present) {
    const auto here = [&](const std::string& id) { return std::find(present.begin(), present.end(), id) != present.end(); };
    const size_t n = std::erase_if(kept_, [&](const Kept& k) {
        const std::string first = k.id.substr(0, k.id.find('-'));
        return first != k.id && !here(k.id) && here(first) && std::none_of(kept_.begin(), kept_.end(), [&](const Kept& o) { return o.id == first; });
    });
    if (n) changed_ = true;
}

bool LevelKeeper::touched() const {
    for (auto& k : kept_) if (k.off) return true;
    return false;
}

std::string LevelKeeper::note() const {
    if (!touched()) return {};
    std::ostringstream o;
    o.imbue(std::locale::classic());
    o << "vice-audio-volumen 1\n";
    for (auto& k : kept_) o << k.id << ' ' << k.user.volume << ' ' << k.user.left << ' ' << k.user.right << '\n';
    return o.str();
}

void LevelKeeper::recover(std::string_view note) {
    std::istringstream in{std::string(note)};
    in.imbue(std::locale::classic());
    std::string head;
    if (!std::getline(in, head) || trim(head) != "vice-audio-volumen 1") return;
    Kept k;
    k.from_note = k.off = true;
    while (kept_.size() < 32 && in >> k.id >> k.user.volume >> k.user.left >> k.user.right)
        if (sane(k.user) && k.id.size() <= 40) kept_.push_back(k);
}

// ---- LevelWorker ------------------------------------------------------------------------------

double LevelWorker::clock() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

LevelWorker::LevelWorker(Factory f, fs::path note) : factory_(std::move(f)), note_(std::move(note)), thread_([this] { run(); }) {}

LevelWorker::~LevelWorker() {
    { std::lock_guard l(mu_); quit_ = true; }
    cv_.notify_all();
    thread_.join();
}

void LevelWorker::set(const LevelGoal& g, bool from_silence) {
    bool wake;
    {
        std::lock_guard l(mu_);
        const double t = clock();
        wake = !on_ || from_silence || !(g == goal_) || t - beat_ > 1;
        beat_ = t;
        goal_ = g;
        on_ = true;
        fresh_ = fresh_ || from_silence;
        wake_ = wake_ || wake;
    }
    if (wake) cv_.notify_all();
}

void LevelWorker::release() {
    { std::lock_guard l(mu_); if (!on_) return; on_ = false; wake_ = true; }
    cv_.notify_all();
}

void LevelWorker::idle_gain(float g) {
    std::lock_guard l(mu_);
    idle_ = clamp01(g);
}

void LevelWorker::save_note() { // antes de tocar nada: si el juego se cierra de golpe, se sabrá qué devolver
    if (!keeper_.changed()) return;
    std::error_code ec;
    const std::string s = keeper_.note();
    if (s.empty()) {
        fs::remove(note_, ec);
        if (ec) throw std::runtime_error("apunte de volumen"); // uno viejo subiría el volumen la próxima vez
        keeper_.saved();
        return;
    }
    fs::path tmp = note_;
    tmp += ".tmp";
    { std::ofstream o(tmp, std::ios::binary | std::ios::trunc); o << s; o.flush(); if (!o) throw std::runtime_error("apunte de volumen"); }
    if (!replace_file(tmp, note_)) throw std::runtime_error("apunte de volumen");
    keeper_.saved(); // solo ahora: si falla, no se toca nada hasta poder apuntarlo
}

void LevelWorker::run() {
    std::unique_ptr<LevelBackend> mixer;
    Backoff backoff;
    keeper_.recover(read_note(note_));
    float gain = 1, pan = 0;
    double last = clock(), next_scan = 0;
    bool idle_before = false;
    int goodbyes = 0;
    std::unique_lock l(mu_);
    for (;;) {
        const bool leaving = quit_, on = on_ && !quit_;
        if (!on && keeper_.empty() && !keeper_.changed()) { // nada que devolver: ni una consulta
            ready_ = false;
            l.unlock();
            mixer.reset();
            l.lock();
            if (quit_) return;
            gain = 1; pan = 0;
            cv_.wait(l, [&] { return quit_ || on_; });
            last = clock();
            next_scan = 0;
            continue;
        }
        const double t = clock();
        const bool idle = on && t - beat_ > 1.5; // pausa, carga o bloqueo del juego
        LevelGoal g = on ? goal_ : LevelGoal{};
        if (idle) g = idle_ > 0 ? LevelGoal{g.gain * idle_, g.pan, 0.2f} : LevelGoal{1, 0, 0.02f};
        if (std::exchange(fresh_, false) || (idle_before && !idle && idle_ == 0)) gain = 0;
        idle_before = idle;
        wake_ = false;
        l.unlock();

        const float k = 1 - std::exp(-float(std::clamp(t - last, 0.0, 0.5)) / std::max(g.smooth, 0.01f));
        last = t;
        gain += (g.gain - gain) * k;
        pan += (g.pan - pan) * k;
        const bool there = !on || (std::fabs(g.gain - gain) < 0.004f && std::fabs(g.pan - pan) < 0.01f);
        if (there) { gain = g.gain; pan = g.pan; }
        bool failed = false;
        size_t seen = 0;
        try {
            if (!mixer) { mixer = factory_(); next_scan = 0; }
            const bool scan = t >= next_scan;
            if (scan) next_scan = t + 2;
            const auto all = mixer->read(scan);
            seen = all.size();
            const auto ask = [&](const LevelSession& a) { return on ? keeper_.step(a.id, a.now, gain, pan) : keeper_.give_back(a.id, a.now); };
            std::vector<std::pair<size_t, Levels>> todo;
            for (size_t i = 0; i < all.size(); ++i) if (const auto w = ask(all[i])) todo.emplace_back(i, *w);
            if (on && keeper_.touched()) save_note();
            for (auto& [i, w] : todo) { // una sesión averiada no deja a las demás sin su volumen
                try { mixer->write(i, w); keeper_.written(all[i].id); } catch (...) { failed = true; }
            }
            if (!todo.empty() && gain == 1 && pan == 0) // se le devuelve lo suyo: se comprueba leyéndolo, no por la respuesta
                for (auto& a : mixer->read(false)) if (ask(a)) failed = true;
            if (!on) {
                std::vector<std::string> present;
                for (auto& a : all) present.push_back(a.id);
                keeper_.drop_lost_twins(present);
            }
            save_note(); // el apunte se borra cuando ya se ha visto devuelto
        } catch (...) { // dispositivo desconectado, servicio de audio reiniciado...
            failed = true;
        }
        if (!failed) backoff.ok();
        else {
            next_scan = 0;
            backoff.fail();
            if (backoff.persistent()) mixer.reset();
        }
        ready_ = on && (failed ? ready_ && !backoff.persistent() : seen > 0);

        l.lock();
        if (leaving && failed && !keeper_.empty() && ++goodbyes < 4) { // Windows puede estar cambiando de altavoces
            l.unlock();
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            l.lock();
            continue;
        }
        if (leaving) return; // lo que no se haya podido devolver queda apuntado para la próxima vez
        double wait = failed ? backoff.delay() : !on ? 10 : there ? (seen ? 1.5 : 1) : 0.025;
        if (on && there && !failed && !idle) wait = std::clamp(beat_ + 1.51 - clock(), 0.05, wait); // para notar a tiempo que el juego se ha parado
        cv_.wait_for(l, std::chrono::duration<double>(wait), [&] { return quit_ || (wake_ && !failed); });
    }
}

bool restore_levels(LevelBackend& mixer, const fs::path& note) {
    LevelKeeper k;
    k.recover(read_note(note));
    if (k.empty()) return true;
    auto all = mixer.read(true);
    std::vector<std::string> present;
    for (size_t i = 0; i < all.size(); ++i) {
        present.push_back(all[i].id);
        try { if (const auto w = k.give_back(all[i].id, all[i].now)) { mixer.write(i, *w); k.written(all[i].id); } } catch (...) {}
    }
    all = mixer.read(false); // lo que cuenta es verlo, no que Windows conteste que sí
    for (auto& a : all) k.give_back(a.id, a.now);
    k.drop_lost_twins(present);
    std::error_code ec;
    if (k.empty()) fs::remove(note, ec);
    return k.empty();
}

#ifndef _WIN32
std::unique_ptr<LevelControl> make_system_level_control(fs::path) { return nullptr; }
#endif
} // namespace va
