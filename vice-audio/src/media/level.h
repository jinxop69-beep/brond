#pragma once
#include "core/acoustics.h"
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
#include <utility>

namespace va {

// Volumen de Spotify en el mezclador de Windows: el mismo control que el panel de volumen por aplicación.
// Solo son números de volumen. El mod no recibe, copia ni procesa el sonido.
struct Levels {
    float volume = 1, left = 1, right = 1; // de 0 a 1, como en Windows
};

// Lo que el juego quiere, sobre lo que el usuario tenía puesto en Windows.
struct LevelGoal {
    float gain = 1;       // 1 = el volumen del usuario; nunca más
    float pan = 0;        // -1 izquierda .. 1 derecha
    float smooth = 0.08f; // constante de tiempo en segundos
    bool operator==(const LevelGoal&) const = default;
};
// Lo mismo que oye el jugador con música local, sin lo que el mezclador no sabe hacer: apagar agudos o graves, el
// eco y mezclar en mono. Lo que el filtro quitaría de sonoridad se baja de volumen.
LevelGoal level_of(const AcousticTarget& t);
Levels apply(const Levels& user, float gain, float pan);

class LevelControl {
public:
    virtual ~LevelControl() = default;
    // Ninguna bloquea. En cada fotograma, una de las dos.
    virtual void set(const LevelGoal& g, bool from_silence = false) = 0; // from_silence: empieza en cero y sube
    virtual void release() = 0;  // devolver a Windows el volumen del usuario
    virtual bool ready() const = 0; // Spotify aparece en el mezclador y obedece
    // Juego en pausa: 0 = la música se calla y se devuelve el volumen del usuario; otro valor multiplica al actual.
    virtual void idle_gain(float) {}
};

// Qué volumen tenía el usuario en cada sesión y si lo ha movido él. Sin hilos ni reloj.
class LevelKeeper {
public:
    // now: lo que hay en Windows. Devuelve lo que hay que escribir, si algo cambia; si Windows lo acepta, written().
    // Nada cuenta como hecho, ni se olvida el apunte, hasta verlo en el siguiente now: Windows puede rechazarlo o no aplicarlo.
    std::optional<Levels> step(const std::string& id, const Levels& now, float gain, float pan);
    std::optional<Levels> give_back(const std::string& id, const Levels& now); // la olvida al ver que ya está devuelta
    void written(const std::string& id); // Windows ha aceptado lo último que se pidió
    // Sesiones gemelas (id-1, id-2...) que ya no existen: Windows guarda un solo volumen para todas, el ya devuelto.
    void drop_lost_twins(const std::vector<std::string>& present);
    bool empty() const { return kept_.empty(); }
    bool touched() const; // algo no está como lo tenía el usuario
    bool changed() const { return changed_; } // hay que volver a guardar el apunte
    void saved() { changed_ = false; }
    std::string note() const;             // apunte en disco: sobrevive a un cierre inesperado
    void recover(std::string_view note);

private:
    struct Kept {
        std::string id;
        Levels user, wrote, tried; // wrote: lo último que se ha visto cumplido; tried: lo último que se pidió
        float gain = 1, next_gain = 1; // con qué ganancia se calcularon wrote y tried
        bool accepted = false;         // Windows dijo que sí a tried
        bool off = false;       // en Windows hay, o puede haber, otra cosa que lo del usuario
        bool from_note = false; // viene de otra sesión: no se sabe qué escribió
    };
    Kept& keep(const std::string& id, const Levels& now);
    static bool arrived(Kept& k, const Levels& want, const Levels& now, float gain, bool exact);
    std::vector<Kept> kept_;
    bool changed_ = false;
};

struct LevelSession {
    std::string id; // estable entre arranques de Spotify; no contiene rutas ni nombres
    Levels now;
};
// Acceso al mezclador. Todo se llama desde el hilo de LevelWorker; los fallos se lanzan.
class LevelBackend {
public:
    virtual ~LevelBackend() = default;
    virtual std::vector<LevelSession> read(bool refresh) = 0; // refresh: volver a buscar sesiones
    virtual void write(size_t i, const Levels& v) = 0;        // índice de la última lectura
};

class LevelWorker final : public LevelControl {
public:
    using Factory = std::function<std::unique_ptr<LevelBackend>()>;
    LevelWorker(Factory f, std::filesystem::path note);
    ~LevelWorker() override;
    void set(const LevelGoal& g, bool from_silence) override;
    void release() override;
    bool ready() const override { return ready_; }
    void idle_gain(float g) override;

private:
    void run();
    void save_note();
    static double clock();

    Factory factory_;
    std::filesystem::path note_;
    LevelKeeper keeper_; // solo el hilo
    std::mutex mu_;
    std::condition_variable cv_;
    LevelGoal goal_;
    bool on_ = false, fresh_ = false, wake_ = false;
    float idle_ = 0;
    double beat_ = 0;
    std::atomic<bool> ready_{false};
    bool quit_ = false;
    std::thread thread_; // el último
};

// Mezclador de Windows, solo para el proceso de la aplicación oficial de Spotify.
std::unique_ptr<LevelBackend> make_mixer_backend(const wchar_t* exe = L"Spotify.exe");
std::unique_ptr<LevelControl> make_system_level_control(std::filesystem::path note);
// Devuelve ahora mismo el volumen apuntado, si lo hay. Para la herramienta de reparación.
bool restore_levels(LevelBackend& mixer, const std::filesystem::path& note);

} // namespace va
