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
    bool ended = false;    // acabó la lista y la repetición está desactivada
    bool from_queue = false;
    size_t id = kNone;     // índice en la biblioteca de esa época
    uint32_t epoch = 0;
    std::string error; // vacío si todo va bien
    uint32_t serial = 0; // cambia con cada canción
    std::string list;    // lista, artista o álbum en uso
    std::string note;    // resultado de la última orden sobre listas
    uint32_t note_serial = 0;
};

// Qué sonará después. Una vez publicado no cambia.
struct Upcoming {
    LibraryPtr lib;
    std::vector<size_t> queue, next; // lo que ha puesto el jugador y, después, lo que sigue en la lista
};
using HistoryPtr = std::shared_ptr<const std::vector<Played>>;

// Radio local. Un hilo decodifica, funde canciones y abre el dispositivo; otro lee y escribe el disco: carpeta de
// música, listas, carátulas y búsquedas. Así ninguna de esas tareas puede dejar sin sonido al primero.
// render() corre en el hilo de audio y nunca bloquea ni reserva. Ninguna función pública espera al disco.
class Engine {
public:
    // open_device=false: pruebas y render fuera de línea.
    explicit Engine(bool open_device = true);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    using Path = std::filesystem::path;
    // key vacía o desconocida: toda la música. state: carpeta donde recordar la canción, la cola y el historial.
    void set_library(Path dir, std::string key = {}, Path state = {});
    // Reproduce una lista, un artista o un álbum, desde song si se indica.
    void play(std::string key, Path song = {});
    void next();
    void prev();
    void seek(double seconds);
    void replay(); // tras acabar la lista
    void set_shuffle(bool on);
    void set_repeat(Repeat r);
    void set_crossfade_ms(int ms);

    void enqueue(Path song, bool first); // first: justo después de la que suena
    void unqueue(size_t at, Path song); // at es una pista: si la cola ha avanzado, manda la canción
    void play_queued(size_t at, Path song); // ya, sin cambiar de lista
    void clear_queue();

    // Cambios en disco. El resultado se anuncia en EngineStatus::note.
    void toggle_favorite(Path song);
    void create_list(std::string name = {}, Path song = {}); // sin nombre, "Lista N"
    void edit_list(std::string name, Path song, bool add);
    void move_in_list(std::string name, Path song, int dir);
    void rename_list(std::string name, std::string to);
    void delete_list(std::string name); // el archivo se conserva como .m3u8.bak
    void clear_history();

    // Consultas: devuelven lo último publicado. Nunca nulas.
    LibraryPtr library() const;
    std::shared_ptr<const Upcoming> upcoming() const;
    HistoryPtr history() const;
    void search(std::string query);
    std::shared_ptr<const Hits> hits() const; // puede ser aún el de la búsqueda anterior: lleva su texto
    void want_cover(bool on); // con false no se lee ninguna imagen
    void want_art(Path song); // carátula de otra canción, para la cabecera de un álbum; vacía: ninguna
    Cover art(const Path& song) const;

    void set_playing(bool on);
    bool playing() const { return playing_; }
    void set_volume(float v) { volume_ = clamp01(v); }
    void set_target(const AcousticTarget& t) { spatial_.set_target(t); }
    // Llamar en cada tick del juego. Sin llamadas durante 1,5 s, silencio. Si nunca se llama, no actúa.
    void heartbeat();
    // Volumen mientras el juego no llama (menú de pausa): 0 calla. A los 10 minutos calla siempre.
    void set_idle_level(float v) { idle_level_ = clamp01(v); }
    float audible_level() const { return spatial_.current_gain(); }
    EngineStatus status() const;
    void status(EngineStatus& out) const; // reutiliza la memoria de out
    uint64_t underruns() const { return underruns_; }
    size_t buffered() const { return ring_.readable(); }

    void render(float* out, uint32_t frames);
    void stop(); // idempotente; une los hilos

private:
    struct Deck;
    struct Device;
    void run();
    std::unique_ptr<Deck> open(size_t id);
    std::unique_ptr<Deck> open_list(int direction);
    std::unique_ptr<Deck> pick(int direction, bool manual);
    void begin(std::unique_ptr<Deck> d, int fade_frames, bool fresh = true);
    void skip(int direction);
    bool drop_queued(size_t at, const Path& song);
    bool produce();
    void post(std::function<void()> f, bool droppable = false);
    void update_device();
    void adopt(LibraryPtr lib, const Session* resume);
    void apply_list(size_t keep);
    void cue(size_t id, double at, bool fresh);
    void load_cover();
    void publish_next();
    void save_session();
    void count_play();
    static constexpr int kSoft = int(kRate) / 20; // 50 ms: ningún salto pedido a mano corta en seco, ni sin fundido
    int short_fade() const { return std::clamp(crossfade_frames_, kSoft, int(kRate * 9 / 10)); }
    size_t reserve() const { return size_t(std::max(crossfade_frames_, kSoft)) + 2048; } // decodificado por adelantado
    bool startable() const { return !cur_ && list_.size() && !ended_ && !cueing_; }

    void desk(std::function<void()> f);
    void run_desk();
    void shelve(LibraryPtr lib, const Session* resume);
    void edit(std::function<bool(Library&, std::string&)> f); // devuelve si ha cambiado algo; el texto se anuncia
    void note(std::string text);

    std::atomic<bool> playing_{false}, quit_{false}, desk_quit_{false};
    std::atomic<int64_t> beat_{0};
    std::atomic<float> volume_{0.8f}, idle_level_{0};
    std::atomic<uint64_t> underruns_{0};
    std::atomic<uint32_t> cover_ticket_{0}, art_ticket_{0}, search_ticket_{0}, seek_ticket_{0};
    Ring ring_{16384}; // 341 ms
    SpatialProcessor spatial_;
    float fade_ = 0; // hilo de audio

    mutable std::mutex mu_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> queue_;
    EngineStatus status_;
    LibraryPtr shown_ = std::make_shared<Library>();
    std::shared_ptr<const Upcoming> upcoming_ = std::make_shared<Upcoming>();
    HistoryPtr history_ = std::make_shared<std::vector<Played>>();
    std::shared_ptr<const Hits> hits_ = std::make_shared<Hits>();
    Path art_of_;
    Cover art_;

    // Solo hilo de sonido:
    LibraryPtr lib_;
    std::string key_;
    size_t cur_id_ = kNone;
    Playlist list_;
    std::deque<size_t> user_queue_;
    bool from_queue_ = false, ended_ = false, last_ = false, cueing_ = false, counted_ = false;
    uint64_t heard_ = 0;
    Repeat repeat_ = Repeat::List;
    int crossfade_frames_ = 43200;
    bool want_cover_ = false;
    std::unique_ptr<Deck> cur_, out_deck_;
    size_t fade_pos_ = 0, fade_len_ = 0;
    std::vector<float> mix_, tmp_;
    std::unique_ptr<Device> device_;
    bool open_device_, was_playing_ = false;
    std::chrono::steady_clock::time_point idle_since_{}, retry_at_{}, reopen_at_{}, saved_at_{};

    // Solo hilo de disco:
    LibraryPtr shelf_;
    std::vector<LibraryPtr> retired_; // se liberan aquí: vaciar miles de canciones no debe tocarle al juego
    bool restored_ = false;

    Path state_; // se fija al empezar
    std::mutex desk_mu_;
    std::condition_variable desk_cv_;
    std::deque<std::function<void()>> desk_jobs_;
    std::thread thread_, desk_thread_;
};

} // namespace va
