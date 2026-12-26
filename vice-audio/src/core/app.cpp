#include "core/app.h"
#include "core/text.h"

namespace va {

enum Row { kStation, kTrack, kVolume, kSource, kShuffle, kExit, kSpatial, kRescan, kClose, kRows };

static Config load_config(const std::filesystem::path& dir) {
    Config c;
    if (!Config::load(dir / "vice-audio.ini", c)) c.save(dir / "vice-audio.ini");
    return c;
}

App::App(std::filesystem::path data_dir, GameAdapter& game, std::unique_ptr<MediaControl> media, bool open_device)
    : dir_(std::move(data_dir)), game_(game), media_(std::move(media)), cfg_(load_config(dir_)), engine_(open_device) {
    if (!media_ || !cfg_.spotify_enabled) cfg_.source = Source::Local;
    engine_.set_volume(cfg_.volume);
    engine_.set_shuffle(cfg_.shuffle);
    engine_.set_crossfade_ms(cfg_.crossfade_ms);
    std::error_code ec;
    if (cfg_.music_dir.empty()) std::filesystem::create_directories(music_dir(), ec);
    engine_.set_library(music_dir());
    saver_ = std::thread([this] { saver(); });
}

App::~App() { shutdown(); }

std::filesystem::path App::music_dir() const {
    if (cfg_.music_dir.empty()) return dir_ / "music";
    auto p = path_from_utf8(cfg_.music_dir);
    return p.is_absolute() ? p : dir_ / p;
}

void App::saver() { // el disco nunca se toca desde el hilo del juego
    std::unique_lock l(save_mu_);
    for (;;) {
        save_cv_.wait(l, [&] { return to_save_ || save_quit_; });
        if (to_save_) {
            auto c = std::move(to_save_);
            l.unlock();
            try { c->save(dir_ / "vice-audio.ini"); } catch (...) {}
            l.lock();
            continue;
        }
        return;
    }
}

void App::shutdown() {
    if (down_) return;
    down_ = true;
    engine_.set_playing(false);
    {
        std::lock_guard l(save_mu_);
        if (dirty_) to_save_ = std::make_unique<Config>(cfg_);
        save_quit_ = true;
    }
    save_cv_.notify_one();
    if (saver_.joinable()) saver_.join();
    engine_.stop();
    media_.reset();
}

void App::set_active(bool on, bool restore) {
    if (cfg_.active == on) return;
    cfg_.active = on;
    changed();
    if (on) {
        user_paused_ = false;
        entered_at_ = now_; // abre la ventana en la que se silencia la radio del juego
        last_off_ = -100;
        noticed_serial_ = 0;
        noticed_title_.clear();
    } else {
        toast_until_ = -1;
        if (restore && silenced_radio_ && was_in_vehicle_) game_.set_game_radio(true);
        silenced_radio_ = false;
    }
}

void App::toggle_play() {
    if (!cfg_.active) { set_active(true); return; }
    if (cfg_.source == Source::Spotify) {
        if (!media_) return;
        user_paused_ = ms_.playing;
        media_->send(ms_.playing ? MediaCommand::Pause : MediaCommand::Play);
        ms_.playing = !ms_.playing; // respuesta inmediata; la siguiente lectura la confirma
        spotify_want_ = !user_paused_;
    } else user_paused_ = !user_paused_;
}

void App::skip(bool forward) {
    if (cfg_.source == Source::Spotify) { if (media_) media_->send(forward ? MediaCommand::Next : MediaCommand::Prev); }
    else forward ? engine_.next() : engine_.prev();
}

void App::activate(int row, int dir) {
    const int step = dir == 0 ? 1 : dir;
    switch (row) {
    case kStation: set_active(!cfg_.active); break;
    case kTrack: dir == 0 ? toggle_play() : skip(dir > 0); break;
    case kVolume:
        if (dir == 0) break;
        if (cfg_.source == Source::Spotify) { hint_ = "El volumen de Spotify se ajusta en Spotify"; hint_until_ = now_ + 4; break; }
        cfg_.volume = clamp01(std::round(cfg_.volume * 20 + float(dir)) / 20);
        engine_.set_volume(cfg_.volume);
        changed();
        break;
    case kSource:
        if (!media_ || !cfg_.spotify_enabled) { hint_ = "El control de Spotify no está disponible"; hint_until_ = now_ + 4; break; }
        if (cfg_.source == Source::Spotify && spotify_want_ && ms_.playing) media_->send(MediaCommand::Pause);
        spotify_want_ = false;
        user_paused_ = false;
        cfg_.source = cfg_.source == Source::Local ? Source::Spotify : Source::Local;
        changed();
        break;
    case kShuffle: cfg_.shuffle = !cfg_.shuffle; engine_.set_shuffle(cfg_.shuffle); changed(); break;
    case kExit: cfg_.exit_mode = ExitMode((int(cfg_.exit_mode) + 3 + step) % 3); changed(); break;
    case kSpatial: cfg_.spatial = !cfg_.spatial; changed(); break;
    case kRescan: if (dir == 0) engine_.set_library(music_dir()); break;
    case kClose: if (dir == 0) menu_ = false; break;
    }
}

// Reparto con la radio del juego: al encender Vice Audio o subir a un coche se apaga
// la original; si después el jugador sintoniza una emisora del juego, manda el jugador.
void App::arbitrate_radio(const GameState& s, double now) {
    const bool entered = s.in_vehicle && (!was_in_vehicle_ || !(s.vehicle == car_));
    if (entered) { entered_at_ = now; last_off_ = -100; silenced_radio_ = false; }

    if (s.in_vehicle && s.wheel != Wheel::Unavailable && !entered && last_wheel_ != s.wheel) {
        if (s.wheel == Wheel::Tuned) set_active(true);
        else if (last_wheel_ == Wheel::Tuned) set_active(false, false);
    }
    last_wheel_ = s.in_vehicle ? s.wheel : Wheel::Unavailable;

    if (cfg_.active && s.in_vehicle && s.game_radio_on && s.wheel != Wheel::Tuned) {
        const bool grace = now - entered_at_ < 4.0;
        if (grace) {
            if (now - last_off_ >= 0.4) { game_.set_game_radio(false); last_off_ = now; silenced_radio_ = true; }
        } else if (!was_radio_on_) set_active(false, false); // encendida a propósito
        else { entered_at_ = now; last_off_ = -100; }        // sigue encendida: se reintenta
    }
    was_radio_on_ = s.in_vehicle && s.game_radio_on;
    was_in_vehicle_ = s.in_vehicle;
    if (s.in_vehicle) car_ = s.vehicle;
}

void App::update_local(const GameState& s, double now) {
    AcousticTarget t;
    bool present = false;
    if (cfg_.active && cfg_.source == Source::Local && !user_paused_ && !s.blocked) {
        if (s.in_vehicle) {
            present = s.vehicle_has_radio;
            t = interior(cfg_);
        } else if (cfg_.exit_mode == ExitMode::Follow) {
            present = true;
            t = interior(cfg_);
        } else if (cfg_.exit_mode == ExitMode::World && car_.valid() && s.source_ok) {
            t = exterior(cfg_, s.cabin, s.listener, s.source_pos);
            present = t.gain > 0;
        }
    }
    if (!present) t.gain = 0;
    if (present || t.cutoff_hz < 20000) engine_.set_target(t);
    else { t.cutoff_hz = 20000; engine_.set_target(t); }
    // Tras 3 s inaudible se detiene la decodificación.
    if (present) silent_since_ = -1;
    else if (silent_since_ < 0) silent_since_ = now;
    const bool idle = !present && (user_paused_ || !cfg_.active || now - silent_since_ > 3);
    engine_.set_playing(!idle && cfg_.active && cfg_.source == Source::Local);
}

void App::update_spotify(const GameState& s) {
    if (!media_) return;
    const bool selected = cfg_.source == Source::Spotify;
    media_->set_enabled(selected && (cfg_.active || menu_));
    if (!selected) return;
    ms_ = media_->status();
    const bool want = cfg_.active && !user_paused_ && (s.in_vehicle || cfg_.exit_mode == ExitMode::Follow);
    if (want == spotify_want_) return;
    if (want && !ms_.available) return; // aún no hay sesión; se reintenta en el siguiente tick
    spotify_want_ = want;
    if (want != ms_.playing) media_->send(want ? MediaCommand::Play : MediaCommand::Pause);
}

void App::update_notice(const GameState& s, double now) {
    if (!cfg_.active || user_paused_ || s.blocked || !(s.in_vehicle || cfg_.exit_mode == ExitMode::Follow)) return;
    TrackInfo t;
    if (cfg_.source == Source::Local) {
        if (!es_.has_track || es_.serial == noticed_serial_) return;
        noticed_serial_ = es_.serial;
        t = es_.track;
    } else {
        if (!ms_.available || !ms_.playing || ms_.track.title.empty() || ms_.track.title + ms_.track.artist == noticed_title_) return;
        noticed_title_ = ms_.track.title + ms_.track.artist;
        t = ms_.track;
    }
    if (menu_) return;
    const std::string body = t.artist.empty() ? t.title : t.title + " - " + t.artist;
    if (cfg_.native_notices && game_.notice(cfg_.station_name, body)) return;
    toast_until_ = now + 4.5;
}

void App::tick(double now, const Input& in) {
    if (down_) return;
    now_ = now;
    engine_.heartbeat();
    es_ = engine_.status();

    const bool need_source = cfg_.active && !was_in_vehicle_ && cfg_.source == Source::Local && cfg_.exit_mode == ExitMode::World && car_.valid();
    const GameState s = game_.poll(now, car_, need_source);
    if (!s.ready) { // carga o cambio de personaje: silencio y menú cerrado
        menu_ = false;
        engine_.set_playing(false);
        publish(now);
        return;
    }
    arbitrate_radio(s, now);

    if (in.menu) { menu_ = !menu_; toast_until_ = -1; }
    if (in.toggle) {
        set_active(!cfg_.active);
        if (!cfg_.native_notices || !game_.notice(cfg_.station_name, cfg_.active ? "Encendida" : "Apagada")) {
            if (cfg_.active) toast_until_ = now + 4.5;
        }
    }
    if (cfg_.active && in.next) skip(true);
    if (cfg_.active && in.prev) skip(false);
    if (menu_ && !in.menu) {
        switch (in.nav) {
        case Nav::Up: selected_ = (selected_ + kRows - 1) % kRows; break;
        case Nav::Down: selected_ = (selected_ + 1) % kRows; break;
        case Nav::Left: activate(selected_, -1); break;
        case Nav::Right: activate(selected_, 1); break;
        case Nav::Accept: activate(selected_, 0); break;
        case Nav::Back: menu_ = false; break;
        case Nav::None: break;
        }
    }
    if (menu_) game_.hold_menu_controls();

    // Recién bajado del coche: poll aún no traía la posición. Se conserva el objetivo un tick.
    const bool just_left = !s.in_vehicle && !need_source && cfg_.active && car_.valid() && cfg_.exit_mode == ExitMode::World
        && cfg_.source == Source::Local;
    if (!just_left) update_local(s, now);
    update_spotify(s);
    update_notice(s, now);

    if (dirty_ && now - dirty_at_ > 1.5) {
        dirty_ = false;
        { std::lock_guard l(save_mu_); to_save_ = std::make_unique<Config>(cfg_); }
        save_cv_.notify_one();
    }
    publish(now);
}

void App::publish(double now) {
    View v;
    v.menu = menu_ && cfg_.ui_window;
    v.toast = !menu_ && cfg_.ui_window && now < toast_until_;
    if (!v.menu && !v.toast) { // reposo: sin copias de texto en cada fotograma
        std::lock_guard l(view_mu_);
        view_.menu = view_.toast = false;
        return;
    }
    v.active = cfg_.active;
    v.source = cfg_.source;
    v.station = cfg_.station_name;
    v.scale = cfg_.ui_scale;
    v.opacity = cfg_.ui_opacity;
    v.animations = cfg_.ui_animations;
    v.selected = selected_;
    if (cfg_.source == Source::Local) {
        v.playing = engine_.playing() && !user_paused_;
        v.title = es_.has_track ? es_.track.title : es_.scanning ? "Buscando música..." : es_.error;
        v.artist = es_.track.artist;
        v.position = es_.position;
        v.duration = es_.duration;
        if (es_.count) v.hint = std::to_string(es_.index) + " de " + std::to_string(es_.count);
    } else {
        v.playing = ms_.playing;
        v.title = ms_.available ? ms_.track.title : "Abre Spotify para controlarlo";
        v.artist = ms_.track.artist;
        v.position = ms_.position;
        v.duration = ms_.duration;
        v.hint = "Controlando la app de Spotify";
    }
    if (now < hint_until_) v.hint = hint_;
    if (v.menu) {
        auto on = [](bool b) { return std::string(b ? "Sí" : "No"); };
        static const char* exits[] = {"Sigue en el coche", "Pausa", "Te acompaña"};
        const bool sp = cfg_.source == Source::Spotify;
        v.rows = {{"Emisora", cfg_.active ? "Encendida" : "Apagada", -1, true},
                  {v.playing ? "Pausar / cambiar canción" : "Reproducir / cambiar canción", "", -1, true},
                  {"Volumen", sp ? "En Spotify" : std::to_string(int(std::lround(cfg_.volume * 100))) + " %", sp ? -1 : cfg_.volume, !sp},
                  {"Fuente", sp ? "Spotify" : "Música local", -1, true},
                  {"Orden aleatorio", on(cfg_.shuffle), -1, true},
                  {"Al salir del coche", exits[int(cfg_.exit_mode)], -1, true},
                  {"Audio espacial", on(cfg_.spatial), -1, true},
                  {"Volver a buscar música", es_.scanning ? "Buscando..." : "", -1, false},
                  {"Cerrar", "", -1, false}};
    }
    std::lock_guard l(view_mu_);
    view_ = std::move(v);
}

View App::view() const {
    std::lock_guard l(view_mu_);
    return view_;
}

} // namespace va
