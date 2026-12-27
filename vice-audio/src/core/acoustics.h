#pragma once
#include "core/config.h"
#include "core/types.h"
#include <array>

namespace va {

// Aberturas de la carrocería. Los valores desconocidos se dejan en "cerrado".
struct Cabin {
    std::array<float, 6> door{};   // 0..1: del. izq., del. der., tras. izq., tras. der., capó, maletero
    std::array<float, 4> window{}; // 1 = bajada o rota; mismo orden que las puertas
    float roof = 0;                // 1 = descapotado
    bool open_body = false;        // sin techo: moto, buggy, lancha...
    float speed = 0;               // metros por segundo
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
// Lo mismo oído desde dentro, en los asientos delanteros: lo de delante cuenta entero, lo de atrás menos.
float cabin_openness_inside(const Cabin& c);
// El juego dice "abierta" o "cerrada" de un fotograma a otro; aquí se pasa de una a otra poco a poco.
class CabinSmoother {
public:
    static constexpr float kTau = 0.45f; // segundos
    const Cabin& step(const Cabin& to, const Handle& car, double now);

private:
    Cabin c_;
    Handle car_;
    double at_ = -1;
};
// Cuánto tapa el viento, de 0 a 1: nada en un coche cerrado o a menos de unos 30 km/h.
float wind(const Cabin& c);
// Dentro del coche. Cerrado suena como en el disco. Al abrir, la música cede sitio a la calle: menos volumen y menos
// graves, y más con la velocidad. El sonido del juego no se toca.
AcousticTarget interior(const Config& cfg, const Cabin& cabin = {});
inline AcousticTarget headphones() { return {1, 20000, 0, 1, 0.06f, 1, 0}; } // tal cual, sin posición
// Altavoz del móvil: mono, sin graves y más flojo; guardado en el bolsillo, además apagado.
inline AcousticTarget phone_speaker(bool in_hand) { return in_hand ? AcousticTarget{0.6f, 9000, 0, 0, 0.15f, 0, 0} : AcousticTarget{0.3f, 2500, 0, 0, 0.25f, 0, 0}; }
AcousticTarget underwater(AcousticTarget t); // con la cabeza bajo el agua
// forward: dirección del morro; {0,0,0} si no se conoce. walls: hay un edificio de por medio. room: los dos están en la misma sala.
AcousticTarget exterior(const Config& cfg, const Cabin& cabin, const Listener& l, const Vec3& source, const Vec3& forward = {}, bool walls = false, bool room = false);

} // namespace va
