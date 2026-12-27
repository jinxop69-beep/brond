#include "media/media_control.h"
#include "core/recovery.h"
#include "core/text.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <utility>

namespace va {

int spotify_match(std::string_view app_id) {
    const std::string s = lower_ascii(app_id);
    if (s == "spotify.exe" || s == "spotify") return 2;
    if (s.compare(0, 23, "spotifyab.spotifymusic_") == 0) return 2; // familia de paquete de la Store
    return s.find("spotify") != std::string::npos ? 1 : 0;
}

// ---- MediaPilot -------------------------------------------------------------------------------

void MediaPilot::set_goal(MediaGoal g, double now) {
    if (g == goal_) return;
    if (goal_ == MediaGoal::Off) { // encender la emisora empieza de cero
        user_paused_ = false;
        sounding_ = false;
    }
    if (goal_ == MediaGoal::Play) {
        // Acababa de dejar de sonar y aún no se había decidido por qué: se respeta como pausa del usuario.
        if (sounding_ && silent_since_ >= 0 && now >= glitch_until_ && !ours(now)) { user_paused_ = quiet_ = true; outside_pause_at_ = now; }
        sounding_ = false;
    }
    silent_since_ = -1;
    goal_ = g;
    fresh();
}

void MediaPilot::user_play(bool on, double) {
    user_paused_ = !on;
    outside_pause_at_ = own_pause_at_ = -100;
    sounding_ = false;
    quiet_ = false;
    silent_since_ = -1;
    if (!on) engaged_ = true; // pidió pausar: la orden es legítima aunque la música la pusiera él
    fresh();
}

MediaPilot::Order MediaPilot::order(Order o, double now) {
    // Reintentos a 1, 2 y 4 s. Después se deja en paz hasta que cambie algo.
    if (tries_ >= 4 || now < next_try_) return Order::None;
    next_try_ = now + double(1 << tries_);
    ++tries_;
    return o;
}

MediaPilot::Order MediaPilot::step(const MediaStatus& seen, double now) {
    if (!seen.available) {
        // Al cerrarse, Spotify suele anunciar una pausa justo antes: esa no la hizo el usuario.
        if (session_ && now - outside_pause_at_ < 5) user_paused_ = false;
        outside_pause_at_ = -100;
        session_ = sounding_ = false;
        quiet_ = false; // si al volver suena durante una pausa del juego, hay que callarla
        silent_since_ = -1;
        fresh();
        if (goal_ == MediaGoal::Off) engaged_ = false;
        return Order::None;
    }
    session_ = true;
    if (!seen.settled) return Order::None;
    if (!seen.playing && !sounding_) own_pause_at_ = -100; // nuestra pausa ya se cumplió: la próxima no es nuestra

    const bool want = goal_ == MediaGoal::Play && !user_paused_;
    if (want) {
        if (seen.playing) {
            engaged_ = sounding_ = true;
            quiet_ = false;
            silent_since_ = -1;
            fresh();
            return Order::None;
        }
        if (sounding_ && ours(now)) { // es la pausa que pedimos nosotros, que llega tarde: hay que reanudar
            own_pause_at_ = -100;
            sounding_ = false;
            silent_since_ = -1;
            fresh();
        }
        if (sounding_ && now < glitch_until_) return Order::None;
        if (sounding_) { // se ha callado sin que nadie se lo pidiera desde aquí
            if (silent_since_ < 0) silent_since_ = now;
            if (now - silent_since_ >= 1) {
                user_paused_ = quiet_ = true;
                outside_pause_at_ = now;
                sounding_ = false;
                silent_since_ = -1;
                fresh();
            }
            return Order::None;
        }
        engaged_ = true;
        quiet_ = false;
        return order(Order::Play, now);
    }

    if (!seen.playing) {
        if (silent_since_ < 0) silent_since_ = now;
        if (now - silent_since_ >= 1) {
            quiet_ = true;
            if (goal_ == MediaGoal::Off) engaged_ = false;
        }
        return Order::None;
    }
    silent_since_ = -1;
    if (quiet_ && engaged_) { // estaba en silencio confirmado: la ha puesto el usuario y manda él
        user_paused_ = false;
        if (goal_ == MediaGoal::Off) engaged_ = false;
        return Order::None;
    }
    if (!engaged_) return Order::None; // música del usuario anterior a la emisora
    const Order o = order(Order::Pause, now);
    if (o == Order::Pause) own_pause_at_ = now;
    if (tries_ >= 4 && now >= next_try_ && goal_ == MediaGoal::Off) engaged_ = false; // no obedece: se abandona
    return o;
}

// ---- MediaWorker ------------------------------------------------------------------------------

double MediaWorker::clock() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

MediaWorker::MediaWorker(Factory f) : factory_(std::move(f)), beat_(clock()), thread_([this] { run(); }) {}

MediaWorker::~MediaWorker() {
    { std::lock_guard l(mu_); quit_ = true; }
    cv_.notify_all();
    thread_.join();
}

void MediaWorker::status(MediaStatus& out) {
    std::lock_guard l(mu_);
    out = st_;
    // Hasta que el hilo atienda la última pulsación se muestra lo pedido, no una lectura anterior.
    if (user_seq_ != user_done_) {
        out.user_paused = !user_on_;
        out.playing = user_on_ && goal_ == MediaGoal::Play;
    }
}

void MediaWorker::set_goal(MediaGoal g, bool watch) {
    bool wake = false;
    {
        std::lock_guard l(mu_);
        const double now = clock();
        wake = g != goal_ || (watch && !watch_) || now - beat_ > 1; // el juego vuelve tras una pausa
        beat_ = now;
        goal_ = g;
        watch_ = watch;
        if (g == MediaGoal::Off) skips_ = 0;
        wake_ = wake_ || wake;
    }
    if (wake) cv_.notify_all();
}

void MediaWorker::user_play(bool on) {
    { std::lock_guard l(mu_); user_on_ = on; ++user_seq_; wake_ = true; }
    cv_.notify_all();
}

void MediaWorker::skip(bool forward) {
    { std::lock_guard l(mu_); skips_ = std::clamp(skips_ + (forward ? 1 : -1), -4, 4); wake_ = true; }
    cv_.notify_all();
}

void MediaWorker::want_cover(bool on) {
    { std::lock_guard l(mu_); want_cover_ = on; wake_ = wake_ || on; }
    if (on) cv_.notify_all();
}

void MediaWorker::ask(MediaCommand c, double value) {
    const int k = int(c) - int(MediaCommand::Shuffle);
    if (k < 0 || k > 2 || !(value >= 0)) return;
    { std::lock_guard l(mu_); asked_[k] = value; wake_ = true; }
    cv_.notify_all();
}

void MediaWorker::hold_when_idle(bool on) {
    std::lock_guard l(mu_);
    idle_hold_ = on;
}

void MediaWorker::run() {
    std::unique_ptr<MediaBackend> backend;
    MediaPilot pilot;
    Backoff backoff;
    uint32_t refused = 0, user_seen = 0;
    bool was_playing = false;
    Cover cover;
    std::string cover_of;
    int cover_tries = 0;
    std::unique_lock l(mu_);
    while (!quit_) {
        if (goal_ == MediaGoal::Off && !watch_ && pilot.idle()) { // reposo: ni una consulta
            st_ = {};
            st_.refused = refused;
            std::fill(std::begin(asked_), std::end(asked_), -1);
            user_done_ = user_seen = user_seq_;
            l.unlock();
            backend.reset();
            l.lock();
            backoff.ok();
            cv_.wait(l, [&] { return quit_ || goal_ != MediaGoal::Off || watch_; });
            continue;
        }
        const double t = clock();
        // Si el juego deja de latir (carga, menú de pausa, bloqueo) nadie publicará Hold: se deduce aquí.
        const MediaGoal asked = goal_;
        const MediaGoal goal = asked == MediaGoal::Play && idle_hold_ && t - beat_ > 1.5 ? MediaGoal::Hold : asked;
        const uint32_t seq = user_seq_;
        const bool user_on = user_on_;
        const int skips = std::exchange(skips_, 0);
        const bool art = want_cover_;
        double want[3];
        for (int i = 0; i < 3; ++i) want[i] = std::exchange(asked_[i], -1);
        wake_ = false;
        l.unlock();

        pilot.set_goal(goal, t);
        if (seq != user_seen) { user_seen = seq; pilot.user_play(user_on, t); }
        MediaStatus now;
        bool failed = false, acted = false;
        try {
            if (!backend) backend = factory_(quit_);
            now = backend->read();
            if (now.available && !now.settled) now.playing = was_playing; // cambio de canción: aún suena
            was_playing = now.available && now.playing;
            if (const std::string id = now.track.title + '\n' + now.track.artist; !art || id != cover_of) { cover = nullptr; cover_of = id; cover_tries = 0; }
            if (skips && now.available && goal == MediaGoal::Play && (skips > 0 ? now.can_next : now.can_prev)) {
                for (int i = std::abs(skips); i > 0 && !quit_; --i)
                    if (!backend->command(skips > 0 ? MediaCommand::Next : MediaCommand::Prev)) { ++refused; break; }
                pilot.skipped(clock());
                acted = true;
            } else if (const auto o = pilot.step(now, t); o != MediaPilot::Order::None) {
                // El objetivo pudo cambiar durante la lectura: una orden vieja no se envía.
                l.lock();
                const bool stale = quit_ || goal_ != asked || user_seq_ != seq || (goal != asked && clock() - beat_ <= 1.5);
                l.unlock();
                const bool play = o == MediaPilot::Order::Play;
                if (!stale) {
                    if (!backend->command(play ? MediaCommand::Play : MediaCommand::Pause)) ++refused;
                    else { // lo leído era de antes de la orden; la siguiente lectura confirma o corrige
                        now.playing = play;
                        was_playing |= play;
                    }
                }
                acted = true;
            }
            const bool can[3] = {now.can_shuffle, now.can_repeat, now.can_seek};
            for (int i = 0; i < 3 && now.available; ++i) if (want[i] >= 0 && can[i]) {
                if (!backend->command(MediaCommand(int(MediaCommand::Shuffle) + i), want[i])) ++refused;
                acted = true;
            }
            if (art && now.available && !acted && !cover && cover_tries < 4) { // a veces llega después que el título
                ++cover_tries;
                try { cover = backend->cover(); } catch (...) {} // sin carátula se puede vivir
            }
            now.cover = cover;
            backoff.ok();
        } catch (...) { // Spotify cerrado a mitad, servicio multimedia reiniciado...
            failed = true;
            backoff.fail();
            if (backoff.persistent()) { backend.reset(); pilot.step({}, clock()); was_playing = false; }
        }

        l.lock();
        // Un fallo aislado no borra lo último que se sabía.
        if (!failed) st_ = std::move(now);
        else if (backoff.persistent()) { st_ = {}; st_.fault = true; }
        st_.refused = refused;
        st_.user_paused = pilot.user_paused();
        user_done_ = seq;
        if (failed) { // espaciado aunque el juego pida cosas; solo el cierre lo interrumpe
            cv_.wait_for(l, std::chrono::duration<double>(backoff.delay()), [&] { return quit_.load(); });
            continue;
        }
        double wait = acted ? 0.25 : !st_.available ? 1.5 : goal == MediaGoal::Hold ? 1.0 : 0.6;
        if (goal_ == MediaGoal::Play && goal == MediaGoal::Play) wait = std::clamp(beat_ + 1.51 - clock(), 0.05, wait);
        cv_.wait_for(l, std::chrono::duration<double>(wait), [&] { return quit_ || wake_; });
    }
    l.unlock();
    // Lo que puso el mod no se queda sonando sin nadie que lo controle.
    if (backend && was_playing && pilot.owns_sound()) try { backend->command(MediaCommand::Pause); } catch (...) {}
    backend.reset(); // en este hilo: es el dueño de su apartamento COM
}

} // namespace va
