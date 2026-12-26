#include "core/app.h"
#include "core/text.h"
#include <chrono>

namespace va {

static int64_t real_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static Config load_config(const std::filesystem::path& dir) {
    Config c;
    if (!Config::load(dir / "vice-audio.ini", c)) c.save(dir / "vice-audio.ini");
    return c;
}

App::App(std::filesystem::path data_dir, GameAdapter& game, std::unique_ptr<MediaControl> media, Options o)
    : dir_(std::move(data_dir)), game_(game), media_(std::move(media)), cfg_(load_config(dir_)), engine_(o.open_device), on_radio_owed_(std::move(o.on_radio_owed)) {
    if (cfg_.source == Source::Spotify && (!media_ || !cfg_.spotify_enabled)) { cfg_.source = Source::Local; source_parked_ = true; }
    if (o.safe && cfg_.active) { cfg_.active = false; parked_ = true; }
    if (o.radio_owed) {
        owed_told_ = o.radio_owed;
        if (o.radio_owed & 1) radio_.silenced();
        if (o.radio_owed & 2) foot_radio_.silenced();
        if (!cfg_.active) { radio_.give_back(0); foot_radio_.give_back(0); }
    }
    if (cfg_.phone_app && !o.safe) game_.phone_icon(true);
    engine_.set_volume(cfg_.volume);
    engine_.set_shuffle(cfg_.shuffle);
    engine_.set_crossfade_ms(cfg_.crossfade_ms);
    std::error_code ec;
    if (cfg_.music_dir.empty()) std::filesystem::create_directories(music_dir(), ec);
    engine_.set_library(music_dir(), cfg_.playlist);
    lists_ = engine_.lists();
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
        save_cv_.wait(l, [&] { return !jobs_.empty() || save_quit_; });
        if (jobs_.empty()) return;
        auto f = std::move(jobs_.front());
        jobs_.pop_front();
        l.unlock();
        try { f(); } catch (...) {}
        l.lock();
    }
}

void App::background(std::function<void()> f) {
    { std::lock_guard l(save_mu_); jobs_.push_back(std::move(f)); }
    save_cv_.notify_one();
}

void App::queue_save() {
    dirty_ = false;
    Config out = cfg_;
    out.active = out.active || parked_;
    if (source_parked_) out.source = Source::Spotify;
    background([c = std::move(out), f = dir_ / "vice-audio.ini"] { c.save(f); });
}

void App::shutdown() {
    if (down_) return;
    down_ = true;
    engine_.set_playing(false);
    if (dirty_) queue_save();
    { std::lock_guard l(save_mu_); save_quit_ = true; }
    save_cv_.notify_one();
    if (saver_.joinable()) saver_.join();
    engine_.stop();
    media_.reset();
}

void App::stand_down(bool for_good) noexcept {
    try {
        menu_ = false;
        open_music(false);
        toast_until_ = -1;
        engine_.set_playing(false);
        radio_.give_back(now_);
        foot_radio_.give_back(now_);
        rearm(); // al volver, la radio que suena la habrá puesto el mod, no el jugador
        yield_until_ = -1;
        if (for_good && cfg_.active) { cfg_.active = false; parked_ = true; }
        if (media_) media_->set_goal(goal_ = !cfg_.active || goal_ == MediaGoal::Off ? MediaGoal::Off : MediaGoal::Hold, false);
        publish(now_);
    } catch (...) {
    }
}

void App::idle_tick(double now) noexcept {
    if (down_) return;
    try {
        now_ = now;
        rearm();
        if (media_) media_->set_goal(goal_, false);
        if (!radio_.returning() && !foot_radio_.returning()) return;
        GameState s = game_.poll(now, car_, Demand{false, true, false});
        s.ears = ears_.on();
        step_radio(s);
    } catch (...) { // seguimos apartados: el siguiente intento lo decide RadioGuard
    }
}

void App::step_radio(const GameState& s) {
    const bool car = radio_.step(s, s.in_vehicle && s.vehicle_has_radio, now_), foot = foot_radio_.step(s, !s.in_vehicle && s.ears, now_);
    if (car || foot) game_.set_game_radio(true);
    if (radio_.returning() || foot_radio_.returning()) restored_at_ = now_; // la rueda no debe tomarla por una elección del jugador
    publish_owed();
}

// Lo que VISE prohíbe hacer al descargar el complemento lo termina la instancia que lo sustituya.
void App::publish_owed() {
    const int owed = int(radio_.owed()) | int(foot_radio_.owed()) << 1;
    if (owed == owed_told_) return;
    owed_told_ = owed;
    if (on_radio_owed_) on_radio_owed_(owed_told_);
}

void App::set_conflict(std::string name) {
    if (name == conflict_) return;
    const bool cleared = name.empty();
    conflict_ = std::move(name);
    if (cleared) { announce("Radio disponible\nYa no hay otro mod que la controle"); return; }
    if (cfg_.active) { set_active(false); parked_ = true; }
    announce("Otro mod controla la radio\nQuita " + conflict_ + " o Vice Audio");
}

void App::announce(std::string text) {
    if (text == announce_ || (text == toast_text_ && now_ - announced_at_ < 4)) return;
    announce_ = std::move(text);
}

void App::flush_announce(const GameState& s) { // se espera a que haya partida y se pueda leer
    if (announce_.empty() || s.blocked) return;
    toast_text_ = std::move(announce_);
    announce_.clear();
    announced_at_ = now_;
    std::string line = toast_text_;
    if (const auto nl = line.find('\n'); nl != std::string::npos) line.replace(nl, 1, ". ");
    say(line);
    if (!cfg_.native_notices || !game_.notice(cfg_.station_name, line)) toast_until_ = now_ + 6;
}

void App::set_active(bool on, bool restore) {
    if (on && !conflict_.empty()) {
        announce("No se puede encender\n" + conflict_ + " ya controla la radio");
        return;
    }
    if (cfg_.active == on) return;
    cfg_.active = on;
    parked_ = false;
    changed();
    if (on) {
        user_paused_ = false;
        rearm();
        radio_.take_back();
        foot_radio_.take_back();
        noticed_serial_ = 0;
        noticed_title_.clear();
    } else {
        toast_until_ = -1;
        if (restore) restored_at_ = now_;
        else (here_car_ ? radio_ : foot_radio_).released(); // el jugador ha puesto otra aquí; la otra radio sí se devuelve
        radio_.give_back(now_);
        foot_radio_.give_back(now_);
    }
}

void App::toggle_play() {
    if (!cfg_.active) { set_active(true); return; }
    if (cfg_.source == Source::Spotify) {
        if (!media_) return;
        const bool play = ms_.user_paused || !ms_.playing;
        media_->user_play(play);
        if (play && goal_ != MediaGoal::Play) say("Sonará en el coche o con los auriculares");
    } else user_paused_ = !user_paused_;
}

void App::skip(bool forward) {
    if (cfg_.source == Source::Spotify) {
        if (!media_) return;
        if (ms_.available && !(forward ? ms_.can_next : ms_.can_prev)) { say("Spotify no permite ese salto ahora"); return; }
        media_->skip(forward);
    }
    else forward ? engine_.next() : engine_.prev();
}

void App::activate(const Item& it, int dir) {
    const int step = dir == 0 ? 1 : dir;
    switch (it.id) {
    case Id::Station: set_active(!cfg_.active); break;
    case Id::Track: dir == 0 ? toggle_play() : skip(dir > 0); break;
    case Id::Volume:
        if (dir == 0) break;
        if (cfg_.source == Source::Spotify) { say("El volumen de Spotify se ajusta en Spotify"); break; }
        cfg_.volume = clamp01(std::round(cfg_.volume * 20 + float(dir)) / 20);
        engine_.set_volume(cfg_.volume);
        changed();
        break;
    case Id::SourceRow:
        if (!media_ || !cfg_.spotify_enabled) { say("El control de Spotify no está disponible"); break; }
        source_parked_ = false;
        user_paused_ = false;
        cfg_.source = cfg_.source == Source::Local ? Source::Spotify : Source::Local;
        changed();
        break;
    case Id::Shuffle: cfg_.shuffle = !cfg_.shuffle; engine_.set_shuffle(cfg_.shuffle); changed(); break;
    case Id::Exit: cfg_.exit_mode = ExitMode((int(cfg_.exit_mode) + 3 + step) % 3); changed(); break;
    case Id::Ears: cfg_.ears = EarsMode((int(cfg_.ears) + 3 + step) % 3); changed(); break;
    case Id::Swim: cfg_.swim_pause = !cfg_.swim_pause; changed(); break;
    case Id::PhoneIcon: cfg_.phone_app = !cfg_.phone_app; game_.phone_icon(cfg_.phone_app); changed(); break;
    case Id::Spatial: cfg_.spatial = !cfg_.spatial; changed(); break;
    case Id::Missions: cfg_.missions = MissionMode((int(cfg_.missions) + 3 + step) % 3); changed(); break;
    case Id::Wheel:
        if (dir < 0) { cfg_.wheel_carrier = 0; changed(); break; }
        if (!last_station_) { say("Sintoniza antes esa emisora en la rueda del juego"); break; }
        cfg_.wheel_carrier = last_station_;
        carrier_armed_ = false; // elegirla no la enciende en este momento
        changed();
        break;
    case Id::AutoHide: {
        static constexpr float t[] = {0, 6, 12, 30};
        int at = 0;
        for (int i = 0; i < 4; ++i) if (cfg_.ui_auto_hide >= t[i]) at = i;
        cfg_.ui_auto_hide = t[(at + 4 + step) % 4];
        changed();
        break;
    }
    case Id::Rescan: if (dir == 0) engine_.set_library(music_dir(), cfg_.playlist); break;
    case Id::Close: if (dir == 0) menu_ = false; break;
    case Id::NewList: if (dir == 0) engine_.create_list(); break;
    case Id::List:
        if (dir != 0) { engine_.edit_list(it.arg, dir > 0); break; }
        cfg_.playlist = lists_->empty() || it.arg == lists_->front().name ? "" : it.arg;
        engine_.select_list(it.arg);
        if (cfg_.source != Source::Local) say("Las listas son de la música local; cambia la fuente para oírlas");
        changed();
        break;
    }
}

void App::build_items() {
    items_.clear();
    lists_ = engine_.lists();
    if (tab_ == 0) for (Id i : {Id::Station, Id::Track, Id::Volume, Id::SourceRow, Id::Shuffle, Id::Close}) items_.push_back({i, {}});
    else if (tab_ == 1) {
        for (auto& l : *lists_) items_.push_back({Id::List, l.name});
        items_.push_back({Id::NewList, {}});
        items_.push_back({Id::Rescan, {}});
    } else for (Id i : {Id::Exit, Id::Ears, Id::Swim, Id::Spatial, Id::Missions, Id::Wheel, Id::PhoneIcon, Id::AutoHide}) items_.push_back({i, {}});
    selected_ = std::clamp(selected_, 0, int(items_.size()) - 1);
}

void App::navigate(Nav n) {
    if (n == Nav::None) return;
    last_input_ = now_;
    build_items();
    const int count = int(items_.size());
    switch (n) {
    case Nav::Up: selected_ = (selected_ + count - 1) % count; break;
    case Nav::Down: selected_ = (selected_ + 1) % count; break;
    case Nav::Left: activate(items_[size_t(selected_)], -1); break;
    case Nav::Right: activate(items_[size_t(selected_)], 1); break;
    case Nav::Accept: activate(items_[size_t(selected_)], 0); break;
    case Nav::TabPrev: tab_ = (tab_ + 2) % 3; selected_ = 0; break;
    case Nav::TabNext: tab_ = (tab_ + 1) % 3; selected_ = 0; break;
    case Nav::Back: menu_ = false; break;
    case Nav::None: break;
    }
}

static constexpr int kMusicRows = 5;

void App::navigate_music(Nav n) {
    static const Item rows[kMusicRows] = {{Id::Track, {}}, {Id::Volume, {}}, {Id::SourceRow, {}}, {Id::Ears, {}}, {Id::Station, {}}};
    switch (n) {
    case Nav::Up: music_row_ = (music_row_ + kMusicRows - 1) % kMusicRows; break;
    case Nav::Down: music_row_ = (music_row_ + 1) % kMusicRows; break;
    case Nav::Left: activate(rows[music_row_], -1); break;
    case Nav::Right: activate(rows[music_row_], 1); break;
    case Nav::Accept: activate(rows[music_row_], 0); break;
    case Nav::TabPrev: skip(false); break;
    case Nav::TabNext: skip(true); break;
    case Nav::Back: open_music(false); break;
    case Nav::None: break;
    }
}

void App::open_music(bool on) {
    if (on == music_) return;
    music_ = on;
    if (on) { menu_ = false; toast_until_ = -1; music_row_ = 0; }
    game_.phone_claim(on);
    engine_.want_cover(on); // cerrada, no se lee ninguna imagen
    if (media_) media_->want_cover(on);
}

std::string App::source_state() const {
    if (cfg_.source == Source::Local) return es_.scanning ? "Buscando música..." : es_.count ? std::to_string(es_.index) + " de " + std::to_string(es_.count) : es_.error;
    return !media_ ? "Spotify no disponible" : ms_.fault ? "Windows no responde" : ms_.available ? "Spotify conectado" : ms_.running ? "Spotify sin sesión" : "Spotify cerrado";
}

MenuRow App::row(const Item& it) const {
    auto on = [](bool b) { return std::string(b ? "Sí" : "No"); };
    static const char* exits[] = {"Sigue en el coche", "Pausa", "Te acompaña"};
    static const char* missions[] = {"Si hace falta", "Siempre", "Nunca"};
    const bool sp = cfg_.source == Source::Spotify;
    switch (it.id) {
    case Id::Station: return {"Emisora", !conflict_.empty() ? "Bloqueada" : cfg_.active ? yielding_ ? "En espera" : "Encendida" : "Apagada", -1, true};
    case Id::Track: return {(sp ? ms_.playing : engine_.playing() && !user_paused_) ? "Pausar / cambiar canción" : "Reproducir / cambiar canción", "", -1, true};
    case Id::Volume: return {"Volumen", sp ? "En Spotify" : std::to_string(int(std::lround(cfg_.volume * 100))) + " %", sp ? -1 : cfg_.volume, !sp};
    case Id::SourceRow: return {"Fuente", sp ? "Spotify" : "Música local", -1, true};
    case Id::Shuffle: return {"Orden aleatorio", on(cfg_.shuffle), -1, true};
    case Id::Exit: return {"Al salir del coche", exits[int(cfg_.exit_mode)], -1, true};
    case Id::Ears: return {"Auriculares", cfg_.ears == EarsMode::On ? "Puestos" : cfg_.ears == EarsMode::Off ? "Quitados" : ears_.on() ? "Auto: puestos" : "Auto: no", -1, true};
    case Id::Swim: return {"Callar al nadar", on(cfg_.swim_pause), -1, true};
    case Id::PhoneIcon: return {"Icono en el móvil", on(cfg_.phone_app), -1, true};
    case Id::Spatial: return {"Audio espacial", on(cfg_.spatial), -1, true};
    case Id::Missions: return {"Callar en misiones", missions[int(cfg_.missions)], -1, true};
    case Id::Wheel: return {"Emisora en la rueda", !cfg_.wheel_carrier ? "Ninguna" : cfg_.wheel_carrier == 0x8AA15692 ? "WKTT" : "Elegida", -1, true};
    case Id::AutoHide: return {"Ocultar el menú solo", cfg_.ui_auto_hide > 0 ? std::to_string(int(cfg_.ui_auto_hide)) + " s" : "No", -1, true};
    case Id::Rescan: return {"Volver a buscar música", es_.scanning ? "Buscando..." : ""};
    case Id::Close: return {"Cerrar", ""};
    case Id::NewList: return {"Nueva lista con esta canción", ""};
    case Id::List:
        for (auto& l : *lists_)
            if (l.name == it.arg)
                return {l.name, (l.editable && l.has_current ? "incluida, " : "") + std::to_string(l.count), -1, l.editable, l.name == es_.list};
        return {it.arg, ""};
    }
    return {};
}

std::string App::help(const Item& it) const {
    switch (it.id) {
    case Id::Station: return conflict_.empty() ? std::string("Ahora: ") + context_name(ctx_.now()) : conflict_ + " también controla la radio: quita uno de los dos";
    case Id::Track: return "Izquierda y derecha: anterior y siguiente";
    case Id::Exit: return "Qué hace la música si bajas sin auriculares";
    case Id::Ears:
        if (cfg_.ears != EarsMode::Auto) return "A mano: tú dices si los lleva puestos";
        return ears_.guessed() ? "Detectados por la radio a pie; no sabrá cuándo se los quita" : "Los de Jason y Lucía. Si no los detecta, ponlo a mano";
    case Id::Swim: return "Solo cuando la música va por los auriculares";
    case Id::PhoneIcon: return "Experimental. Sin él: abre este menú con el móvil en la mano";
    case Id::Spatial: return "El sonido sale del coche: distancia, dirección y puertas";
    case Id::Missions:
        if (cfg_.missions == MissionMode::Always) return mission_ < 0 ? "VISE no informa de las misiones: actúa como \"Si hace falta\"" : "Calla durante toda la misión";
        return cfg_.missions == MissionMode::Never ? "Solo calla en las cinemáticas" : "Calla en cinemáticas y si la misión controla la radio";
    case Id::Wheel: return cfg_.wheel_carrier ? "Al sintonizarla suena Vice Audio. Izquierda: quitar" : "Derecha: usar la última emisora sintonizada";
    case Id::List:
        for (auto& l : *lists_)
            if (l.name == it.arg) return l.editable ? "Aceptar: usar. Derecha: añadir esta canción. Izquierda: quitarla" : "Aceptar: usar esta lista";
        return "";
    case Id::NewList: return "Se guarda en tu carpeta de música";
    default: return "";
    }
}

void App::remember(const GameState& s) {
    if (s.in_vehicle != was_in_vehicle_ || s.ears != was_ears_) moved_at_ = now_;
    was_radio_on_ = (s.in_vehicle || s.ears) && s.game_radio_on;
    was_in_vehicle_ = s.in_vehicle;
    was_ears_ = s.ears;
    if (s.in_vehicle) car_ = s.vehicle;
}

// Reparto con la radio del juego, la del coche o la que se oye por los auriculares. Al encender Vice Audio, subir
// a un coche o ponerse los auriculares se apaga la original; si después el jugador sintoniza otra, manda el jugador.
void App::arbitrate_radio(const GameState& s, double now) {
    const bool listening = s.in_vehicle || s.ears;
    const bool entered = listening && (s.in_vehicle != was_in_vehicle_ || (s.in_vehicle ? !(s.vehicle == car_) : !was_ears_));
    if (entered) rearm();

    // Emisora original que hace de Vice Audio en la rueda. Solo se lee qué hay sintonizado.
    const uint32_t tuned = s.game_radio_on ? s.station : 0;
    if (tuned != station_) {
        station_ = tuned;
        station_since_ = now;
        // No cuenta la que suena al subir ni la que acaba de reponer el propio mod.
        carrier_armed_ = tuned && tuned == cfg_.wheel_carrier && now - entered_at_ > 4 && now - restored_at_ > 4;
    }
    if (tuned) last_station_ = tuned;
    if (carrier_armed_ && now - station_since_ >= 0.5) { // medio segundo: pasar por encima no la elige
        carrier_armed_ = false;
        set_active(true);
        rearm();
    }

    if (s.in_vehicle && s.wheel != Wheel::Unavailable && !entered && last_wheel_ != s.wheel) {
        if (s.wheel == Wheel::Tuned) set_active(true);
        else if (last_wheel_ == Wheel::Tuned) set_active(false, false);
    }
    last_wheel_ = s.in_vehicle ? s.wheel : Wheel::Unavailable;

    if (cfg_.active && listening && s.game_radio_on && s.wheel != Wheel::Tuned) {
        const bool grace = now - entered_at_ < 4.0;
        if (grace) {
            if (now - last_off_ >= 0.4) { game_.set_game_radio(false); last_off_ = now; (s.in_vehicle ? radio_ : foot_radio_).silenced(); }
        } else if (!was_radio_on_ && !(tuned && tuned == cfg_.wheel_carrier)) set_active(false, false); // encendida a propósito
        else rearm();        // sigue encendida: se reintenta
    }
    remember(s);
}

// Durante cinemáticas ya calla todo; aquí se cede la radio al guion de la misión.
bool App::update_yield(const GameState& s, double now) {
    mission_ = s.mission;
    const bool want = suspect_ || (cfg_.missions != MissionMode::Never && (s.scripted_radio || (cfg_.missions == MissionMode::Always && s.mission == 1)));
    if (want) yield_until_ = now + 2; // sin parpadeos entre dos fases de la misión
    const bool y = now < yield_until_;
    if (y && !yielding_) { radio_.give_back(now); foot_radio_.give_back(now); } // si la controla el guion, RadioGuard espera a que termine
    if (!y && yielding_ && cfg_.active) { radio_.take_back(); foot_radio_.take_back(); }
    if (y != yielding_) rearm();
    return yielding_ = y;
}

void App::update_local(const GameState& s, double now) {
    AcousticTarget t;
    bool present = false;
    if (cfg_.active && cfg_.source == Source::Local && !user_paused_ && !s.blocked) {
        if (route_ == Route::Cabin || route_ == Route::Ears) { // por los auriculares va en estéreo, sin posición
            present = true;
            t = interior(cfg_);
        } else if (route_ == Route::World && car_.valid() && s.source_ok) {
            t = exterior(cfg_, s.cabin, s.listener, s.source_pos, s.source_forward);
            present = t.gain > 0;
        }
    }
    if (now - moved_at_ < 0.8) t.smooth = 0.22f; // subir y bajar: transición gradual
    if (!present) t.gain = 0;
    if (present || t.cutoff_hz < 20000) engine_.set_target(t);
    else { t.cutoff_hz = 20000; engine_.set_target(t); }
    // Tras 3 s inaudible se detiene la decodificación.
    if (present) silent_since_ = -1;
    else if (silent_since_ < 0) silent_since_ = now;
    const bool idle = !present && (user_paused_ || !cfg_.active || now - silent_since_ > 3);
    engine_.set_playing(!idle && cfg_.active && cfg_.source == Source::Local);
}

// El juego no está para radio: carga, viaje rápido, cambio de personaje, cinemática o sin respuesta.
// Un parpadeo de menos de 0,75 s no corta la música y para volver se exige medio segundo estable.
void App::update_away(const GameState& s) {
    if (!s.ready || s.blocked) {
        back_since_ = -1;
        if (gone_since_ < 0) gone_since_ = now_;
        if (now_ - gone_since_ >= 0.75) away_ = true;
    } else {
        gone_since_ = -1;
        if (back_since_ < 0) back_since_ = now_;
        if (now_ - back_since_ >= 0.5) away_ = false;
    }
}

void App::update_spotify() {
    if (!media_) return;
    const bool selected = cfg_.source == Source::Spotify;
    if (!selected || !cfg_.active) goal_ = MediaGoal::Off;
    else goal_ = route_ == Route::Cabin || route_ == Route::Ears ? MediaGoal::Play : MediaGoal::Hold;
    media_->set_goal(goal_, selected && (menu_ || music_));
    if (!selected) return;
    media_->status(ms_);
    if (ms_.refused != refused_) { refused_ = ms_.refused; say("Spotify no aceptó la orden"); }
}

void App::update_notice(const GameState& s, double now) {
    const bool seen = menu_ || music_; // ya la está viendo en el panel
    if (!cfg_.active || user_paused_ || (!seen && now - announced_at_ < 6) || s.blocked || !(route_ == Route::Cabin || route_ == Route::Ears)) return;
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
    if (seen) return;
    const std::string body = t.artist.empty() ? t.title : t.title + " - " + t.artist;
    if (cfg_.native_notices && game_.notice(cfg_.station_name, body)) return;
    toast_text_.clear();
    toast_until_ = now + 4.5;
}

void App::tick(double now, const Input& in) {
    if (down_) return;
    now_ = now;
    beat_ = real_ms();
    engine_.heartbeat();
    engine_.status(es_);
    if (es_.note_serial != noted_) { noted_ = es_.note_serial; say(es_.note); }

    Demand need;
    const bool panel = menu_ || music_;
    need.source = cfg_.active && !was_in_vehicle_ && cfg_.source == Source::Local && car_.valid()
        && (route_ == Route::World || (route_ == Route::Silent && cfg_.exit_mode == ExitMode::World && !ears_.on()));
    need.foot = cfg_.active || cfg_.wheel_carrier || panel || foot_radio_.returning();
    need.ears = cfg_.ears == EarsMode::Auto && need.foot;
    GameState s = game_.poll(now, car_, need);
    update_away(s);
    if (s.ready && !s.blocked) {
        ears_.step(s, cfg_.ears, ctx_.activity(), now);
        here_car_ = s.in_vehicle;
        if (s.character && s.character != who_) { if (who_) rearm(); who_ = s.character; }
    }
    s.ears = ears_.on();
    const auto place = [&] {
        const Context c = ctx_.step(s, s.ears, away_, yielding_, now);
        shown_ctx_ = c;
        route_ = route_of(c, cfg_, s.ears);
    };
    if (!s.ready) { // carga o cambio de personaje: silencio y menú cerrado
        menu_ = false;
        open_music(false);
        engine_.set_playing(false);
        place();
        update_spotify();
        if (dirty_ && now - dirty_at_ > 1.5) queue_save();
        publish(now);
        return;
    }
    if (update_yield(s, now)) { // las variables de "antes" siguen al día; las decisiones esperan
        last_wheel_ = s.in_vehicle ? s.wheel : Wheel::Unavailable;
        remember(s);
    } else arbitrate_radio(s, now);
    place();

    std::copy(std::begin(s.phone_rect), std::end(s.phone_rect), phone_rect_);
    if (music_ && (!s.phone_open || s.blocked || !window())) open_music(false); // guardó el móvil
    if (s.app_launch) {
        if (window() && s.phone_open) open_music(true);
        else game_.phone_claim(false); // se le dice a VISE que ya ha terminado
    }
    if (in.menu && window()) { // con el móvil en la mano se abre Vice Music; si no, el menú
        if (music_) { open_music(false); menu_ = true; } // desde Vice Music, a los ajustes
        else if (!menu_ && s.phone_open) open_music(true);
        else menu_ = !menu_;
        toast_until_ = -1;
        last_input_ = now;
    }
    if (in.ears) {
        cfg_.ears = ears_.on() ? EarsMode::Off : EarsMode::On;
        changed();
        announce(cfg_.ears == EarsMode::On ? "Auriculares puestos\nLa música te acompaña" : "Auriculares quitados\nPara detectarlos, ponlo en Automático");
    }
    if (in.toggle) {
        const bool before = cfg_.active;
        set_active(!before);
        if (before != cfg_.active && (!cfg_.native_notices || !game_.notice(cfg_.station_name, cfg_.active ? "Encendida" : "Apagada"))) {
            if (cfg_.active) { toast_text_.clear(); toast_until_ = now + 4.5; }
        }
    }
    if (cfg_.active && in.next) skip(true);
    if (cfg_.active && in.prev) skip(false);
    if (menu_ && !in.menu) navigate(in.nav);
    if (music_ && !in.menu) navigate_music(in.nav);
    if (menu_ && cfg_.ui_auto_hide > 0 && now - last_input_ > cfg_.ui_auto_hide) menu_ = false;
    if (menu_ || music_) game_.hold_menu_controls();

    flush_announce(s);
    if (cfg_.active && !yielding_) { radio_.take_back(); foot_radio_.take_back(); }
    step_radio(s);

    // Recién bajado del coche: poll aún no traía la posición. Se conserva el objetivo un tick.
    const bool just_left = route_ == Route::World && !need.source && cfg_.active && car_.valid() && cfg_.source == Source::Local;
    if (!just_left) update_local(s, now);
    update_spotify();
    update_notice(s, now);

    if (dirty_ && now - dirty_at_ > 1.5) queue_save();
    publish(now);
}

void App::publish(double now) {
    View v;
    v.menu = menu_ && window();
    v.phone = music_ && window();
    v.toast = !menu_ && !music_ && window() && now < toast_until_;
    if (!v.menu && !v.toast && !v.phone) { // reposo: sin copias de texto en cada fotograma
        std::lock_guard l(view_mu_);
        view_.menu = view_.toast = view_.phone = false;
        view_.cover = nullptr;
        return;
    }
    v.active = cfg_.active;
    v.source = cfg_.source;
    v.station = cfg_.station_name;
    v.scale = cfg_.ui_scale;
    v.opacity = cfg_.ui_opacity;
    v.animations = cfg_.ui_animations;
    if (cfg_.source == Source::Local) {
        v.playing = engine_.playing() && !user_paused_;
        v.title = es_.has_track ? es_.track.title : es_.scanning ? "Buscando música..." : es_.error;
        v.artist = es_.track.artist;
        v.album = es_.track.album;
        v.cover = es_.cover;
        v.position = es_.position;
        v.duration = es_.duration;
        if (es_.count) v.hint = std::to_string(es_.index) + " de " + std::to_string(es_.count);
    } else {
        v.playing = ms_.playing;
        v.title = ms_.available ? ms_.track.title : ms_.fault ? "Windows no responde; reintentando" : ms_.running ? "Pulsa reproducir una vez en Spotify" : "Abre Spotify para controlarlo";
        v.artist = ms_.track.artist;
        v.album = ms_.track.album;
        v.cover = ms_.cover;
        v.position = ms_.position;
        v.duration = ms_.duration;
        v.hint = "Controlando la app de Spotify";
    }
    if (v.toast && !toast_text_.empty()) {
        const auto nl = toast_text_.find('\n');
        v.title = toast_text_.substr(0, nl);
        v.artist = nl == std::string::npos ? "" : toast_text_.substr(nl + 1);
    }
    if (v.menu) {
        static const std::vector<std::string> tabs{"Radio", "Listas", "Ajustes"};
        v.tabs = tabs;
        v.tab = tab_;
        build_items();
        v.selected = selected_;
        for (auto& it : items_) v.rows.push_back(row(it));
        if (auto h = help(items_[size_t(selected_)]); !h.empty()) v.hint = std::move(h);
        if (yielding_ && !suspect_) v.hint = "En espera: la misión controla la radio";
    }
    if (v.phone) {
        std::copy(std::begin(phone_rect_), std::end(phone_rect_), v.rect);
        v.link = source_state();
        v.selected = music_row_;
        for (Id i : {Id::Volume, Id::SourceRow, Id::Ears, Id::Station}) v.rows.push_back(row({i, {}}));
        v.hint = context_name(ctx_.now());
    }
    if (now < hint_until_) v.hint = hint_;
    std::lock_guard l(view_mu_);
    view_ = std::move(v);
}

Context App::context() const { return real_ms() - beat_ > 1500 ? Context::Paused : shown_ctx_.load(); }

View App::view() const {
    const bool paused = context() == Context::Paused; // que no quede un panel encima del menú de pausa del juego
    std::lock_guard l(view_mu_);
    View v = view_;
    if (paused) v.menu = v.toast = v.phone = false;
    return v;
}

} // namespace va
