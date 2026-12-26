#pragma once
#include "core/config.h"
#include "core/types.h"
#include <array>

namespace va {

// Aberturas de la carrocería. Los valores desconocidos se dejan en "cerrado".
struct Cabin {
    std::array<float, 6> door{};   // 0..1: del. izq., del. der., tras. izq., tras. der., capó, maletero
    std::array<bool, 4> window{};  // true = bajada o rota; mismo orden que las puertas
    float roof = 0;                // 1 = descapotado
    bool open_body = false;        // sin techo: moto, buggy, lancha...
};

struct Listener {
    Vec3 pos;
    float yaw = 0; // radianes; adelante = (-sin, cos)
};

struct AcousticTarget {
    float gain = 0;
    float cutoff_hz = 20000;
    float pan = 0;       // -1 izquierda .. 1 derecha
    float width = 1;     // 1 estéreo original, 0 mono
    float smooth = 0.06f; // constante de tiempo en segundos
    float bass = 1;       // graves por debajo de unos 150 Hz: 1 como en el disco, 0 sin ellos
    float echo = 0;       // resonancia de la sala, 0..1
};

// 0 cabina estanca, 1 completamente abierta. toward: del coche al oyente, en ejes del coche
// (x derecha, y delante); {0,0} si no se conoce. Una puerta abierta se oye más desde su lado.
float cabin_openness(const Cabin& c, float toward_x = 0, float toward_y = 0);
// Dentro del coche. Cerrado suena como en el disco; lo que se abre deja escapar graves y algo de volumen.
AcousticTarget interior(const Config& cfg, const Cabin& cabin = {});
inline AcousticTarget headphones() { return {1, 20000, 0, 1, 0.06f, 1, 0}; } // tal cual, sin posición
AcousticTarget underwater(AcousticTarget t); // con la cabeza bajo el agua
// forward: dirección del morro; {0,0,0} si no se conoce. walls: hay un edificio de por medio. room: los dos están en la misma sala.
AcousticTarget exterior(const Config& cfg, const Cabin& cabin, const Listener& l, const Vec3& source, const Vec3& forward = {}, bool walls = false, bool room = false);

} // namespace va
