#include "core/app.h"
#include "core/text.h"
#include <chrono>
#include <fstream>
#include <tuple>

namespace va {

static int64_t real_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static Config load_config(const std::filesystem::path& dir) {
    Config c;
    if (!Config::load(dir / "vice-audio.ini", c)) c.save(dir / "vice-audio.ini");
    return c;
}

App::App(std::filesystem::path data_dir, GameAdapter& game, std::unique_ptr<MediaControl> media, Options o, std::unique_ptr<LevelControl> level)
    : dir_(std::move(data_dir)), game_(game), media_(std::move(media)), level_(std::move(level)), cfg_(load_config(dir_)), engine_(o.open_device), on_radio_owed_(std::move(o.on_radio_owed)),
      links_(load_links(dir_ / "spotify-accesos.txt")), clipboard_(std::move(o.clipboard)), open_uri_(std::move(o.open_uri)), interop_(o.interop), log_(std::move(o.log)) {
    if (interop_) interop_->open(cfg_.interop_share, cfg_.interop_control);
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
    engine_.set_repeat(cfg_.repeat);
    engine_.set_crossfade_ms(cfg_.crossfade_ms);
    apply_idle_rule();
    if (cfg_.duck_new) { // una sola vez: queda anotado en el archivo
        changed();
        notices_.push("Ahora baja en llamadas y conversaciones\nSe cambia en Ajustes, Según la situación");
    }
    std::error_code ec;
    if (cfg_.music_dir.empty()) std::filesystem::create_directories(music_dir(), ec);
    engine_.set_library(music_dir(), cfg_.playlist, dir_);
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
    if (interop_) interop_->close();
    engine_.set_playing(false);
    if (dirty_) queue_save();
    { std::lock_guard l(save_mu_); save_quit_ = true; }
    save_cv_.notify_one();
    if (saver_.joinable()) saver_.join();
    engine_.stop();
    media_.reset(); // primero calla y después recupera su volumen
    level_.reset();
}

void App::stand_down(bool for_good) noexcept {
    try {
        game_.phone_native(false);
        open_panel(false);
        toast_until_ = -1;
        engine_.set_playing(false);
        radio_.give_back(now_);
        foot_radio_.give_back(now_);
        rearm(); // al volver, la radio que suena la habrá puesto el mod, no el jugador
        yield_until_ = -1;
        if (for_good && cfg_.active) { cfg_.active = false; parked_ = true; }
        if (media_) media_->set_goal(goal_ = !cfg_.active || goal_ == MediaGoal::Off ? MediaGoal::Off : MediaGoal::Hold, false);
        if (level_) goal_ == MediaGoal::Off ? level_->release() : level_->set({1, 0, 0.3f});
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
        if (level_ && goal_ != MediaGoal::Off) level_->set({1, 0, 0.3f});
        if (!radio_.returning() && !foot_radio_.returning()) return;
        GameState s = game_.poll(now, car_, Demand{false, true, false});
        if (s.wheel != Wheel::Unavailable) own_here_ = true;
    if (!cfg_.active || (s.ready && s.in_vehicle)) foot_pick_ = false;
    s.ears = ears_.on() || foot_pick_;
        step_radio(s);
    } catch (...) { // seguimos apartados: el siguiente intento lo decide RadioGuard
    }
}

void App::step_radio(const GameState& s) {
    const bool car = radio_.step(s, s.in_vehicle && s.vehicle_has_radio, now_), foot = foot_radio_.step(s, !s.in_vehicle && by_ear(s), now_);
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
    if (cleared) { notices_.push("Radio disponible\nYa no hay otro mod que la controle"); return; }
    if (cfg_.active) { set_active(false); parked_ = true; }
    notices_.push("Otro mod controla la radio\nQuita " + conflict_ + " o Vice Audio");
}

void App::flush_announce(const GameState& s) { // se espera a que haya partida y se pueda leer
    notices_.tick(now_);
    if (!notices_.pending() || s.blocked) return;
    std::string line = notices_.take(now_);
    if (const auto nl = line.find('\n'); nl != std::string::npos) line.replace(nl, 1, ". ");
    say(line);
    if (!cfg_.native_notices || !game_.notice(cfg_.station_name, line)) toast_until_ = now_ + 6;
}

void App::set_active(bool on, bool restore) {
    if (on && !conflict_.empty()) {
        notices_.push("No se puede encender\n" + conflict_ + " ya controla la radio");
        return;
    }
    if (on && !seat_.valid()) car_ours_ = true; // pedida a pie: también puede sonar en el coche que acaba de dejar
    if (on && car_yield_) { // la quiere en este vehículo
        yield_car(false);
        rearm();
        user_paused_ = false;
    }
    if (cfg_.active == on) return;
    cfg_.active = on;
    if (!on) {
        if (conflict_.empty()) note_car(CarChoice::Original);
        car_yield_ = false;
    }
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

bool App::sounding() const {
    return cfg_.source == Source::Spotify ? ms_.playing : engine_.playing() && !user_paused_ && !es_.ended;
}

void App::play_spotify(bool on) {
    media_->user_play(on);
    resumed_ = asked_on_ = on;
    asked_at_ = now_;
}

void App::toggle_play() {
    if (!on_here()) { set_active(true); return; }
    bool play = true;
    if (cfg_.source == Source::Spotify) {
        if (!media_) return;
        play = ms_.user_paused || !ms_.playing;
        play_spotify(play);
    } else if (es_.ended) { user_paused_ = false; engine_.replay(); }
    else if (user_paused_) user_paused_ = false;
    else if (engine_.playing()) { user_paused_ = true; play = false; }
    if (play && mix_.route == Route::Silent) say("Sonará en el coche o con los auriculares");
}

void App::skip(bool forward) {
    if (cfg_.source == Source::Spotify) {
        if (!media_) return;
        if (ms_.available && !(forward ? ms_.can_next : ms_.can_prev)) { say("Spotify no permite ese salto ahora"); return; }
        media_->skip(forward);
    }
    else forward ? engine_.next() : engine_.prev();
}

void App::seek(double seconds) {
    if (cfg_.source == Source::Local) engine_.seek(seconds);
    else if (media_) media_->ask(MediaCommand::Seek, seconds);
}

void App::play(std::string key, std::filesystem::path song, bool shuffle) {
    set_active(true);
    if (!cfg_.active) return; // otro mod controla la radio
    if (cfg_.source == Source::Spotify) say("Ahora suena tu música local");
    else if (mix_.route == Route::Silent) say("Sonará en el coche o con los auriculares");
    cfg_.source = Source::Local;
    source_parked_ = user_paused_ = false;
    if (shuffle && !cfg_.shuffle) { cfg_.shuffle = true; engine_.set_shuffle(true); }
    const LibraryPtr lib = engine_.library();
    cfg_.playlist = lib->lists.empty() || key == lib->lists.front().name ? "" : key;
    engine_.play(std::move(key), std::move(song));
    changed();
}

void App::list_renamed(const std::string& from, const std::string& to) {
    if (cfg_.playlist == from) { cfg_.playlist = to; changed(); }
}

void App::apply_idle_rule() { // en el menú de pausa el juego no llama al mod: lo aplican los hilos de cada fuente
    const Rule r = cfg_.rule(Moment::Menu);
    engine_.set_idle_level(r == Rule::Mute ? 0 : r == Rule::Duck ? cfg_.duck_level : 1);
    if (media_) media_->hold_when_idle(r == Rule::Mute);
    if (level_) level_->idle_gain(r == Rule::Mute ? 0 : r == Rule::Duck ? cfg_.duck_level : 1);
}

template <size_t N, class T> static T cycle(const T (&values)[N], T now, int step) { // a partir del valor más cercano
    size_t at = 0;
    for (size_t i = 1; i < N; ++i) if (std::abs(double(values[i]) - double(now)) < std::abs(double(values[at]) - double(now))) at = i;
    return values[size_t(int(at + N) + step) % N];
}

void App::change(Setting id, int dir) {
    const int step = dir == 0 ? 1 : dir;
    const bool sp = cfg_.source == Source::Spotify;
    const auto turn = [&](auto v) { return decltype(v)((int(v) + 3 + step) % 3); };
    if (id >= Setting::First) {
        const auto m = Moment(int(id) - int(Setting::First));
        cfg_.rule(m) = turn(cfg_.rule(m));
        apply_idle_rule();
        changed();
        return;
    }
    switch (id) {
    case Setting::Station: set_active(!on_here()); return;
    case Setting::Cars: cfg_.per_car = !cfg_.per_car; if (!cfg_.per_car) yield_car(false); break;
    case Setting::SourceRow:
        if (!media_ || !cfg_.spotify_enabled) { say("El control de Spotify no está disponible"); return; }
        source_parked_ = user_paused_ = false;
        cfg_.source = sp ? Source::Local : Source::Spotify;
        break;
    case Setting::Volume:
        if (dir == 0) return;
        if (sp) {
            if (volume() < 0) { say("El volumen de Spotify se ajusta en Spotify"); return; }
            cfg_.spotify_volume = std::clamp(std::round(cfg_.spotify_volume * 20 + float(dir)) / 20, 0.05f, 1.0f);
            break;
        }
        cfg_.volume = clamp01(std::round(cfg_.volume * 20 + float(dir)) / 20);
        engine_.set_volume(cfg_.volume);
        break;
    case Setting::Shuffle:
        if (sp) { if (media_ && ms_.can_shuffle) media_->ask(MediaCommand::Shuffle, !ms_.shuffle); return; }
        cfg_.shuffle = !cfg_.shuffle;
        engine_.set_shuffle(cfg_.shuffle);
        break;
    case Setting::RepeatRow:
        if (sp) { if (media_ && ms_.can_repeat) media_->ask(MediaCommand::Repeat, int(turn(ms_.repeat))); return; }
        cfg_.repeat = turn(cfg_.repeat);
        engine_.set_repeat(cfg_.repeat);
        break;
    case Setting::Crossfade: {
        static constexpr int ms[] = {0, 500, 900, 2000, 3000, 5000, 8000};
        engine_.set_crossfade_ms(cfg_.crossfade_ms = cycle(ms, cfg_.crossfade_ms, step));
        break;
    }
    case Setting::Exit: cfg_.exit_mode = turn(cfg_.exit_mode); break;
    case Setting::Spatial: cfg_.spatial = !cfg_.spatial; break;
    case Setting::CabinSound: cfg_.cabin_sound = !cfg_.cabin_sound; break;
    case Setting::RoomEcho: cfg_.room_echo = !cfg_.room_echo; break;
    case Setting::SpotifySound: if (!level_) return; cfg_.spotify_world = !cfg_.spotify_world; break;
    case Setting::OutputRow: cfg_.output = turn(cfg_.output); moved_at_ = now_; break;
    case Setting::PhonesRadio: cfg_.phones_radio = !cfg_.phones_radio; foot_ = {}; break;
    case Setting::Missions: cfg_.missions = MissionMode((int(cfg_.missions) + 4 + step) % 4); break;
    case Setting::DuckLevel: cfg_.duck_level = std::clamp(std::round(cfg_.duck_level * 10 + float(step)) / 10, 0.1f, 0.8f); apply_idle_rule(); break;
    case Setting::Wheel:
    {
        if (own_here_) { say("Elige Vice Music en la rueda del juego"); return; }
        const auto all = carriers();
        const auto at = std::find(all.begin(), all.end(), cfg_.wheel_carrier);
        const int n = int(all.size()), i = at == all.end() ? -1 : int(at - all.begin()); // -1: ninguna
        if (!n) { say("Sintoniza una emisora en la rueda del juego y vuelve"); return; }
        if (i < 0 && dir >= 0 && last_station_) cfg_.wheel_carrier = last_station_;
        else if (i >= 0 && dir == 0) cfg_.wheel_carrier = 0; // aceptar: poner o quitar
        else {
            const int to = (i + 1 + (dir < 0 ? n : 1)) % (n + 1) - 1;
            cfg_.wheel_carrier = to < 0 ? 0 : all[size_t(to)];
        }
        dial_.reset(); // elegirla no la enciende en este momento
        break;
    }
    case Setting::PhoneIcon: if (!phone_ui_) return; cfg_.phone_app = !cfg_.phone_app; game_.phone_icon(cfg_.phone_app); break;
    case Setting::PhoneNative: if (!phone_ui_ || !cfg_.phone_app) return; cfg_.phone_native = !cfg_.phone_native; break; // se aplica en el fotograma siguiente
    case Setting::AutoHide: {
        static constexpr float t[] = {0, 6, 12, 30};
        cfg_.ui_auto_hide = cycle(t, cfg_.ui_auto_hide, step);
        break;
    }
    case Setting::Popups: cfg_.ui_popups = !cfg_.ui_popups; break;
    case Setting::Rescan: if (dir == 0) engine_.set_library(music_dir(), cfg_.playlist); return;
    default: return;
    }
    changed();
}

void App::open_panel(bool on, bool docked) {
    if (on == panel_) return;
    panel_ = on;
    if (on) {
        docked_ = docked;
        toast_until_ = -1;
        last_input_ = now_;
        next_view_ = 0;
        music_.open(now_);
    } else music_.close();
    if (docked_) game_.phone_claim(on);
    engine_.want_cover(on); // cerrada, no se lee ninguna imagen
    if (media_) media_->want_cover(on);
}

std::string App::status_line() const {
    if (!conflict_.empty()) return conflict_ + " controla la radio";
    if (!cfg_.active) return "Emisora apagada";
    if (yielding_ && !suspect_) return "En espera: la misión controla la radio";
    const std::string why = pause_reason(), where = !why.empty() ? why : mix_.route == Route::Phone ? "Altavoz del teléfono" : context_name(ctx_.now());
    if (cfg_.source == Source::Local) return where + (es_.count ? " · " + std::to_string(es_.index) + " de " + std::to_string(es_.count) : "");
    return where + " · " + (!media_ ? "Spotify no disponible" : ms_.fault ? "Windows no responde" : ms_.available ? mixer_on() && !level_->ready() ? "Spotify conectado, sin su volumen" : "Spotify conectado" : ms_.running ? "Spotify sin sesión" : "Spotify cerrado");
}

Row App::row(Setting id) const {
    const bool sp = cfg_.source == Source::Spotify;
    const auto on = [](bool b) { return std::string(b ? "Sí" : "No"); };
    const auto pct = [](float v) { return std::to_string(int(std::lround(v * 100))) + " %"; };
    const auto make = [](std::string label, std::string value, bool arrows = true, float bar = -1) {
        Row r;
        r.label = std::move(label);
        r.value = std::move(value);
        r.arrows = arrows;
        r.bar = bar;
        return r;
    };
    if (id >= Setting::First) {
        static constexpr const char* names[kMoments] = {"Nadando", "Conversaciones", "Llamadas", "Cinemáticas", "Combates", "Menú de pausa", "Cargas", "Cambio de personaje", "Motor apagado"};
        static constexpr const char* rules[] = {"Sigue", "Baja", "Calla"};
        const int i = int(id) - int(Setting::First);
        return make(names[i], rules[int(cfg_.rules[size_t(i)])]);
    }
    static constexpr const char* repeats[] = {"La lista", "Esta canción", "No"};
    static constexpr const char* exits[] = {"Sigue en el coche", "Pausa", "Te acompaña"};
    static constexpr const char* missions[] = {"Calla si hace falta", "Calla siempre", "Sigue", "Baja"};
    switch (id) {
    case Setting::Station: return make("Emisora", !conflict_.empty() ? "Bloqueada" : cfg_.active ? yielding_ ? "En espera" : car_yield_ ? "Radio original" : "Encendida" : "Apagada");
    case Setting::Cars: return make("Al subir", cfg_.per_car ? "Lo de cada coche" : "Siempre Vice Music");
    case Setting::SourceRow: return make("Fuente", sp ? "Spotify" : "Música local", media_ && cfg_.spotify_enabled);
    case Setting::Volume: return volume() < 0 ? make("Volumen", "En Spotify", false) : make("Volumen", pct(volume()), true, volume());
    case Setting::Shuffle: return sp && !ms_.can_shuffle ? make("Orden aleatorio", "En Spotify", false) : make("Orden aleatorio", on(sp ? ms_.shuffle : cfg_.shuffle));
    case Setting::RepeatRow: return sp && !ms_.can_repeat ? make("Repetir", "En Spotify", false) : make("Repetir", repeats[int(sp ? ms_.repeat : cfg_.repeat)]);
    case Setting::Crossfade: {
        const int d = cfg_.crossfade_ms / 100;
        return make("Fundido", !d ? "No" : std::to_string(d / 10) + (d % 10 ? "," + std::to_string(d % 10) : "") + " s");
    }
    case Setting::Exit: return make("Al salir", exits[int(cfg_.exit_mode)]);
    case Setting::Spatial: return make("Audio espacial", on(cfg_.spatial));
    case Setting::CabinSound: return make("Aislamiento del coche", on(cfg_.cabin_sound));
    case Setting::RoomEcho: return make("Eco en garajes", on(cfg_.room_echo));
    case Setting::SpotifySound: return level_ ? make("Spotify en el mundo", on(cfg_.spotify_world)) : make("Spotify en el mundo", "No disponible", false);
    case Setting::OutputRow: {
        static constexpr const char* outs[] = {"", "Auriculares", "Vehículo", "Altavoz del teléfono"};
        return make("Salida", cfg_.output != Output::Auto ? outs[int(cfg_.output)] : here_car_ ? "Automática: vehículo" : ears_.on() ? "Automática: auriculares" : "Automática");
    }
    case Setting::PhonesRadio: return make("Radio a pie", cfg_.phones_radio ? "Vice Music" : "La del juego");
    case Setting::Missions: return make("Misiones", missions[int(cfg_.missions)]);
    case Setting::DuckLevel: return make("Volumen bajo", pct(cfg_.duck_level), true, cfg_.duck_level);
    case Setting::Wheel: return make("Emisora en la rueda", own_here_ ? "Vice Music" : carrier_name());
    case Setting::PhoneIcon: return phone_ui_ ? make("Icono en el móvil", on(cfg_.phone_app)) : make("Icono en el móvil", "No disponible", false);
    case Setting::PhoneNative: return phone_ui_ && cfg_.phone_app ? make("Móvil nativo (prueba)", on(cfg_.phone_native)) : make("Móvil nativo (prueba)", "No disponible", false);
    case Setting::AutoHide: return make("Ocultar solo", cfg_.ui_auto_hide > 0 ? std::to_string(int(cfg_.ui_auto_hide)) + " s" : "No");
    case Setting::Popups: return make("Avisos flotantes", on(cfg_.ui_popups));
    case Setting::Rescan: return make("Volver a buscar", es_.scanning ? "Buscando..." : "", false);
    default: return {};
    }
}

std::string App::help(Setting id) const {
    const bool sp = cfg_.source == Source::Spotify;
    if (id >= Setting::First) {
        const auto m = Moment(int(id) - int(Setting::First));
        if (sp && !mixer_on() && cfg_.rule(m) == Rule::Duck) return "Activa \"Spotify en el mundo\" para que pueda bajar";
        switch (m) {
        case Moment::Swim: return "Cuando lleva los auriculares";
        case Moment::Talk: return "Conversaciones del guion. Al terminar vuelve a su volumen";
        case Moment::Call: return "Desde que suena el teléfono hasta que cuelga";
        case Moment::Combat: return "Experimental: vuelve cuatro segundos después";
        case Moment::Engine: return "Experimental: dentro del coche, con el motor parado";
        case Moment::Menu: return "Como mucho durante diez minutos";
        default: return "";
        }
    }
    switch (id) {
    case Setting::Station: return conflict_.empty() ? std::string("Ahora: ") + context_name(ctx_.now()) : conflict_ + " también controla la radio: quita uno de los dos";
    case Setting::SourceRow: return sp ? "Elige allí la canción o la playlist; aquí la controlas" : "";
    case Setting::Crossfade: return sp ? "Solo para tu música; en Spotify se ajusta allí" : "Entre una canción y la siguiente";
    case Setting::Cars: return cfg_.per_car ? "Los que no conoce conservan su radio original" : "Suena también en los de desconocidos";
    case Setting::Exit: return "Qué hace la música si bajas sin auriculares";
    case Setting::Volume: return sp && mixer_on() ? "Al apagar, vuelve el que tenías en Windows" : "";
    case Setting::SpotifySound: return "Distancia, lado y fundidos con el volumen de Windows";
    case Setting::RoomEcho: return "Si tú y el coche estáis en el mismo garaje";
    case Setting::Spatial: return sp && !mixer_on() ? "Con Spotify necesita \"Spotify en el mundo\"" : "El sonido sale del coche: distancia, dirección y puertas";
    case Setting::CabinSound: return sp ? "Al abrir ventanillas o techo, Spotify baja para que oigas la calle" : "Al abrir ventanillas o techo, la música cede sitio a la calle";
    case Setting::OutputRow:
        if (cfg_.output == Output::Ears) return "A pie la oyes siempre, con el móvil guardado. En un vehículo pasa a sus altavoces";
        if (cfg_.output == Output::Car) return "Solo por el coche: al bajar se queda sonando en él";
        if (cfg_.output == Output::Phone) return sp ? "Más floja; guardado, más aún. Con Spotify no cambia el timbre" : "Floja y sin graves; guardado en el bolsillo, apagada";
        return ears_.guessed() ? "Auriculares detectados por la radio a pie; no sabrá cuándo se los quita" : "El vehículo, o a pie los auriculares que lleve puestos";
    case Setting::PhonesRadio: return cfg_.phones_radio ? "Al encender la radio a pie suena Vice Music. Otra vez: la original" : "Al encender la radio a pie suena la original";
    case Setting::PhoneIcon: return !phone_ui_ ? "Con LMB 0.9.1 hace falta VISE 1.1.0 o posterior"
        : !cfg_.phone_app ? "Sin él: abre este menú con el móvil en la mano"
        : tile_ == Tile::Shown ? "Ya está en la pantalla de inicio del móvil"
        : tile_ == Tile::Refused ? "VISE no lo ha aceptado. Abre este menú con el móvil en la mano"
        : "Aparece al abrir el móvil; si no lo ves, mira en la página siguiente";
    case Setting::PhoneNative: return !phone_ui_ || !cfg_.phone_app ? "Necesita el icono en el móvil"
        : !cfg_.phone_native ? "El icono abre unas filas de texto del propio móvil, sin ventana"
        : native_.refused ? "El juego o VISE no lo admiten: el icono abre este menú"
        : native_.rows ? "Guarda y saca el móvil. Este menú sigue en su tecla" : "Se comprueba al poner el icono";
    case Setting::Missions:
        if (mission_ < 0 && (cfg_.missions == MissionMode::Always || cfg_.missions == MissionMode::Duck)) return "VISE no informa de las misiones: calla solo si hace falta";
        return cfg_.missions == MissionMode::Auto ? "Calla si la misión controla la radio" : "";
    case Setting::DuckLevel: return "Cuánto queda de la música donde has elegido \"Baja\"";
    case Setting::Wheel: return own_here_ ? "Está en la rueda del juego, con las demás" : cfg_.wheel_carrier ? cfg_.wheel_carrier == last_station_ ? "La última que has oído. Al sintonizarla suena Vice Music" : "Al sintonizarla suena Vice Music. Aceptar: quitar"
        : last_station_ || !game_.stations().empty() ? "Elige una original como interruptor; las demás siguen igual" : "Sintoniza una emisora en la rueda del juego y vuelve";
    case Setting::AutoHide: return "Solo el panel; sobre el móvil no se oculta";
    case Setting::Popups: return cfg_.ui_popups ? "Con G-SYNC o VRR, ponlo en No si al salir un aviso notas un tirón" : "La ventana solo aparece cuando abres este menú";
    case Setting::Rescan: return "Busca canciones y listas nuevas en tu carpeta";
    default: return "";
    }
}

// Las del juego y, si no están entre ellas, la última que ha sonado (la puede añadir otro mod) y la elegida.
std::vector<uint32_t> App::carriers() const {
    std::vector<uint32_t> v = game_.stations();
    for (uint32_t h : {last_station_, cfg_.wheel_carrier}) if (h && std::find(v.begin(), v.end(), h) == v.end()) v.push_back(h);
    return v;
}

std::string App::carrier_name() const {
    if (!cfg_.wheel_carrier) return "Ninguna";
    if (cfg_.wheel_carrier == 0x8AA15692) return "WKTT"; // la única cuyo nombre se puede saber
    const auto& v = game_.stations();
    const auto at = std::find(v.begin(), v.end(), cfg_.wheel_carrier);
    return at == v.end() ? "Elegida" : std::to_string(at - v.begin() + 1) + " de " + std::to_string(v.size());
}

// Por qué calla estando encendida: no es lo mismo que la pare el jugador, la distancia o el juego.
std::string App::pause_reason() const {
    if (!cfg_.active) return "";
    if (cfg_.source == Source::Spotify ? ms_.user_paused : user_paused_) return "En pausa";
    if (yielding_) return "En pausa: la misión usa la radio";
    if (car_yield_) return "Suena la radio de este vehículo";
    if (score_.on) return "En pausa: música de la misión";
    if (mix_.route == Route::World) return sounding() ? "" : "En pausa: estás lejos del coche";
    if (mix_.route != Route::Silent) return "";
    if (shown_ctx_ == Context::OnFoot || (shown_ctx_ == Context::Swimming && !ears_.on())) return shown_ctx_ == Context::Swimming ? "En pausa: nadando" : "En pausa: sonará en el coche o con auriculares";
    return std::string("En pausa: ") + (moments_.on(Moment::Talk) ? "conversación" : moments_.on(Moment::Call) ? "llamada" : moments_.on(Moment::Combat) ? "combate"
        : moments_.on(Moment::Engine) ? "motor apagado" : context_name(shown_ctx_));
}

void App::announce_active() {
    if (hosted_ || (cfg_.native_notices && game_.notice(cfg_.station_name, cfg_.active ? "Encendida" : "Apagada"))) return;
    if (cfg_.active) { notices_.clear(); toast_until_ = now_ + 4.5; }
}

// Los auriculares no tienen control propio en VISE, pero encenderlos a pie enciende la radio del juego. Si el jugador
// la enciende sin elegir otra emisora, suena Vice Audio; si la enciende con Vice Audio sonando, vuelve la original.
void App::watch_headphones(const GameState& s, double now) {
    const uint32_t station = foot_.station;
    if (!s.in_vehicle && s.game_radio_on && s.station) foot_.station = s.station;
    if (!cfg_.phones_radio || own_here_ || cfg_.active || !conflict_.empty() || s.in_vehicle || s.blocked || now - restored_at_ < 1) {
        foot_.off = false;
        foot_.off_since = foot_.on_at = -1;
        return;
    }
    if (!s.game_radio_on) { // medio segundo: al cambiar de emisora calla un instante
        if (foot_.off_since < 0) foot_.off_since = now;
        if (now - foot_.off_since >= 0.5) foot_.off = true;
        foot_.on_at = -1;
        return;
    }
    foot_.off_since = -1;
    if (std::exchange(foot_.off, false) && (!station || !s.station || s.station == station)) foot_.on_at = now;
    if (foot_.on_at < 0) return;
    if (s.station && station && s.station != station) { foot_.on_at = -1; return; } // ha elegido otra
    if (now - foot_.on_at > 3) foot_.on_at = -1; // no lleva auriculares: no es cosa nuestra
    else if (s.ears && now - foot_.on_at >= 0.3) {
        foot_.on_at = -1;
        set_active(true);
        announce_active();
    }
}

void App::remember(const GameState& s) {
    if (s.in_vehicle != was_in_vehicle_ || by_ear(s) != was_ears_) moved_at_ = now_;
    was_radio_on_ = (s.in_vehicle || by_ear(s)) && s.game_radio_on;
    was_in_vehicle_ = s.in_vehicle;
    was_ears_ = by_ear(s);
    if (s.in_vehicle) { car_ = s.vehicle; car_ours_ = !car_yield_; }
}

void App::yield_car(bool y) {
    if (y == car_yield_) return;
    car_yield_ = y;
    if (y) radio_.give_back(now_); // si la apagamos en otro coche, el juego puede haberla dejado apagada en todos
    else if (cfg_.active) radio_.take_back();
}

void App::note_car(CarChoice c) {
    if (!cfg_.per_car) return;
    if (!seat_.valid()) { // apagada a pie mientras sonaba en el coche
        if (mix_.route == Route::World && car_.valid()) cars_.put(car_, who_, c);
        return;
    }
    car_guess_ = false;
    cars_.put(seat_, seat_who_, c);
    if (seat_own_ && note(cfg_.cars, seat_who_, seat_model_, c)) changed();
}

// Al subir a un vehículo: el conocido recupera lo que tenía; el desconocido conserva su radio original.
void App::choose_car(const GameState& s, double now) {
    if (s.blocked) return;
    if (!s.in_vehicle) {
        if (seat_.valid()) { seat_ = {}; yield_car(false); }
        return;
    }
    const uint32_t who = s.character ? s.character : who_;
    if (!(s.vehicle == seat_) || who != seat_who_) {
        seat_ = s.vehicle;
        seat_who_ = who;
        seated_at_ = now;
        seat_own_ = car_guess_ = false;
        if (!cfg_.per_car) return yield_car(false);
        CarChoice c = cars_.find(seat_, who);
        if (c == CarChoice::None && s.stolen == 0 && s.mission != 1) { // de otra partida: solo se reconoce el modelo
            c = noted(cfg_.cars, who, s.vehicle_model);
            car_guess_ = c != CarChoice::None;
        }
        if (c == CarChoice::None || c == CarChoice::Original) {
            yield_car(cfg_.active);
            if (car_yield_ && !car_told_) {
                car_told_ = true;
                notices_.push("Radio original de este vehículo\nPara Vice Music: F3 o mantener LB + abajo");
            }
            return;
        }
        yield_car(false);
        if (!conflict_.empty()) return;
        const Source src = c == CarChoice::Spotify && media_ && cfg_.spotify_enabled ? Source::Spotify : Source::Local;
        if ((!cfg_.active || !sounding()) && src != cfg_.source && !source_parked_ && !(cfg_.source == Source::Spotify ? ms_.user_paused : user_paused_)) { cfg_.source = src; changed(); } // si ya suena algo, sigue
        if (!cfg_.active) {
            const bool paused = user_paused_;
            set_active(true);
            user_paused_ = paused; // la pausa del jugador no la quita subir a un coche
        }
        return;
    }
    if (car_guess_ && s.stolen == 1) { car_guess_ = false; yield_car(cfg_.active); } // solo se parecía al suyo
    seat_model_ = s.vehicle_model;
    if (now - seated_at_ >= 5) seat_own_ = s.stolen == 0 && s.mission != 1; // lo bastante suyo para recordarlo entre partidas
    if (on_here() && !yielding_ && !car_guess_ && conflict_.empty()) note_car(cfg_.source == Source::Spotify ? CarChoice::Spotify : CarChoice::Local);
}

// El jugador ha elegido Vice Music en la rueda (o, con found, ya estaba elegida en este coche: se respetan sus pausas).
void App::pick_station(const GameState& s, bool own, bool found) {
    if (found && !s.in_vehicle && !by_ear(s)) { wheel_note("la emisora propia esta puesta a pie, sin auriculares: no se toca nada"); return; }
    wheel_note(std::string(found ? "ya estaba puesta" : "elegida en la rueda") + (own ? " la emisora propia" : " la emisora original que hace de interruptor") + (cfg_.active ? "; ya estaba encendida" : ""));
    if (!conflict_.empty()) wheel_note("bloqueada: " + conflict_ + " controla la radio");
    const bool paused = user_paused_, was = on_here(), can = media_ && cfg_.spotify_enabled;
    if (!found && cfg_.wheel_spotify && cfg_.source != Source::Spotify) {
        if (!can) wheel_note(media_ ? "Spotify esta desactivado en vice-audio.ini: suena la musica local" : "sin control de Spotify en esta sesion: suena la musica local");
        else { cfg_.source = Source::Spotify; source_parked_ = false; changed(); }
    }
    set_active(true);
    if (!cfg_.active) return;
    if (found) user_paused_ = paused;
    else {
        user_paused_ = false;
        if (cfg_.source == Source::Spotify && media_) play_spotify(true); // también si la había pausado: elegirla es pedir que suene
        else if (es_.ended) toggle_play();
        if (!s.in_vehicle) foot_pick_ = true;
    }
    if (own) entered_at_ = -100; // no emite nada: no hay radio original que apagar
    else rearm();
    if (!was || !found) announce_active();
}

void App::wheel_note(const std::string& line) {
    if (notes_ > 600) return;
    char t[32];
    std::snprintf(t, sizeof t, "[%8.2f] ", now_);
    std::string out = "Rueda: " + line;
    if (++notes_ > 600) out = "Rueda: demasiadas lineas; no se anota mas hasta reiniciar";
    if (log_) log_(out);
    background([f = dir_ / "rueda.txt", first = notes_ == 1, l = t + out + "\n"] { std::ofstream(f, first ? std::ios::trunc : std::ios::app) << l; });
}

// Una línea cada vez que cambia algo de lo que decide la rueda. Sin títulos, cuentas ni rutas.
void App::trace(const GameState& s) {
    const auto yes = [](bool v) { return v ? "si" : "no"; };
    char hash[16];
    std::snprintf(hash, sizeof hash, "%08X", unsigned(s.dial));
    std::string t = std::string(!s.ready ? "sin datos" : s.blocked ? "bloqueado" : s.in_vehicle ? "coche" : "a pie") + " emisora=" + hash + (s.wheel == Wheel::Tuned ? "(propia)" : s.dial && s.dial == cfg_.wheel_carrier ? "(elegida)" : "")
        + " radio=" + yes(s.game_radio_on) + " propia_en_rueda=" + yes(s.wheel != Wheel::Unavailable) + " auriculares=" + yes(s.ears) + " | encendida=" + yes(cfg_.active) + " cede_mision=" + yes(yielding_)
        + " cede_coche=" + yes(car_yield_) + (conflict_.empty() ? "" : " conflicto=si") + " salida=" + std::to_string(int(mix_.route)) + " fuente=" + (cfg_.source == Source::Spotify ? "spotify" : "local");
    if (cfg_.source == Source::Spotify)
        t += std::string(" objetivo=") + (goal_ == MediaGoal::Play ? "sonar" : goal_ == MediaGoal::Hold ? "callar" : "nada") + " | Spotify sesion=" + yes(ms_.available) + " abierto=" + yes(ms_.running) + " suena=" + yes(ms_.playing)
            + " pausa_del_usuario=" + yes(ms_.user_paused) + " rechazos=" + std::to_string(ms_.refused) + (ms_.fault ? " windows_no_responde" : "");
    if (t == traced_) return;
    traced_ = t;
    wheel_note(t);
}

// Reparto con la radio del juego, la del coche o la que se oye por los auriculares. Al encender Vice Audio, subir
// a un coche o ponerse los auriculares se apaga la original; si después el jugador sintoniza otra, manda el jugador.
void App::arbitrate_radio(const GameState& s, double now) {
    const bool listening = s.in_vehicle || by_ear(s);
    const bool entered = listening && (s.in_vehicle != was_in_vehicle_ || (s.in_vehicle ? !(s.vehicle == car_) : !was_ears_));
    // Al subir, o al arrancar el motor, el juego enciende la radio por su cuenta y puede tardar. La primera vez no
    // es una elección del jugador; las siguientes sí.
    if (entered || (s.in_vehicle && engine_was_off_ && !s.engine_off)) { greeted_ = false; greet_at_ = now; }
    engine_was_off_ = s.in_vehicle && s.engine_off;
    const bool greeting = s.in_vehicle && !greeted_ && now - greet_at_ < 20;
    if (listening && s.game_radio_on) greeted_ = true;
    if (entered || (greeting && greeted_ && on_here())) rearm();

    // Lo elegido en la rueda. Solo se lee.
    const uint32_t tuned = s.game_radio_on ? s.station : 0, dial = s.dial ? s.dial : tuned;
    if (tuned && s.wheel != Wheel::Tuned) last_station_ = tuned;
    const bool own = s.wheel == Wheel::Tuned, carrier = !own && !own_here_ && dial && dial == cfg_.wheel_carrier;
    const auto what = dial_.step({true, s.in_vehicle != was_in_vehicle_ || (s.in_vehicle && !(s.vehicle == car_)), now - greet_at_ < 4, now - restored_at_ < 4, s.game_radio_on, dial,
                                  own ? RadioDial::Kind::Own : carrier ? RadioDial::Kind::Carrier : RadioDial::Kind::Other}, now);
    if (*dial_.why() && note_why_ != dial_.why()) wheel_note(std::string("no se enciende: ") + (note_why_ = dial_.why()));
    if (what == RadioDial::Event::Picked || what == RadioDial::Event::Found) pick_station(s, own, what == RadioDial::Event::Found);
    else if (what == RadioDial::Event::Left) {
        const bool heard_here = s.in_vehicle || by_ear(s) || foot_pick_;
        wheel_note(!on_here() ? "otra emisora: Vice Music no sonaba aqui" : heard_here ? "otra emisora o radio apagada: se para Vice Music" : "otra emisora a pie sin auriculares: sigue en el coche");
        if (on_here() && heard_here) set_active(false, false);
        foot_pick_ = false;
    }

    if (on_here() && listening && s.game_radio_on && !own && !dial_.changing(dial, s.game_radio_on, carrier)) {
        const bool grace = now - entered_at_ < 4.0;
        if (grace) {
            if (now - last_off_ >= 0.4) { game_.set_game_radio(false); last_off_ = now; (s.in_vehicle ? radio_ : foot_radio_).silenced(); }
        } else if (!was_radio_on_ && !carrier) { wheel_note("el jugador enciende la radio original: se para Vice Music"); set_active(false, false); }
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
    if (!y && yielding_ && cfg_.active) { if (!car_yield_) radio_.take_back(); foot_radio_.take_back(); }
    if (y != yielding_) rearm();
    return yielding_ = y;
}

AcousticTarget App::heard(const GameState& s, bool world) const {
    AcousticTarget t;
    if (mix_.route == Route::Cabin) return interior(cfg_, ride_);
    if (mix_.route == Route::Phone) t = phone_speaker(s.phone_open || !s.phone_ui); // sin noticias del móvil, en la mano
    else if (mix_.route == Route::Ears) t = headphones();
    else if (mix_.route == Route::World && world && car_.valid() && s.source_ok) t = exterior(cfg_, s.cabin, s.listener, s.source_pos, s.source_forward, s.walls, s.room);
    return s.underwater ? underwater(t) : t;
}

float App::volume() const {
    return cfg_.source == Source::Local ? cfg_.volume : mixer_on() && level_->ready() ? cfg_.spotify_volume : -1;
}

void App::update_local(const GameState& s, double now) {
    const bool on = cfg_.active && cfg_.source == Source::Local && !user_paused_;
    if (s.ready && !s.blocked && s.in_vehicle) ride_ = s.cabin;
    if (on && mix_.route == Route::World && (!s.ready || s.blocked)) return; // parpadeo: sigue sonando donde estaba
    AcousticTarget t;
    if (on) t = heard(s, true);
    const bool present = t.gain > 0;
    t.gain *= mix_.level;
    if (now - level_at_ < 2) t.smooth = 0.35f;      // conversaciones: baja y vuelve poco a poco
    if (now - moved_at_ < 0.8) t.smooth = 0.22f;    // subir y bajar: transición gradual
    engine_.set_target(t);
    // Tras 3 s inaudible se detiene la decodificación.
    if (present) silent_since_ = -1;
    else if (silent_since_ < 0) silent_since_ = now;
    const bool idle = !present && (user_paused_ || !cfg_.active || now - silent_since_ > 3);
    engine_.set_playing(!idle && cfg_.active && cfg_.source == Source::Local);
}

bool App::matters(Moment m) const {
    const Rule r = cfg_.rule(m);
    return cfg_.active && (r == Rule::Mute || (r == Rule::Duck && (cfg_.source == Source::Local || mixer_on())));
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

// Spotify pone el sonido; Windows, su volumen. Aquí se decide si debe sonar y cuánto debe oírse.
void App::update_spotify(const GameState& s, bool just_left) {
    if (!media_) return;
    const bool selected = cfg_.source == Source::Spotify, on = selected && cfg_.active;
    const bool ok = on && mixer_on() && level_->ready();
    const bool blink = mix_.route == Route::World && (!s.ready || s.blocked || just_left); // sigue como estaba
    if (!blink) remote_ = heard(s, ok);
    bool play = mix_.route == Route::Cabin || mix_.route == Route::Ears || mix_.route == Route::Phone;
    const float edge = goal_ == MediaGoal::Hold ? 0.015f : 0.004f; // con margen: en el límite no se pausa y reanuda sin parar
    if (play || (ok && blink && now_ - heard_at_ < 1) || (ok && remote_.gain > edge)) heard_at_ = now_;
    if (mix_.route == Route::World && ok) play = now_ - heard_at_ < 1; // lejos deja de oírse y se pausa; al volver, sigue

    MediaGoal want = !on ? MediaGoal::Off : play ? MediaGoal::Play : MediaGoal::Hold;
    const bool fading = ok && want == MediaGoal::Hold && goal_ == MediaGoal::Play && ms_.playing;
    if (!fading) fade_at_ = -1;
    else {
        if (fade_at_ < 0) fade_at_ = now_;
        if (now_ - fade_at_ < 0.35) want = MediaGoal::Play; // baja antes de callar
    }
    const bool starts = want == MediaGoal::Play && goal_ != MediaGoal::Play && !ms_.playing;
    if (goal_ != want) { if (want == MediaGoal::Hold) held_at_ = now_; if (want == MediaGoal::Off) off_at_ = now_; }
    goal_ = want;
    if (level_) { // antes que la orden: al volver a sonar ya está en silencio
        if (on && mixer_on()) {
            const bool stopping = goal_ == MediaGoal::Hold && ms_.playing && now_ - held_at_ < 2;
            LevelGoal g = level_of(remote_);
            g.gain *= mix_.level * cfg_.spotify_volume;
            if (now_ - level_at_ < 2) g.smooth = 0.35f;
            if (now_ - moved_at_ < 0.8) g.smooth = 0.22f;
            if (fading || stopping) g = {0, g.pan, 0.09f};
            else if (goal_ == MediaGoal::Hold || (ms_.user_paused && !resumed_)) g = {1, 0, 0.05f}; // callada: en Windows, lo que tenía el usuario
            level_->set(g, starts || (resumed_ && !ms_.playing));
        } else if (selected && cfg_.spotify_world && ms_.playing && now_ - off_at_ < 0.6) level_->set({0, 0, 0.04f}); // callada mientras se para
        else if (selected || !ms_.playing || now_ - off_at_ > 2) level_->release();
    }
    media_->set_goal(goal_, selected && panel_);
    if (!selected && !(level_ && now_ - off_at_ <= 2)) return;
    if (ms_.playing) resumed_ = false;
    media_->status(ms_);
    if (!selected) return;
    if (ms_.refused != refused_) { refused_ = ms_.refused; say("Spotify no aceptó la orden"); }
}

// ---- Accesos a Spotify ------------------------------------------------------------------------

void App::store_links() { background([all = links_, f = dir_ / "spotify-accesos.txt"] { save_links(f, all); }); }

void App::add_link() {
    if (!clipboard_) { say("Portapapeles no disponible"); return; }
    background([read = clipboard_, c = clip_] {
        std::string t;
        try { t = read(); } catch (...) {}
        std::lock_guard l(c->mu);
        c->text = std::move(t);
    });
}

void App::update_links() { // lo leído del portapapeles; solo se conserva si es un enlace de Spotify
    std::optional<std::string> t;
    bool failed;
    { std::lock_guard l(clip_->mu); t.swap(clip_->text); failed = std::exchange(clip_->failed, false); }
    if (failed) say("Windows no encuentra la aplicación de Spotify");
    if (!t) return;
    auto l = parse_link(*t);
    if (!l) { say("Copia antes un enlace: Compartir, Copiar enlace"); return; }
    for (auto& o : links_) if (o.uri() == l->uri()) { say("Ya está guardado como " + o.name); return; }
    if (links_.size() >= kMaxLinks) { say("Quita antes alguno: caben " + std::to_string(kMaxLinks)); return; }
    int n = 1;
    for (auto& o : links_) n += o.kind == l->kind;
    l->name = std::string(l->what()) + " " + std::to_string(n);
    say("Guardada. X: ponerle nombre");
    links_.push_back(std::move(*l));
    store_links();
}

void App::name_link(const std::string& uri, const std::string& name) {
    for (size_t i = 0; i < links_.size(); ++i) if (links_[i].uri() == uri) {
        if (name.empty()) links_.erase(links_.begin() + std::ptrdiff_t(i));
        else links_[i].name = sanitize_utf8(name, 60);
        store_links();
        return;
    }
}

void App::open_outside(const std::string& uri) {
    if (!open_uri_) { say("No se puede abrir Spotify desde aquí"); return; }
    say("Se abre Spotify: elige allí y vuelve al juego");
    background([open = open_uri_, uri, c = clip_] {
        bool ok = false;
        try { ok = open(uri); } catch (...) {}
        if (!ok) { std::lock_guard l(c->mu); c->failed = true; }
    });
}

void App::update_notice(const GameState& s, double now) {
    if (hosted_) return; // lo enseña quien muestra la interfaz
    const bool seen = panel_; // ya la está viendo en el panel
    if (!cfg_.active || user_paused_ || (!seen && notices_.recent(6)) || s.blocked || !(mix_.route == Route::Cabin || mix_.route == Route::Ears || mix_.route == Route::Phone)) return;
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
    notices_.clear();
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
    const bool local = cfg_.source == Source::Local || (mixer_on() && level_->ready());
    need.source = cfg_.active && !was_in_vehicle_ && local && car_.valid()
        && car_ours_ && (mix_.route == Route::World || (mix_.route == Route::Silent && cfg_.exit_mode == ExitMode::World && cfg_.output != Output::Phone && !ears_.on()));
    need.foot = cfg_.active || cfg_.wheel_carrier || cfg_.own_station != Config::OwnStation::Off || cfg_.phones_radio || panel_ || foot_radio_.returning();
    need.stations = panel_ || (now < 120 && (cfg_.wheel_carrier || cfg_.own_station != Config::OwnStation::Off)); // al empezar, para el registro
    need.car = cfg_.per_car;
    need.score = cfg_.active && cfg_.missions != MissionMode::Never;
    need.ears = cfg_.output == Output::Auto && need.foot;
    need.cabin = cfg_.active && local && cfg_.spatial && cfg_.cabin_sound;
    need.talk = matters(Moment::Talk);
    need.call = matters(Moment::Call);
    need.combat = matters(Moment::Combat);
    need.engine = matters(Moment::Engine) || (cfg_.active && was_in_vehicle_);
    GameState s = game_.poll(now, car_, need);
    update_away(s);
    if (s.ready && !s.blocked) {
        ears_.step(s, ears_mode(cfg_.output), ctx_.activity(), now);
        here_car_ = s.in_vehicle;
        if (s.character && s.character != who_) { if (who_) rearm(); who_ = s.character; }
    }
    if (s.ready && s.in_vehicle) s.cabin = cabin_.step(s.cabin, s.vehicle, now);
    else if (s.ready && s.source_ok) s.cabin = cabin_.step(s.cabin, car_, now);
    if (s.wheel != Wheel::Unavailable) own_here_ = true;
    if (!cfg_.active || (s.ready && s.in_vehicle)) foot_pick_ = false;
    s.ears = ears_.on() || foot_pick_;
    const auto place = [&] {
        const Context c = ctx_.step(s, s.ears, away_, yielding_, now);
        moments_.step(s, ctx_.swimming(), now);
        score_.step(s.score && cfg_.missions != MissionMode::Never, now, 0.3, 2);
        shown_ctx_ = c;
        const float before = mix_.level;
        mix_ = mix_of(c, cfg_, s.ears, moments_, steady_);
        if (car_yield_ || score_.on || (mix_.route == Route::World && !car_ours_)) mix_.route = Route::Silent;
        if (const float q = interop_ ? interop_->quiet_level() : 1; q <= 0) mix_.route = Route::Silent; // lo ha pedido otro mod
        else mix_.level *= q;
        if (mix_.level != before) level_at_ = now;
        if (c != Context::Loading && c != Context::Switching && c != Context::Cutscene) {
            steady_ = mix_of(c, cfg_, s.ears, {}, steady_).route;
            if (car_yield_ || (steady_ == Route::World && !car_ours_)) steady_ = Route::Silent;
        }
    };
    if (!s.ready || s.blocked) foot_ = {false, -1, -1, foot_.station};
    if (!s.ready) { // carga o cambio de personaje: panel cerrado; la música, según los ajustes
        open_panel(false);
        place();
        update_local(s, now);
        update_spotify(s, false);
        if (dirty_ && now - dirty_at_ > 1.5) queue_save();
        tell_others(s);
        publish(now);
        return;
    }
    choose_car(s, now);
    if (update_yield(s, now)) { // las variables de "antes" siguen al día; las decisiones esperan
        dial_.reset();
        foot_ = {false, -1, -1, foot_.station};
        remember(s);
    } else { watch_headphones(s, now); arbitrate_radio(s, now); }
    place();
    phone_ui_ = s.phone_ui;
    tile_ = s.tile;
    if (const bool h = interop_ && interop_->hosted(); h != hosted_) { // una sola interfaz y un solo icono a la vez
        hosted_ = h;
        if (h) { open_panel(false); toast_until_ = -1; }
        if (cfg_.phone_app) game_.phone_icon(!h);
    }

    std::copy(std::begin(s.phone_rect), std::end(s.phone_rect), phone_rect_);
    step_phone_player(s, now);
    if (panel_ && (s.blocked || !window() || (docked_ && !s.phone_open))) open_panel(false); // cinemática, o guardó el móvil
    if (s.app_launch) {
        if (window() && !hosted_ && s.phone_open && !s.blocked) { open_panel(false); open_panel(true, true); }
        else game_.phone_claim(false); // se le dice a VISE que ya ha terminado
    }
    if (in.menu && window() && !hosted_ && !s.blocked) open_panel(!panel_, s.phone_open);
    else if ((in.search || in.library) && window() && !hosted_ && !s.blocked) {
        open_panel(true, s.phone_open);
        music_.show(in.search ? MusicApp::Search : MusicApp::Library);
        if (in.search) music_.start_typing(now); // se ha pedido con una tecla
        last_input_ = now;
    }
    if (in.ears) {
        cfg_.output = ears_.on() ? Output::Car : Output::Ears;
        changed();
        notices_.push(cfg_.output == Output::Ears ? "Salida: auriculares\nLa música te acompaña" : "Salida: vehículo\nPara detectar los auriculares, ponla en Automática");
    }
    if (in.toggle) {
        const bool before = on_here();
        set_active(!before);
        if (before != on_here()) announce_active();
    }
    if (in.quick) {
        const bool paused = cfg_.source == Source::Spotify ? ms_.user_paused : user_paused_;
        if (on_here() && paused) toggle_play(); // en pausa, lo que se espera es que siga
        else {
            const bool before = on_here();
            set_active(!before);
            if (before != on_here()) announce_active();
        }
        if (cfg_.active && !s.in_vehicle && !s.ears && !car_.valid() && cfg_.output != Output::Phone && !(cfg_.output == Output::Auto && cfg_.exit_mode == ExitMode::Follow))
            notices_.push("Vice Music está encendida\nSonará en el coche o con los auriculares puestos");
    }
    if (in.gesture && !panel_) game_.hold_gesture_controls();
    if (on_here() && in.next) skip(true);
    if (on_here() && in.prev) skip(false);
    if (cfg_.active && in.play) toggle_play();
    if (cfg_.active && in.volume) {
        change(Setting::Volume, in.volume);
        if (!panel_ && !hosted_ && volume() >= 0) { notices_.clear(); say("Volumen " + std::to_string(int(std::lround(volume() * 100))) + " %"); toast_until_ = now + 2; }
    }
    for (int i = 0; interop_ && i < 4; ++i) {
        const auto o = interop_->take();
        if (!o) break;
        obey(*o, s);
    }
    if (panel_ && !in.menu && (in.nav != Nav::None || in.typed)) {
        last_input_ = now;
        next_view_ = 0;
        if (!music_.input(in, now)) open_panel(false);
    }
    if (panel_ && !docked_ && cfg_.ui_auto_hide > 0 && now - last_input_ > cfg_.ui_auto_hide) open_panel(false);
    if (panel_ || in.releasing) game_.hold_menu_controls(!in.keyboard, panel_ && music_.typing(now));

    flush_announce(s);
    if (cfg_.active && !yielding_) { if (!car_yield_) radio_.take_back(); foot_radio_.take_back(); }
    step_radio(s);

    // Recién bajado del coche: poll aún no traía la posición. Se conserva el objetivo un tick.
    const bool just_left = mix_.route == Route::World && !need.source && cfg_.active && car_.valid() && local;
    if (!just_left) update_local(s, now);
    update_spotify(s, just_left);
    update_links();
    update_notice(s, now);

    if (now >= next_trace_) { next_trace_ = now + 0.1; trace(s); }
    if (dirty_ && now - dirty_at_ > 1.5) queue_save();
    tell_others(s);
    publish(now);
}

// ---- Otros mods -------------------------------------------------------------------------------

void App::obey(const Interop::Order& o, const GameState& s) { // lo mismo que harían las teclas
    const bool sp = cfg_.source == Source::Spotify, on = o.command == VICE_MUSIC_PLAY;
    switch (o.command) {
    case VICE_MUSIC_PLAY: case VICE_MUSIC_PAUSE:
        if (!cfg_.active) break;
        if (!sp) {
            if (!on) user_paused_ = true;
            else if (user_paused_ || es_.ended) toggle_play();
        } else if (media_ && !(now_ - asked_at_ < 1 ? asked_on_ == on : on ? ms_.playing && !ms_.user_paused : ms_.user_paused)) play_spotify(on);
        break;
    case VICE_MUSIC_NEXT: case VICE_MUSIC_PREVIOUS: if (cfg_.active) skip(o.command == VICE_MUSIC_NEXT); break;
    case VICE_MUSIC_SET_STATION: set_active(o.value != 0); break;
    case VICE_MUSIC_SET_VOLUME:
        if (volume() < 0) break;
        if (sp) cfg_.spotify_volume = std::max(0.05f, float(o.value));
        else engine_.set_volume(cfg_.volume = float(o.value));
        changed();
        break;
    case VICE_MUSIC_SET_SOURCE: if (sp != (o.value != 0)) change(Setting::SourceRow, 1); break;
    case VICE_MUSIC_SEEK: seek(o.value); break;
    case VICE_MUSIC_OPEN_UI: if (window() && !hosted_ && !s.blocked) open_panel(true, s.phone_open); break;
    case VICE_MUSIC_CLOSE_UI: open_panel(false); break;
    default: break;
    }
}

void App::tell_others(const GameState& s) { // diez veces por segundo
    if (!interop_ || now_ < next_tell_) return;
    next_tell_ = now_ + 0.1;
    const bool sp = cfg_.source == Source::Spotify, have = sp ? ms_.available : es_.has_track;
    const TrackInfo& t = sp ? ms_.track : es_.track;
    if (std::string id = have ? t.title + '\n' + t.artist + '\n' + (sp ? t.album : std::to_string(es_.serial)) : std::string(); id != told_track_) { told_track_ = std::move(id); ++track_serial_; }
    vice_music_state_v1 o{};
    const auto flag = [](bool on, uint32_t f) { return on ? f : 0u; };
    o.flags = flag(cfg_.active, VICE_MUSIC_STATION_ON) | flag(cfg_.active && sounding(), VICE_MUSIC_PLAYING) | flag(sp ? ms_.user_paused : user_paused_, VICE_MUSIC_PAUSED_BY_USER)
        | flag(s.ready && s.in_vehicle, VICE_MUSIC_IN_VEHICLE) | flag(s.ears, VICE_MUSIC_HEADPHONES) | flag(panel_, VICE_MUSIC_UI_OPEN) | flag(hosted_, VICE_MUSIC_UI_HOSTED)
        | flag(yielding_ || car_yield_ || score_.on, VICE_MUSIC_YIELDING) | flag(!conflict_.empty(), VICE_MUSIC_BLOCKED) | flag(interop_->quiet_level() < 1, VICE_MUSIC_QUIETED);
    const auto can = [&](bool ok, uint32_t c) { o.can |= ok ? 1u << c : 0u; };
    const bool on = cfg_.active && have;
    can(on, VICE_MUSIC_PLAY);
    can(on, VICE_MUSIC_PAUSE);
    can(on && (!sp || ms_.can_next), VICE_MUSIC_NEXT);
    can(on && (!sp || ms_.can_prev), VICE_MUSIC_PREVIOUS);
    can(on && (!sp || ms_.can_seek), VICE_MUSIC_SEEK);
    can(conflict_.empty(), VICE_MUSIC_SET_STATION);
    can(volume() >= 0, VICE_MUSIC_SET_VOLUME);
    can(media_ && cfg_.spotify_enabled, VICE_MUSIC_SET_SOURCE);
    can(window() && !hosted_ && s.ready && !s.blocked, VICE_MUSIC_OPEN_UI);
    can(panel_, VICE_MUSIC_CLOSE_UI);
    o.source = sp ? VICE_MUSIC_SPOTIFY : VICE_MUSIC_LOCAL;
    o.route = !cfg_.active ? VICE_MUSIC_SILENT : uint32_t(mix_.route);
    o.track_serial = track_serial_;
    o.volume = volume();
    if (have) {
        o.position = sp ? ms_.position : es_.position;
        o.duration = sp ? ms_.duration : es_.duration;
        copy_text(o.title, sizeof o.title, t.title);
        copy_text(o.artist, sizeof o.artist, t.artist);
        copy_text(o.album, sizeof o.album, t.album);
    }
    copy_text(o.station, sizeof o.station, cfg_.station_name);
    interop_->publish(o);
}

std::pair<std::string, std::string> App::song() const {
    if (cfg_.source == Source::Local) return {es_.has_track ? es_.track.title : es_.scanning ? "Buscando música..." : es_.error, es_.track.artist};
    return {ms_.available ? ms_.track.title : ms_.fault ? "Windows no responde; reintentando" : ms_.running ? "Pulsa reproducir una vez en Spotify" : "Abre Spotify para controlarlo", ms_.track.artist};
}

bool App::phone_option_ok(PhoneOption o) const {
    const bool sp = cfg_.source == Source::Spotify;
    switch (o) {
    case PhoneOption::Previous: return sp ? ms_.available && ms_.can_prev : es_.has_track;
    case PhoneOption::Louder: case PhoneOption::Quieter: return volume() >= 0;
    case PhoneOption::Source: return media_ && cfg_.spotify_enabled;
    case PhoneOption::Full: return window();
    default: return true;
    }
}

std::string App::phone_line(PhoneOption o) const {
    const auto level = [&] { return " (" + std::to_string(int(std::lround(volume() * 100))) + " %)"; };
    std::string t;
    switch (o) {
    case PhoneOption::Now: {
        const auto [title, artist] = song();
        const bool have = cfg_.source == Source::Local ? es_.has_track : ms_.available;
        t = !on_here() ? "Encender Vice Music" : !have ? title : (sounding() ? "Suena: " : "Pausa: ") + title + (artist.empty() ? "" : " · " + artist);
        break;
    }
    case PhoneOption::Previous: t = "Canción anterior"; break;
    case PhoneOption::Louder: t = "Subir volumen" + level(); break;
    case PhoneOption::Quieter: t = "Bajar volumen" + level(); break;
    case PhoneOption::Source: t = std::string("Fuente: ") + (cfg_.source == Source::Spotify ? "Spotify" : "tu música"); break;
    case PhoneOption::Output: t = "Salida: " + row(Setting::OutputRow).value; break;
    default: t = "Abrir el menú completo";
    }
    std::replace(t.begin(), t.end(), '~', '-'); // el juego usa esos signos para colores y botones
    std::replace(t.begin(), t.end(), '<', '(');
    std::replace(t.begin(), t.end(), '>', ')');
    return sanitize_utf8(t, 60);
}

// Reproductor de texto en la pantalla del propio móvil. Las dos primeras filas se leen al abrirse y no cambian: solo
// pueden decir lo que hacen siempre. La tercera, si el juego la admite, enseña la canción y las demás opciones.
void App::step_phone_player(const GameState& s, double now) {
    const PhoneScreen was = native_;
    native_ = s.native;
    game_.phone_native(cfg_.phone_native && cfg_.phone_app && !hosted_);
    if (!cfg_.phone_native || !native_.rows || !s.phone_open) { option_ = PhoneOption::Now; next_words_ = 0; return; }
    if (native_.up != was.up) option_ = PhoneOption::Now;
    if (native_.rows != was.rows) next_words_ = 0;
    const bool three = native_.rows == 3;
    if (native_.up && !panel_ && !s.blocked) {
        const auto full = [&] { if (window()) open_panel(true, true); };
        for (int i = 0; i < native_.pressed[0]; ++i) three ? skip(true) : toggle_play();
        for (int i = 0; i < native_.pressed[1]; ++i) {
            if (!three) skip(true);
            else if (!native_.live) { full(); break; } // sin la tercera fila no se vería qué se elige
            else do option_ = PhoneOption((int(option_) + 1) % int(PhoneOption::Count)); while (!phone_option_ok(option_));
        }
        if (native_.pressed[0] && three) option_ = PhoneOption::Now; // que se vea la canción nueva
        for (int i = 0; three && native_.live && i < native_.pressed[2] && !panel_; ++i) switch (option_) {
            case PhoneOption::Now: toggle_play(); break;
            case PhoneOption::Previous: skip(false); break;
            case PhoneOption::Louder: change(Setting::Volume, 1); break;
            case PhoneOption::Quieter: change(Setting::Volume, -1); break;
            case PhoneOption::Source: change(Setting::SourceRow, 1); break;
            case PhoneOption::Output: change(Setting::OutputRow, 1); break;
            default: full();
        }
        for (int n : native_.pressed) if (n) next_words_ = 0;
    }
    if (now < next_words_) return;
    next_words_ = now + 0.25;
    if (!phone_option_ok(option_)) option_ = PhoneOption::Now;
    PhoneWords w;
    w.row = {three ? "Siguiente canción" : "Reproducir o pausar", three ? "Cambiar opción" : "Siguiente canción", three ? phone_line(option_) : ""};
    game_.phone_words(w);
}

void App::publish(double now) {
    const bool panel = panel_ && window(), toast = !panel_ && cfg_.ui_popups && window() && now < toast_until_;
    if (!panel && !toast) { // reposo: sin copias de texto en cada fotograma
        std::lock_guard l(view_mu_);
        view_.open = view_.toast = false;
        view_.cover = view_.head = nullptr;
        next_view_ = 0;
        return;
    }
    if (now < next_view_) return; // diez veces por segundo, y enseguida al pulsar algo
    next_view_ = now + 0.1;
    View v;
    v.open = panel;
    v.toast = toast;
    v.docked = panel && docked_;
    std::copy(std::begin(phone_rect_), std::end(phone_rect_), v.rect);
    v.active = cfg_.active;
    v.source = cfg_.source;
    v.station = cfg_.station_name;
    v.scale = cfg_.ui_scale;
    v.opacity = cfg_.ui_opacity;
    v.animations = cfg_.ui_animations;
    std::tie(v.title, v.artist) = song();
    if (cfg_.source == Source::Local) {
        v.playing = sounding();
        v.album = es_.track.album;
        v.cover = es_.cover;
        v.position = es_.position;
        v.duration = es_.duration;
    } else {
        v.playing = ms_.playing;
        v.album = ms_.track.album;
        v.cover = ms_.cover;
        v.position = ms_.position;
        v.duration = ms_.duration;
    }
    if (toast && !notices_.text().empty()) {
        const std::string& t = notices_.text();
        const auto nl = t.find('\n');
        v.title = t.substr(0, nl);
        v.artist = nl == std::string::npos ? "" : t.substr(nl + 1);
    }
    else if (toast && now < hint_until_) { v.title = hint_; v.artist.clear(); } // volumen con una tecla
    if (panel) music_.render(v, now);
    if (now < hint_until_) v.hint = hint_;
    std::lock_guard l(view_mu_);
    view_ = std::move(v);
}

Context App::context() const { return real_ms() - beat_ > 1500 ? Context::Paused : shown_ctx_.load(); }

View App::view() const {
    const bool paused = context() == Context::Paused; // que no quede un panel encima del menú de pausa del juego
    std::lock_guard l(view_mu_);
    View v = view_;
    if (paused) v.open = v.toast = false;
    return v;
}

} // namespace va
