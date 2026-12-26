#pragma once
#include "core/acoustics.h"
#include <string_view>

namespace va {

enum class Wheel { Unavailable, Tuned, NotTuned };

struct GameState {
    bool ready = false;   // hay jugador y los datos son fiables
    bool blocked = false; // cinemática o pantalla en negro
    bool in_vehicle = false;
    Handle vehicle;       // vehículo ocupado
    bool vehicle_has_radio = true;
    bool game_radio_on = false;
    Wheel wheel = Wheel::Unavailable;
    uint32_t station = 0;        // emisora original sintonizada; 0 si está apagada o no se sabe
    bool scripted_radio = false; // el guion controla la radio del coche
    int mission = -1;            // 1 en misión, 0 fuera, -1 desconocido
    // Datos del vehículo emisor pedido a poll():
    bool source_ok = false; // existe, no está destruido ni hundido
    Vec3 source_pos;
    Vec3 source_forward; // {0,0,0} si no se conoce
    Cabin cabin;
    Listener listener;
};

// Única frontera con el juego. Un SDK nuevo o un cambio de versión se resuelve
// escribiendo otro adaptador; el resto del mod no conoce nativas ni direcciones.
class GameAdapter {
public:
    virtual ~GameAdapter() = default;
    // Hilo de script. need_source=false evita consultas que no se van a usar.
    virtual GameState poll(double now, const Handle& source, bool need_source) = 0;
    virtual void set_game_radio(bool on) = 0;
    // true si el juego aceptó el aviso nativo.
    virtual bool notice(std::string_view title, std::string_view body) = 0;
    // Bloquea durante este fotograma los controles que usa el menú.
    virtual void hold_menu_controls() = 0;
};

} // namespace va
