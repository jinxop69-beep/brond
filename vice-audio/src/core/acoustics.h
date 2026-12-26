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
};

// 0 cabina estanca, 1 completamente abierta. toward: del coche al oyente, en ejes del coche
// (x derecha, y delante); {0,0} si no se conoce. Una puerta abierta se oye más desde su lado.
float cabin_openness(const Cabin& c, float toward_x = 0, float toward_y = 0);
AcousticTarget interior(const Config& cfg);
// forward: dirección del morro; {0,0,0} si no se conoce.
AcousticTarget exterior(const Config& cfg, const Cabin& cabin, const Listener& l, const Vec3& source, const Vec3& forward = {});

} // namespace va
