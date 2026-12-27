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
    int number = 0; // orden dentro del disco; 0 si no se sabe
};
using Cover = std::shared_ptr<const std::vector<uint8_t>>; // JPEG o PNG tal cual; nulo si no hay

enum class Source { Local, Spotify };
// Qué ocurre al bajarse del vehículo.
enum class ExitMode { World, Pause, Follow };
// Cuándo callar en misiones: Auto = cinemáticas y radio controlada por el guion; Always = toda la misión.
enum class MissionMode { Auto, Always, Never, Duck };
// Por dónde suena, se abra Vice Music desde donde se abra. Auto: en el coche, el coche; a pie, los auriculares si los
// lleva. Ears: a pie siempre con auriculares, los lleve o no (virtuales); al subir a un vehículo pasa a sus altavoces.
enum class Output { Auto, Ears, Car, Phone };
// Auriculares del personaje: detectados, dados por puestos o por quitados.
enum class EarsMode { Auto, On, Off };
constexpr EarsMode ears_mode(Output o) { return o == Output::Auto ? EarsMode::Auto : o == Output::Ears ? EarsMode::On : EarsMode::Off; }
// Lo último que el jugador eligió oír en un vehículo.
enum class CarChoice { None, Original, Local, Spotify };
struct CarNote { uint32_t who = 0; uint64_t model = 0; CarChoice choice = CarChoice::None; };
constexpr size_t kCarNotes = 40;
enum class Repeat { List, One, Off };
// Qué hace la música en cada situación. Duck la baja; con Spotify, mediante el mezclador de Windows.
enum class Rule { Keep, Duck, Mute };
enum class Moment { Swim, Talk, Call, Cutscene, Combat, Menu, Loading, Switch, Engine };
constexpr int kMoments = 9;

} // namespace va
