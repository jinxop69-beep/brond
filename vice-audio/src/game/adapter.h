#pragma once
#include "core/acoustics.h"
#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace va {

enum class Wheel { Unavailable, Tuned, NotTuned };
enum class Tile { None, Asked, Shown, Refused }; // icono de Vice Music en el móvil: pedido, visto en su pantalla o rechazado
// Reproductor en una pantalla del propio móvil (experimental, apagado de fábrica).
struct PhoneScreen {
    int rows = 0;       // 0: no se puede o no se ha pedido; 2: dos filas fijas; 3: además, una que cambia
    bool up = false;    // el foco está en nuestro icono: la pantalla es nuestra
    bool live = false;  // la tercera fila enseña nuestro texto
    bool refused = false; // pedida, y VISE o el juego no la admiten
    std::array<int, 3> pressed{}; // pulsaciones de cada fila desde la última consulta
};
struct PhoneWords { std::array<std::string, 3> row; };

enum class Block { None, Loading, Switch, Cutscene };

// Lo que hace falta saber ahora: el resto no se le pregunta al juego.
struct Demand {
    bool source = false; // posición y carrocería del coche emisor
    bool foot = false;   // radio del juego y actividad fuera del coche
    bool ears = false;   // vestuario
    bool cabin = false;  // carrocería del coche en el que va
    bool car = false;      // qué vehículo es: modelo y si es robado
    bool score = false;    // música de la misión
    bool stations = false; // lista de emisoras del juego
    bool talk = false, call = false, combat = false, engine = false; // situaciones que cambian algo con los ajustes actuales
};

struct GameState {
    bool ready = false;   // hay jugador y los datos son fiables
    bool blocked = false; // cinemática, carga, cambio de personaje o pantalla en negro
    Block why = Block::None;
    bool in_vehicle = false; // en un vehículo con radio: una bicicleta cuenta como ir a pie
    Handle vehicle;       // vehículo ocupado
    uint64_t vehicle_model = 0;  // 0 desconocido
    int stolen = -1;             // -1 desconocido
    bool score = false;          // en una misión suena música del guion
    bool vehicle_has_radio = true;
    bool game_radio_on = false;  // la del coche o, a pie, la que se oye por los auriculares
    Wheel wheel = Wheel::Unavailable;
    uint32_t station = 0;        // emisora original sintonizada; 0 si está apagada o no se sabe
    uint32_t dial = 0;           // la elegida en la rueda, aunque el juego diga que la radio está apagada; 0 desconocida
    bool scripted_radio = false; // el guion controla la radio del coche
    int mission = -1;            // 1 en misión, 0 fuera, -1 desconocido
    int worn = -1;               // auriculares puestos según el vestuario; -1 desconocido
    uint32_t character = 0;      // 0 desconocido
    bool swimming = false, activity = false;
    bool underwater = false;
    bool talking = false, calling = false, combat = false, engine_off = false;
    bool walls = false;          // el personaje está dentro de un edificio y el coche emisor no
    bool room = false;           // los dos en el mismo interior
    bool ears = false;           // lo decide App con EarsTracker
    bool phone_ui = true;        // VISE sabe usar el móvil del personaje en esta versión de LMB
    bool phone_open = false;
    Tile tile = Tile::None;
    float phone_rect[4] = {};    // de 0 a 1
    PhoneScreen native;
    bool app_launch = false;     // acaba de pulsar el icono de Vice Music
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
    // Hilo de script.
    virtual GameState poll(double now, const Handle& source, const Demand& need) = 0;
    virtual void set_game_radio(bool on) = 0;
    // true si el juego aceptó el aviso nativo.
    virtual bool notice(std::string_view title, std::string_view body) = 0;
    // Retiene durante este fotograma lo que usa el menú y nada más: andar, conducir, la cámara, apuntar y disparar
    // siguen. pad: también las acciones de los botones del mando con los que se navega. typing: las teclas de
    // andar y conducir son letras.
    virtual void hold_menu_controls(bool pad, bool typing) = 0;
    // Emisoras originales de la rueda, en el orden del juego. Vacía si no se ha pedido o no se puede leer.
    virtual const std::vector<uint32_t>& stations() const { static const std::vector<uint32_t> none; return none; }
    virtual void hold_gesture_controls() {} // ruedas y móvil, mientras dura la combinación del mando
    virtual void phone_icon(bool) {}  // poner o quitar el icono de Vice Music
    virtual void phone_native(bool) {} // que el icono abra la pantalla del propio móvil; false lo devuelve todo ya
    virtual void phone_words(const PhoneWords&) {}
    virtual void phone_claim(bool) {} // la pantalla del móvil la ocupa Vice Music
};

} // namespace va
