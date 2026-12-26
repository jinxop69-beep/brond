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
    size_t index = 0, count = 0;
    double position = 0, duration = 0; // segundos; duration 0 = desconocida
    bool scanning = false;
    bool has_track = false;
    std::string error; // vacío si todo va bien
    uint32_t serial = 0; // cambia con cada canción
};

// Radio local. Un hilo propio escanea, decodifica, funde canciones y abre el
// dispositivo. render() corre en el hilo de audio y nunca bloquea ni reserva.
class Engine {
public:
    // open_device=false: pruebas y render fuera de línea.
    explicit Engine(bool open_device = true);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    void set_library(std::filesystem::path dir);
    void set_shuffle(bool on);
    void set_crossfade_ms(int ms);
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
    uint64_t underruns() const { return underruns_; }
    size_t buffered() const { return ring_.readable(); }

    void render(float* out, uint32_t frames);
    void stop(); // idempotente; une el hilo

private:
    struct Deck;
    struct Device;
    enum class Cmd { Next, Prev, Rescan };
    void run();
    void handle(Cmd c);
    std::unique_ptr<Deck> open_current(int direction);
    void begin(std::unique_ptr<Deck> d);
    bool produce();
    void post(std::function<void()> f, bool droppable = false);
    void update_device();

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

    // Solo hilo de trabajo:
    std::filesystem::path dir_;
    Playlist list_;
    int crossfade_frames_ = 43200;
    std::unique_ptr<Deck> cur_, out_deck_;
    size_t fade_pos_ = 0, fade_len_ = 0;
    std::vector<float> mix_, tmp_;
    std::unique_ptr<Device> device_;
    bool open_device_;
    std::chrono::steady_clock::time_point idle_since_{}, retry_at_{};
    std::thread thread_;
};

} // namespace va
