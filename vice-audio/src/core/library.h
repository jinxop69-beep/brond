#pragma once
#include "core/types.h"
#include <atomic>
#include <filesystem>
#include <memory>
#include <random>
#include <unordered_map>
#include <vector>

namespace va {

constexpr size_t kNone = SIZE_MAX;

struct Track {
    std::filesystem::path path;
    TrackInfo info;
    size_t id = 0;     // posición en Library::tracks
    std::string words; // título, artista y álbum sin acentos ni mayúsculas, para buscar
    int64_t stamp = 0; // fecha y tamaño del archivo: si no cambian, no se vuelven a leer las etiquetas
};

// Lista de reproducción: toda la música, una subcarpeta o un archivo .m3u/.m3u8.
struct TrackList {
    std::string name;
    std::filesystem::path file; // vacío salvo en .m3u/.m3u8
    std::vector<size_t> items;  // índices de Library::tracks
    bool editable = false;      // solo .m3u8 dentro de la carpeta de música
};
// Artista o álbum.
struct Group {
    std::string key, name, detail, words; // words: el nombre sin acentos ni mayúsculas. key: "artista:..." o "album:...", válida como lista
    std::vector<size_t> items;
};

// Fotografía de la biblioteca. Una vez publicada no cambia: se comparte entre hilos sin bloqueos.
struct Library {
    std::filesystem::path dir;
    std::vector<Track> tracks;
    std::vector<TrackList> lists; // lists[0] siempre es toda la música, por título
    std::vector<Group> artists, albums;
    std::vector<bool> favorite;   // por índice de tracks
    uint32_t epoch = 0;           // los índices solo valen entre fotografías con la misma
    std::unordered_map<std::string, size_t> index;

    size_t find(const std::filesystem::path& p) const; // kNone si no está
    const TrackList* list(std::string_view name) const;
    // Canciones de una lista, un artista o un álbum; nulo si ya no existe.
    const std::vector<size_t>* resolve(std::string_view key) const;
    std::string title_of(std::string_view key) const;
    const TrackList* favorites() const; // nulo si aún no hay ninguna
    void refresh_favorites();
};
using LibraryPtr = std::shared_ptr<const Library>;
inline constexpr const char* kFavorites = "Favoritos"; // Favoritos.m3u8: una lista normal que se puede llevar a otro sitio
bool is_favorites(const TrackList& l);

struct Hits {
    std::string query;
    LibraryPtr lib;
    std::vector<size_t> songs;                  // índices de tracks
    std::vector<size_t> artists, albums, lists; // índices de cada tabla
};
// Todas las palabras deben aparecer. Primero lo que empieza como la búsqueda.
Hits search_library(LibraryPtr lib, std::string_view query, size_t limit = 60);

bool is_supported_audio(const std::filesystem::path& p);
// Lee solo cabeceras (ID3v2/ID3v1, comentarios Vorbis en FLAC y OGG). Nunca lanza.
TrackInfo read_tags(const std::filesystem::path& p) noexcept;
// Duración de un MP3 (Xing/Info o tasa constante) u OGG en segundos, sin decodificarlo. 0 si no se sabe.
double estimate_duration(const std::filesystem::path& p) noexcept;
// Recorre la carpeta sin seguir enlaces; ordenado. cancel permite cerrar rápido. before: lo ya leído, para reutilizarlo.
std::vector<Track> scan_library(const std::filesystem::path& dir, const std::atomic<bool>& cancel, const Library* before = nullptr, size_t max_tracks = 20000);

Library load_library(const std::filesystem::path& dir, const std::atomic<bool>& cancel, const Library* before = nullptr);
// Rutas de un .m3u/.m3u8. Descarta direcciones web, rutas de red ajenas a root y formatos no admitidos.
std::vector<std::filesystem::path> read_m3u(const std::filesystem::path& file, const std::filesystem::path& root);
// Cambian solo la línea afectada y conservan el resto. Escritura atómica. false si no se pudo.
bool m3u_create(const std::filesystem::path& file);
bool m3u_add(const std::filesystem::path& file, const Track& t);
bool m3u_remove(const std::filesystem::path& file, const std::filesystem::path& track);
bool m3u_move(const std::filesystem::path& file, const std::filesystem::path& track, int dir); // una posición arriba (-1) o abajo (+1)
// Nombre libre para una lista nueva: "Lista 1.m3u8", "Lista 2.m3u8"...
std::filesystem::path free_list_name(const std::filesystem::path& dir);

// Lo que recuerda entre partidas. Archivos de texto en la carpeta de datos, escritos de forma atómica.
struct Played { std::filesystem::path path; int64_t when = 0; }; // segundos desde 1970
constexpr size_t kMaxHistory = 300;
struct Session {
    std::filesystem::path song;
    double position = 0;
    std::vector<std::filesystem::path> queue;
};
std::vector<Played> read_history(const std::filesystem::path& file); // la más reciente primero
bool write_history(const std::filesystem::path& file, const std::vector<Played>& h);
Session read_session(const std::filesystem::path& file);
bool write_session(const std::filesystem::path& file, const Session& s);

// Orden de reproducción sobre índices de Library::tracks. Sin hilos propios.
class Playlist {
public:
    explicit Playlist(uint32_t seed = std::random_device{}()) : rng_(seed) {}
    // keep: la que suena. Si ya no está en la lista, al avanzar se sigue por donde iba.
    void set(std::vector<size_t> items, size_t keep = kNone);
    void set_shuffle(bool on);
    size_t current() const { return order_.empty() ? kNone : items_[order_[pos_]]; }
    bool next(bool wrap = true); // false: era la última y wrap no deja volver a empezar
    void prev();
    bool jump(size_t id);
    std::vector<size_t> upcoming(size_t n, bool wrap) const;
    size_t size() const { return items_.size(); }
    size_t position() const { return pos_; }
    const std::vector<size_t>& items() const { return items_; }

private:
    void rebuild(size_t keep);
    std::vector<size_t> items_, order_;
    size_t pos_ = 0;
    bool shuffle_ = false, gap_ = false; // gap_: current() aún no ha sonado
    std::mt19937 rng_;
};

} // namespace va
