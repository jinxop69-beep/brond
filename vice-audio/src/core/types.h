#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace va {

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    float dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    float length() const { return std::sqrt(dot(*this)); }
    bool finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
};

struct Handle { // manejador de entidad de 16 bytes, opaco
    uint64_t lo = 0, hi = 0;
    bool valid() const { return lo != 0 || hi != 0; }
    bool operator==(const Handle& o) const { return lo == o.lo && hi == o.hi; }
};

inline float clamp01(float v) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

struct TrackInfo {
    std::string title;
    std::string artist;
    std::string album;
};
using Cover = std::shared_ptr<const std::vector<uint8_t>>; // JPEG o PNG tal cual; nulo si no hay

enum class Source { Local, Spotify };
// Qué ocurre al bajarse del vehículo.
enum class ExitMode { World, Pause, Follow };
// Cuándo callar en misiones: Auto = cinemáticas y radio controlada por el guion; Always = toda la misión.
enum class MissionMode { Auto, Always, Never };
// Auriculares del personaje: detectados, puestos o quitados a mano.
enum class EarsMode { Auto, On, Off };

} // namespace va
