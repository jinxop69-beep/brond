#pragma once
#include "audio/engine.h"
#include "core/context.h"
#include "core/radio_guard.h"
#include "core/view.h"
#include "game/adapter.h"
#include "media/media_control.h"

namespace va {

// Lógica completa del mod, sin dependencias de Windows ni de ningún SDK.
class App {
public:
    struct Options {
        bool open_device = true;
        bool safe = false;       // modo seguro: arranca apagada sin olvidar que estaba encendida
        int radio_owed = 0;      // radios originales que dejó apagadas una instancia anterior: 1 coche, 2 auriculares
        std::function<void(int)> on_radio_owed; // cambia radio_owed; hilo de script, debe ser inmediata
    };
    App(std::filesystem::path data_dir, GameAdapter& game, std::unique_ptr<MediaControl> media, Options o);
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
    // Trabajo de disco en el hilo de guardado.
    void background(std::function<void()> f);
    ~App();

    void tick(double now, const Input& in); // hilo de script
    void shutdown();                        // idempotente: guarda y para los hilos

    View view() const;                      // cualquier hilo
    const Config& config() const { return cfg_; }
    Config& config_for_tests() { return cfg_; }
    bool menu_open() const { return menu_ || music_; } // la interfaz retiene los controles
    Context context() const; // cualquier hilo
    bool wants_overlay() const { return window() && (menu_ || music_ || now_ < toast_until_); } // hilo de script
    Engine& engine() { return engine_; }

private:
    void set_active(bool on, bool restore_game_radio = true);
    void rearm() { entered_at_ = now_; last_off_ = -100; } // ventana en la que se silencia la radio original
    void announce(std::string text);
    void flush_announce(const GameState& s);
    void step_radio(const GameState& s);
    void remember(const GameState& s);
    void publish_owed();
    void toggle_play();
    void skip(bool forward);
    enum class Id { Station, Track, Volume, SourceRow, Shuffle, Close, Ears, Swim, PhoneIcon, NewList, List, Exit, Spatial, Missions, Wheel, AutoHide, Rescan };
    struct Item { Id id; std::string arg; };
    void activate(const Item& it, int dir); // dir 0 = aceptar
    void navigate(Nav n);
    void navigate_music(Nav n);
    void open_music(bool on);
    std::string source_state() const;
    void build_items();
    MenuRow row(const Item& it) const;
    std::string help(const Item& it) const;
    void say(std::string text) { hint_ = std::move(text); hint_until_ = now_ + 4; }
    bool update_yield(const GameState& s, double now);
    void arbitrate_radio(const GameState& s, double now);
    void update_local(const GameState& s, double now);
    void update_away(const GameState& s);
    void update_spotify();
    void update_notice(const GameState& s, double now);
    void publish(double now);
    void changed() { dirty_ = true; dirty_at_ = now_; }
    std::filesystem::path music_dir() const;
    void saver();

    std::filesystem::path dir_;
    GameAdapter& game_;
    std::unique_ptr<MediaControl> media_;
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
    Route route_ = Route::Silent;
    std::atomic<Context> shown_ctx_{Context::Loading};
    std::atomic<int64_t> beat_{0};
    bool here_car_ = false, was_ears_ = false;
    uint32_t who_ = 0;
    int owed_told_ = 0;
    std::function<void(int)> on_radio_owed_;
    Wheel last_wheel_ = Wheel::Unavailable;
    double entered_at_ = -100, last_off_ = -100, silent_since_ = -1;
    // Emisora de la rueda
    uint32_t station_ = 0, last_station_ = 0;
    double station_since_ = 0, restored_at_ = -100;
    bool carrier_armed_ = false;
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
    std::string announce_;
    double announced_at_ = -100;
    std::string toast_text_;
    uint32_t noted_ = 0, refused_ = 0;
    MediaGoal goal_ = MediaGoal::Off;
    uint32_t noticed_serial_ = 0;
    std::string noticed_title_;
    double toast_until_ = -1, hint_until_ = -1;
    std::string hint_;
    bool menu_ = false;
    int tab_ = 0, selected_ = 0;
    bool music_ = false; // Vice Music sobre el móvil
    int music_row_ = 0;
    float phone_rect_[4] = {};
    double last_input_ = 0;
    std::vector<Item> items_;
    ListInfos lists_;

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
