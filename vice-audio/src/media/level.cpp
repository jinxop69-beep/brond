#include "media/level.h"
#include "core/recovery.h"
#include "core/text.h"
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
    // De 400 a 9000 Hz en octavas: cerrado del todo se queda en algo más de la mitad.
    const float bright = clamp01(std::log(std::max(t.cutoff_hz, 1.0f) / 400) / std::log(9000.0f / 400));
    return {clamp01(t.gain) * (0.55f + 0.45f * bright), std::isfinite(t.pan) ? std::clamp(t.pan, -1.0f, 1.0f) : 0, std::max(t.smooth, 0.08f)};
}

Levels apply(const Levels& user, float gain, float pan) {
    const float a = (std::clamp(pan, -1.0f, 1.0f) + 1) * 0.78539816f; // igual que el panorama de la música local
    return {user.volume * clamp01(gain), user.left * std::min(1.0f, std::cos(a) * 1.41421356f), user.right * std::min(1.0f, std::sin(a) * 1.41421356f)};
}

// ---- LevelKeeper ------------------------------------------------------------------------------

LevelKeeper::Kept& LevelKeeper::keep(const std::string& id, const Levels& now) {
    for (auto& k : kept_) if (k.id == id) {
        if (k.from_note) { // si está más alto que lo apuntado, ya lo ha arreglado el usuario
            if (now.volume > k.user.volume + kSame) k.user = now;
            k.from_note = false;
            k.wrote = now;
            changed_ = true;
        } else if (std::fabs(now.volume - k.wrote.volume) >= kSame) { // el usuario ha movido el mezclador
            k.user.volume = clamp01(k.gain > 0.2f ? now.volume / k.gain : now.volume);
            changed_ = true;
        }
        return k;
    }
    changed_ = true;
    kept_.push_back({id, now, now, 1, false, false});
    return kept_.back();
}

std::optional<Levels> LevelKeeper::step(const std::string& id, const Levels& now, float gain, float pan) {
    if (!sane(now)) return std::nullopt;
    Kept& k = keep(id, now);
    k.gain = clamp01(gain);
    const Levels want = apply(k.user, gain, pan);
    k.wrote = want;
    if (const bool off = !same(want, k.user, 1e-5f); off != k.off) { k.off = off; changed_ = true; }
    // Exacto en los extremos; entre medias, sin molestar a Windows por diferencias que no se oyen.
    if (same(want, now, gain == 0 || (gain == 1 && pan == 0) ? 1e-5f : 0.003f)) { k.wrote = now; return std::nullopt; }
    return want;
}

std::optional<Levels> LevelKeeper::give_back(const std::string& id, const Levels& now) {
    for (size_t i = 0; i < kept_.size(); ++i) if (kept_[i].id == id) {
        const Levels user = keep(id, now).user;
        kept_.erase(kept_.begin() + std::ptrdiff_t(i));
        changed_ = true;
        return same(user, now, 1e-5f) ? std::nullopt : std::optional(user);
    }
    return std::nullopt;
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
    if (!keeper_.take_changed()) return;
    std::error_code ec;
    const std::string s = keeper_.note();
    if (s.empty()) { fs::remove(note_, ec); return; }
    fs::path tmp = note_;
    tmp += ".tmp";
    { std::ofstream o(tmp, std::ios::binary | std::ios::trunc); o << s; o.flush(); if (!o) throw std::runtime_error("apunte de volumen"); }
    if (!replace_file(tmp, note_)) throw std::runtime_error("apunte de volumen");
}

void LevelWorker::run() {
    std::unique_ptr<LevelBackend> mixer;
    Backoff backoff;
    keeper_.recover(read_note(note_));
    float gain = 1, pan = 0;
    double last = clock(), next_scan = 0;
    bool idle_before = false;
    std::unique_lock l(mu_);
    for (;;) {
        const bool leaving = quit_, on = on_ && !quit_;
        if (!on && keeper_.empty()) { // nada que devolver: ni una consulta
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
            std::vector<std::pair<size_t, Levels>> todo;
            for (size_t i = 0; i < all.size(); ++i)
                if (const auto w = on ? keeper_.step(all[i].id, all[i].now, gain, pan) : keeper_.give_back(all[i].id, all[i].now)) todo.emplace_back(i, *w);
            if (on && keeper_.touched()) save_note();
            for (auto& [i, w] : todo) mixer->write(i, w);
            save_note(); // el apunte se borra cuando ya está devuelto
            backoff.ok();
        } catch (...) { // dispositivo desconectado, servicio de audio reiniciado...
            failed = true;
            next_scan = 0;
            backoff.fail();
            if (backoff.persistent()) mixer.reset();
        }
        ready_ = on && (failed ? ready_ && !backoff.persistent() : seen > 0);

        l.lock();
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
    const auto all = mixer.read(true);
    for (size_t i = 0; i < all.size(); ++i) if (const auto w = k.give_back(all[i].id, all[i].now)) mixer.write(i, *w);
    std::error_code ec;
    if (k.empty()) fs::remove(note, ec);
    return k.empty();
}

#ifndef _WIN32
std::unique_ptr<LevelControl> make_system_level_control(fs::path) { return nullptr; }
#endif
} // namespace va
