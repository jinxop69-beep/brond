#pragma once
#include "audio/dsp.h"
#include "core/library.h"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace va {

struct EngineStatus {
    TrackInfo track;
    Cover cover;           // solo si alguien la ha pedido
    size_t index = 0, count = 0;
    double position = 0, duration = 0; // segundos; duration 0 = desconocida
    bool scanning = false;
    bool has_track = false;
    std::string error; // vacío si todo va bien
    uint32_t serial = 0; // cambia con cada canción
    std::string list;    // lista en uso
    std::string note;    // resultado de la última orden sobre listas
    uint32_t note_serial = 0;
};

struct ListInfo {
    std::string name;
    size_t count = 0;
    bool editable = false, has_current = false;
};
using ListInfos = std::shared_ptr<const std::vector<ListInfo>>;

// Radio local. Un hilo propio escanea, decodifica, funde canciones y abre el
// dispositivo. render() corre en el hilo de audio y nunca bloquea ni reserva.
class Engine {
public:
    // open_device=false: pruebas y render fuera de línea.
    explicit Engine(bool open_device = true);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // list vacío o desconocido: toda la música.
    void set_library(std::filesystem::path dir, std::string list = {});
    void select_list(std::string name);
    void edit_list(std::string name, bool add); // añade o quita la canción actual
    void create_list();                         // lista nueva con la canción actual
    ListInfos lists() const;                    // nunca nulo
    void set_shuffle(bool on);
    void set_crossfade_ms(int ms);
    void want_cover(bool on); // con false no se lee ninguna imagen
    void next();
    void prev();
    void set_playing(bool on);
    bool playing() const { return playing_; }
    void set_volume(float v) { volume_ = clamp01(v); }
    void set_target(const AcousticTarget& t) { spatial_.set_target(t); }
    // Llamar en cada tick del juego. Sin llamadas durante 1,5 s, silencio. Si nunca se llama, no actúa.
    void heartbeat();
    float audible_level() const { return spatial_.current_gain(); }
    EngineStatus status() const;
    void status(EngineStatus& out) const; // reutiliza la memoria de out
    uint64_t underruns() const { return underruns_; }
    size_t buffered() const { return ring_.readable(); }

    void render(float* out, uint32_t frames);
    void stop(); // idempotente; une el hilo

private:
    struct Deck;
    struct Device;
    enum class Cmd { Next, Prev };
    void run();
    void handle(Cmd c);
    std::unique_ptr<Deck> open_current(int direction);
    void begin(std::unique_ptr<Deck> d);
    bool produce();
    void post(std::function<void()> f, bool droppable = false);
    void update_device();
    void load();
    void load_cover();
    void apply_list();
    void publish_lists();
    void note(std::string text);
    TrackList* find_list(const std::string& name);

    std::atomic<bool> playing_{false}, quit_{false};
    std::atomic<int64_t> beat_{0};
    std::atomic<float> volume_{0.8f};
    std::atomic<uint64_t> underruns_{0};
    Ring ring_{16384}; // 341 ms
    SpatialProcessor spatial_;
    float fade_ = 0; // hilo de audio

    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> queue_;
    EngineStatus status_;
    ListInfos lists_ = std::make_shared<std::vector<ListInfo>>();

    // Solo hilo de trabajo:
    std::filesystem::path dir_;
    Library lib_;
    std::string list_name_;
    size_t cur_id_ = SIZE_MAX;
    Playlist list_;
    int crossfade_frames_ = 43200;
    bool want_cover_ = false;
    std::unique_ptr<Deck> cur_, out_deck_;
    size_t fade_pos_ = 0, fade_len_ = 0;
    std::vector<float> mix_, tmp_;
    std::unique_ptr<Device> device_;
    bool open_device_;
    std::chrono::steady_clock::time_point idle_since_{}, retry_at_{}, reopen_at_{};
    std::thread thread_;
};

} // namespace va
