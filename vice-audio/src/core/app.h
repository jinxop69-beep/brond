#pragma once
#include "audio/engine.h"
#include "core/view.h"
#include "game/adapter.h"
#include "media/media_control.h"

namespace va {

// Lógica completa del mod, sin dependencias de Windows ni de ningún SDK.
class App {
public:
    App(std::filesystem::path data_dir, GameAdapter& game, std::unique_ptr<MediaControl> media, bool open_device = true);
    ~App();

    void tick(double now, const Input& in); // hilo de script
    void shutdown();                        // idempotente: guarda y para los hilos

    View view() const;                      // cualquier hilo
    const Config& config() const { return cfg_; }
    Config& config_for_tests() { return cfg_; }
    bool menu_open() const { return menu_; }
    bool wants_overlay() const { return cfg_.ui_window && (menu_ || now_ < toast_until_); } // hilo de script
    Engine& engine() { return engine_; }

private:
    void set_active(bool on, bool restore_game_radio = true);
    void toggle_play();
    void skip(bool forward);
    void activate(int row, int dir); // dir 0 = aceptar
    void arbitrate_radio(const GameState& s, double now);
    void update_local(const GameState& s, double now);
    void update_spotify(const GameState& s);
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
    bool was_in_vehicle_ = false, was_radio_on_ = false, silenced_radio_ = false;
    Wheel last_wheel_ = Wheel::Unavailable;
    double entered_at_ = -100, last_off_ = -100, silent_since_ = -1;
    bool spotify_want_ = false;
    uint32_t noticed_serial_ = 0;
    std::string noticed_title_;
    double toast_until_ = -1, hint_until_ = -1;
    std::string hint_;
    bool menu_ = false;
    int selected_ = 0;

    bool dirty_ = false;
    double dirty_at_ = 0;
    mutable std::mutex view_mu_;
    View view_;

    std::mutex save_mu_;
    std::condition_variable save_cv_;
    std::unique_ptr<Config> to_save_;
    bool save_quit_ = false, down_ = false;
    std::thread saver_;
};

} // namespace va
