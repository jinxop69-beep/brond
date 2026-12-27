#pragma once
#include "core/types.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string_view>
#include <thread>

namespace va {

enum class MediaCommand { Play, Pause, Next, Prev, Shuffle, Repeat, Seek };

// Lo que el juego quiere ahora mismo. Se publica en cada fotograma y sustituye a lo anterior:
// no hay una cola de órdenes que pueda ejecutarse tarde.
enum class MediaGoal {
    Off,  // la emisora no usa Spotify
    Hold, // la emisora está encendida pero debe callar: a pie, carga, cinemática, misión
    Play, // debe sonar, salvo que el usuario la haya pausado
};

struct MediaStatus {
    bool available = false; // hay una sesión de Spotify
    bool running = false;   // la aplicación está abierta, aunque aún no tenga sesión
    bool can_next = true, can_prev = true; // Spotify lo permite ahora (anuncios, cuenta gratuita...)
    // Lo que la aplicación deja cambiar desde Windows; si no lo anuncia, no se ofrece.
    bool can_shuffle = false, can_repeat = false, can_seek = false;
    bool shuffle = false;
    Repeat repeat = Repeat::Off;
    bool settled = true;    // false: cambiando de canción; playing aún no es de fiar
    bool playing = false;
    bool user_paused = false; // la pausó el usuario, desde el menú o desde Spotify
    bool fault = false;     // Windows no responde; se reintenta cada vez más despacio
    uint32_t refused = 0;   // aumenta cuando Spotify rechaza una orden
    TrackInfo track;
    Cover cover;            // la que publica Windows; solo si se ha pedido
    double position = 0, duration = 0;
};

// Cuánto se parece un identificador de sesión de Windows a la aplicación oficial:
// 2 = instalador o Microsoft Store, 1 = contiene "spotify", 0 = otra cosa.
int spotify_match(std::string_view app_id);

// Control remoto de otra aplicación. No recibe ni toca su audio. Ninguna llamada bloquea.
class MediaControl {
public:
    virtual ~MediaControl() = default;
    virtual void status(MediaStatus& out) = 0;
    virtual void set_goal(MediaGoal g, bool watch) = 0; // en cada fotograma; watch: el menú quiere ver el estado
    virtual void user_play(bool on) = 0;                // decisión del usuario en el menú
    virtual void skip(bool forward) = 0;
    virtual void want_cover(bool) {}
    virtual void ask(MediaCommand, double) {}  // Shuffle (0 o 1), Repeat (Repeat) y Seek (segundos)
    virtual void hold_when_idle(bool) {}       // pausar si el juego deja de llamar; de fábrica, sí
};

// Decide qué orden enviar comparando el objetivo con lo observado. Sin hilos ni reloj propios.
class MediaPilot {
public:
    enum class Order { None, Play, Pause };
    void set_goal(MediaGoal g, double now);
    void user_play(bool on, double now);
    // Una lectura nueva del reproductor. Devuelve la orden necesaria, si la hay.
    Order step(const MediaStatus& seen, double now);
    void skipped(double now) { glitch_until_ = now + 2; } // tras un salto hay un hueco que no es una pausa
    bool owns_sound() const { return engaged_ && !quiet_; } // suena porque el mod la puso
    bool user_paused() const { return user_paused_; }
    bool idle() const { return goal_ == MediaGoal::Off && !engaged_; }
    MediaGoal goal() const { return goal_; }

private:
    Order order(Order o, double now);
    void fresh() { tries_ = 0; next_try_ = -1; }

    MediaGoal goal_ = MediaGoal::Off;
    bool engaged_ = false;     // el mod ha hecho sonar Spotify; solo entonces puede pausarlo
    bool user_paused_ = false;
    bool sounding_ = false;    // sonaba con el objetivo Play
    bool quiet_ = true;        // silencio confirmado: si vuelve a sonar, ha sido el usuario
    bool session_ = false;
    bool ours(double now) const { return now - own_pause_at_ < kLate; }
    static constexpr double kLate = 4; // Spotify puede tardar en cumplir una pausa y en decirlo
    double own_pause_at_ = -100;       // última pausa pedida que aún no se ha visto cumplida
    double silent_since_ = -1, outside_pause_at_ = -100, glitch_until_ = -100;
    int tries_ = 0;
    double next_try_ = -1;
};

// Acceso al reproductor. Todo se llama desde el hilo de MediaWorker; los fallos se lanzan.
class MediaBackend {
public:
    virtual ~MediaBackend() = default;
    virtual MediaStatus read() = 0;
    virtual bool command(MediaCommand c, double value = 0) = 0; // false: la aplicación la rechazó
    virtual Cover cover() { return nullptr; } // de la canción que devolvió la última lectura
};

class MediaWorker final : public MediaControl {
public:
    // stop pasa a true al cerrar: las esperas del backend deben atenderlo.
    using Factory = std::function<std::unique_ptr<MediaBackend>(const std::atomic<bool>& stop)>;
    explicit MediaWorker(Factory f);
    ~MediaWorker() override;
    void status(MediaStatus& out) override;
    void set_goal(MediaGoal g, bool watch) override;
    void user_play(bool on) override;
    void skip(bool forward) override;
    void want_cover(bool on) override;
    void ask(MediaCommand c, double value) override;
    void hold_when_idle(bool on) override;

private:
    void run();
    static double clock();

    Factory factory_;
    std::mutex mu_;
    std::condition_variable cv_;
    MediaStatus st_;
    MediaGoal goal_ = MediaGoal::Off;
    bool watch_ = false, wake_ = false, user_on_ = true, want_cover_ = false, idle_hold_ = true;
    double asked_[3] = {-1, -1, -1}; // Shuffle, Repeat y Seek pendientes; -1 nada
    double beat_ = 0;
    uint32_t user_seq_ = 0, user_done_ = 0;
    int skips_ = 0;
    std::atomic<bool> quit_{false};
    std::thread thread_; // el último: arranca con todo lo demás listo
};

// Implementación con los controles multimedia de Windows; nullptr si no están disponibles.
std::unique_ptr<MediaControl> make_system_media_control();

} // namespace va
