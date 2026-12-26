#pragma once
#include "core/types.h"
#include <atomic>
#include <filesystem>
#include <random>
#include <vector>

namespace va {

struct Track {
    std::filesystem::path path;
    TrackInfo info;
};

bool is_supported_audio(const std::filesystem::path& p);
// Lee solo cabeceras (ID3v2/ID3v1, comentarios Vorbis en FLAC y OGG). Nunca lanza.
TrackInfo read_tags(const std::filesystem::path& p) noexcept;
// Duración de un MP3 (Xing/Info o tasa constante) u OGG en segundos, sin decodificarlo. 0 si no se sabe.
double estimate_duration(const std::filesystem::path& p) noexcept;
// Recorre la carpeta sin seguir enlaces; ordenado. cancel permite cerrar rápido.
std::vector<Track> scan_library(const std::filesystem::path& dir, const std::atomic<bool>& cancel, size_t max_tracks = 20000);

// Orden de reproducción. Sin hilos propios.
class Playlist {
public:
    explicit Playlist(uint32_t seed = std::random_device{}()) : rng_(seed) {}
    void set_tracks(std::vector<Track> tracks); // conserva la canción actual si sigue existiendo
    void set_shuffle(bool on);
    const Track* current() const;
    const Track* next();
    const Track* prev();
    size_t size() const { return tracks_.size(); }
    size_t position() const { return pos_; }

private:
    void rebuild(size_t keep);
    std::vector<Track> tracks_;
    std::vector<size_t> order_;
    size_t pos_ = 0;
    bool shuffle_ = false;
    std::mt19937 rng_;
};

} // namespace va
