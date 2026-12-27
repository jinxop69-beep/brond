#pragma once
#include "audio/engine.h"
#include "core/car_memory.h"
#include "core/context.h"
#include "core/interop.h"
#include "core/radio_dial.h"
#include "core/radio_guard.h"
#include "core/links.h"
#include "core/music_app.h"
#include "game/adapter.h"
#include "media/level.h"
#include "media/media_control.h"

namespace va {

// Lógica completa del mod, sin dependencias de Windows ni de ningún SDK.
class App final : public MusicHost {
public:
    struct Options {
        bool open_device = true;
        bool safe = false;       // modo seguro: arranca apagada sin olvidar que estaba encendida
        int radio_owed = 0;      // radios originales que dejó apagadas una instancia anterior: 1 coche, 2 auriculares
        std::function<void(int)> on_radio_owed; // cambia radio_owed; hilo de script, debe ser inmediata
        std::function<std::string()> clipboard{};          // texto del portapapeles; hilo de guardado
        std::function<bool(const std::string&)> open_uri{}; // abrir en Spotify; hilo de guardado
        Interop* interop = nullptr; // otros mods; debe durar más que App
        std::function<void(const std::string&)> log{}; // registro de VISE; hilo de script
    };
    App(std::filesystem::path data_dir, GameAdapter& game, std::unique_ptr<MediaControl> media, Options o, std::unique_ptr<LevelControl> level = nullptr);
    // Conflicto confirmado con otro mod de radio; vacío cuando desaparece. Mientras dure no se puede encender.
    void set_conflict(std::string name);
    // Posible conflicto sin confirmar: no se toca la radio hasta saberlo.
    void set_suspect(bool on) { suspect_ = on; }
    // Sin ventana no se abre un menú que retendría los controles sin verse.
    void set_window(bool ok) { window_ok_ = ok; }
    // Ante un fallo repetido: silencio y radio original de vuelta. Hilo de script.
    void stand_down(bool for_good = false) noexcept;
    // Mientras el mod está apartado: solo termina de devolver la radio original.
    void idle_tick(double now) noexcept;
    // Diagnóstico de la rueda: al registro de VISE y a rueda.txt. Hilo de script.
    void wheel_note(const std::string& line);
    // Trabajo de disco en el hilo de guardado.
    void background(std::function<void()> f);
    ~App() override;

    void tick(double now, const Input& in); // hilo de script
    void shutdown();                        // idempotente: guarda y para los hilos

    View view() const;                      // cualquier hilo
    const Config& config() const override { return cfg_; }
    Config& config_for_tests() { return cfg_; }
    std::string pause_reason() const; // vacío si nada la calla
    bool sounding_for_tests() const { return sounding(); }
    bool menu_open() const { return panel_; } // la interfaz retiene los controles
    bool typing() const { return panel_ && music_.typing(now_); } // las letras del teclado son texto
    MusicApp& music_for_tests() { return music_; }
    Context context() const; // cualquier hilo
    bool wants_overlay() const { return window() && (panel_ || (cfg_.ui_popups && now_ < toast_until_)); } // hilo de script
    Engine& engine() override { return engine_; }

private:
    void set_active(bool on, bool restore_game_radio = true);
    void rearm() { entered_at_ = now_; last_off_ = -100; } // ventana en la que se silencia la radio original
    void flush_announce(const GameState& s);
    void step_radio(const GameState& s);
    bool mixer_on() const { return level_ && cfg_.spotify_world && cfg_.source == Source::Spotify; } // Windows deja cambiar su volumen
    void update_links();
    void play_spotify(bool on);
    void obey(const Interop::Order& o, const GameState& s);
    void tell_others(const GameState& s);
    void store_links();
    void remember(const GameState& s);
    void publish_owed();
    // MusicHost
    const EngineStatus& local() const override { return es_; }
    const MediaStatus& remote() const override { return ms_; }
    bool sounding() const override;
    void toggle_play() override;
    void skip(bool forward) override;
    void seek(double seconds) override;
    void play(std::string key, std::filesystem::path song, bool shuffle) override;
    void list_renamed(const std::string& from, const std::string& to) override;
    void change(Setting s, int dir) override;
    Row row(Setting s) const override;
    std::string help(Setting s) const override;
    std::string status_line() const override;
    float volume() const override;
    const std::vector<Link>& links() const override { return links_; }
    void add_link() override;
    void name_link(const std::string& uri, const std::string& name) override;
    void open_outside(const std::string& uri) override;

    void open_panel(bool on, bool docked = false);
    bool matters(Moment m) const; // con los ajustes y la fuente actuales
    void apply_idle_rule();
    void say(std::string text) { hint_ = std::move(text); hint_until_ = now_ + 4; }
    bool update_yield(const GameState& s, double now);
    void arbitrate_radio(const GameState& s, double now);
    void update_local(const GameState& s, double now);
    void update_away(const GameState& s);
    AcousticTarget heard(const GameState& s, bool world) const; // cómo llega la música al personaje
    void update_spotify(const GameState& s, bool just_left);
    void update_notice(const GameState& s, double now);
    void publish(double now);
    void changed() { dirty_ = true; dirty_at_ = now_; }
    std::filesystem::path music_dir() const;
    void saver();

    std::filesystem::path dir_;
    GameAdapter& game_;
    std::unique_ptr<MediaControl> media_;
    std::unique_ptr<LevelControl> level_; // volumen de Spotify en Windows
    Config cfg_;
    Engine engine_;
    MediaStatus ms_;
    EngineStatus es_;

    double now_ = 0;
    bool user_paused_ = false;
    Handle car_;
    bool was_in_vehicle_ = false, was_radio_on_ = false;
    RadioGuard radio_, foot_radio_; // la del coche y la de los auriculares
    EarsTracker ears_;
    ContextMachine ctx_;
    MomentTracker moments_;
    Mix mix_;
    Route steady_ = Route::Silent; // antes de la carga o la cinemática en curso
    CabinSmoother cabin_;
    Cabin ride_;                   // carrocería del coche en el que va
    double level_at_ = -100;
    std::atomic<Context> shown_ctx_{Context::Loading};
    std::atomic<int64_t> beat_{0};
    bool here_car_ = false, was_ears_ = false;
    uint32_t who_ = 0;
    int owed_told_ = 0;
    std::function<void(int)> on_radio_owed_;
    // Rueda de emisoras
    RadioDial dial_;
    bool own_here_ = false;   // la emisora propia está en la rueda
    bool foot_pick_ = false;  // la eligió a pie: si la oye, es que lleva auriculares
    int notes_ = 0;
    double next_trace_ = 0;
    std::string traced_, note_why_;
    void pick_station(const GameState& s, bool own, bool found);
    void trace(const GameState& s);
    double entered_at_ = -100, last_off_ = -100, silent_since_ = -1;
    // Emisora de la rueda
    uint32_t last_station_ = 0;
    double restored_at_ = -100;
    // Misiones
    double yield_until_ = -1, moved_at_ = -100;
    // Carga, cinemática o juego sin responder
    double gone_since_ = -1, back_since_ = 0;
    bool away_ = false;
    bool yielding_ = false;
    int mission_ = -1;
    std::string conflict_;
    bool suspect_ = false;
    bool parked_ = false;        // encendida en los ajustes, pero apagada por conflicto o modo seguro
    bool source_parked_ = false; // Spotify elegido en los ajustes, pero no disponible en esta sesión
    Notices notices_;
    uint32_t noted_ = 0, refused_ = 0;
    MediaGoal goal_ = MediaGoal::Off;
    AcousticTarget remote_;      // Spotify: cómo debería oírse
    double heard_at_ = -100;     // última vez que se la oía desde fuera del coche
    double fade_at_ = -1, held_at_ = -100, off_at_ = -100;
    bool resumed_ = false;       // el jugador acaba de quitar la pausa: empieza en silencio y sube
    bool hosted_ = false;        // otro mod muestra la interfaz
    double next_tell_ = 0;
    double asked_at_ = -100;     // última pausa o reanudación pedida a Spotify; su estado llega con retraso
    bool asked_on_ = false;
    uint32_t track_serial_ = 0;
    std::string told_track_;
    bool phone_ui_ = true;
    Tile tile_ = Tile::None;
    // Reproductor en la pantalla del propio móvil
    enum class PhoneOption { Now, Previous, Louder, Quieter, Source, Output, Full, Count };
    PhoneScreen native_;
    PhoneOption option_ = PhoneOption::Now;
    double next_words_ = 0;
    void step_phone_player(const GameState& s, double now);
    bool phone_option_ok(PhoneOption o) const;
    std::string phone_line(PhoneOption o) const;
    std::pair<std::string, std::string> song() const; // título, o qué pasa si no hay, y artista
    // Radio del juego a pie: se busca que el jugador la encienda, no que ya estuviera encendida.
    struct { bool off = false; double off_since = -1, on_at = -1; uint32_t station = 0; } foot_;
    void watch_headphones(const GameState& s, double now);
    // Lo oye el personaje a pie, no el coche: la radio original de sus auriculares no puede sonar a la vez.
    bool by_ear(const GameState& s) const { return s.ears || cfg_.output == Output::Phone; }
    void announce_active();
    // Memoria por vehículo. car_yield_: encendida, pero en este vehículo suena su radio original.
    CarMemory cars_;
    Handle seat_;
    uint32_t seat_who_ = 0;
    uint64_t seat_model_ = 0;
    double seated_at_ = 0;
    bool car_yield_ = false, car_ours_ = true, car_guess_ = false, car_told_ = false, seat_own_ = false;
    Latch score_;
    void choose_car(const GameState& s, double now);
    void yield_car(bool y);
    void note_car(CarChoice c);
    bool on_here() const { return cfg_.active && !car_yield_; }
    bool greeted_ = true; double greet_at_ = -100; bool engine_was_off_ = false;
    std::vector<uint32_t> carriers() const;
    std::string carrier_name() const;
    std::vector<Link> links_;
    struct Clip { std::mutex mu; std::optional<std::string> text; bool failed = false; };
    std::shared_ptr<Clip> clip_ = std::make_shared<Clip>();
    std::function<std::string()> clipboard_;
    std::function<bool(const std::string&)> open_uri_;
    Interop* interop_ = nullptr;
    std::function<void(const std::string&)> log_;
    uint32_t noticed_serial_ = 0;
    std::string noticed_title_;
    double toast_until_ = -1, hint_until_ = -1;
    std::string hint_;
    MusicApp music_{*this};
    bool panel_ = false, docked_ = false; // docked_: sobre el móvil del personaje
    float phone_rect_[4] = {};
    double last_input_ = 0, next_view_ = 0;

    bool dirty_ = false;
    double dirty_at_ = 0;
    mutable std::mutex view_mu_;
    View view_;

    std::mutex save_mu_;
    std::condition_variable save_cv_;
    std::deque<std::function<void()>> jobs_;
    void queue_save();
    bool window() const { return cfg_.ui_window && window_ok_; }
    bool window_ok_ = true;
    bool save_quit_ = false, down_ = false;
    std::thread saver_;
};

} // namespace va
