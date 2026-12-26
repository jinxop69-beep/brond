#pragma once
#include "core/config.h"
#include "core/types.h"
#include <array>

namespace va {

// Aberturas de la carrocería. Los valores desconocidos se dejan en "cerrado".
struct Cabin {
    std::array<float, 6> door{}; // 0..1: del. izq., del. der., tras. izq., tras. der., capó, maletero
    int open_windows = 0;        // ventanillas laterales bajadas o rotas
    float roof = 0;              // 1 = descapotado
    bool open_body = false;      // sin techo: moto, buggy, lancha...
};

struct Listener {
    Vec3 pos;
    float yaw = 0; // radianes; adelante = (-sin, cos)
};

struct AcousticTarget {
    float gain = 0;
    float cutoff_hz = 20000;
    float pan = 0;   // -1 izquierda .. 1 derecha
    float width = 1; // 1 estéreo original, 0 mono
};

// 0 cabina estanca, 1 completamente abierta.
float cabin_openness(const Cabin& c);
AcousticTarget interior(const Config& cfg);
AcousticTarget exterior(const Config& cfg, const Cabin& cabin, const Listener& l, const Vec3& source);

} // namespace va
