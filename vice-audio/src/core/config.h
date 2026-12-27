#pragma once
#include "core/types.h"
#include <array>
#include <filesystem>
#include <string_view>

namespace va {

// Botones del mando que se pueden combinar en un atajo.
struct Pad {
    enum : uint32_t { Up = 1, Down = 2, Left = 4, Right = 8, A = 16, B = 32, LB = 64, RB = 128, X = 256, Y = 512 };
};

struct Config {
    // [radio]
    std::string station_name = "Vice Music";
    bool active = false; // la emisora estaba encendida al salir
    Source source = Source::Local;
    float volume = 0.8f;
    bool shuffle = true;
    Repeat repeat = Repeat::List;
    int crossfade_ms = 900;
    std::string music_dir; // vacío: <datos>/music
    ExitMode exit_mode = ExitMode::World;
    bool spotify_enabled = true;
    // Spotify: su volumen dentro del juego, sobre el que tenga en Windows, y si suena situado en el mundo.
    float spotify_volume = 1;
    bool spotify_world = true;
    std::string playlist; // vacío: toda la música. Nombre de lista, "artista:..." o "album:..."
    MissionMode missions = MissionMode::Auto;
    Output output = Output::Auto;
    bool per_car = true;        // cada vehículo recuerda lo suyo y los demás conservan su radio; false: Vice Audio en todos
    std::vector<CarNote> cars;  // [vehicles], por personaje y modelo
    // Emisora original que enciende Vice Audio al sintonizarla en la rueda, solo si no está la propia. 0 = ninguna. No la modifica.
    uint32_t wheel_carrier = 0;
    bool phones_radio = true; // encender a pie la radio del juego, la de los auriculares, pone Vice Audio
    // Emisora propia en la rueda. Auto: al final, sin quitar ninguna, y si no se puede, VISE la pone en el sitio de WKTT hasta reiniciar.
    enum class OwnStation { Auto, Add, Replace, Off };
    OwnStation own_station = OwnStation::Auto;
    bool wheel_spotify = true; // elegirla en la rueda pone Spotify; false: lo último que sonaba

    // [situations], en el orden de Moment
    std::array<Rule, kMoments> rules{Rule::Mute, Rule::Duck, Rule::Duck, Rule::Mute, Rule::Keep, Rule::Mute, Rule::Mute, Rule::Mute, Rule::Keep};
    float duck_level = 0.3f;
    bool duck_new = false; // al leer: el archivo es anterior a 0.6.3 y se le ha puesto "Baja" en conversaciones y llamadas
    Rule rule(Moment m) const { return rules[size_t(m)]; }
    Rule& rule(Moment m) { return rules[size_t(m)]; }

    // [spatial]
    bool spatial = true;
    bool use_doors_windows = true;
    float min_distance = 3.0f;
    float max_distance = 45.0f;
    float closed_gain = 0.38f;
    float open_gain = 0.85f;
    float closed_cutoff_hz = 480.0f;
    float open_cutoff_hz = 9000.0f;
    bool cabin_sound = true; // dentro del coche, ventanillas, puertas y techo abiertos quitan graves
    bool room_echo = true;   // en un garaje, el coche resuena

    // [ui]
    bool ui_window = true;
    bool native_notices = true;
    float ui_scale = 1.0f;
    float ui_opacity = 0.86f;
    bool ui_animations = true;
    bool ui_popups = true; // avisos en la ventana propia cuando el juego no los enseña; false: la ventana solo sale al abrir el menú
    // Experimental: icono de Vice Music en el móvil. VISE escribe en la memoria del guion del móvil para ponerlo.
    bool phone_app = true;
    bool phone_native = false; // experimental: el icono abre un reproductor de texto en la pantalla Ajustes del móvil
    float ui_auto_hide = 12; // segundos sin tocar nada; 0 = no se cierra solo

    // [interop] otros mods, dentro del propio juego
    bool interop_share = true;   // pueden ver qué suena
    bool interop_control = true; // y pedir cosas: pausar, bajarla, mostrar ellos la interfaz

    // [input] códigos de tecla virtual de Windows; 0 = sin asignar
    int key_menu = 0x75;   // F6
    int key_toggle = 0x72; // F3
    int key_next = 0;
    int key_prev = 0;
    int key_ears = 0; // ponerse o quitarse los auriculares a mano
    int key_play = 0, key_volume_up = 0, key_volume_down = 0, key_search = 0, key_library = 0;
    bool pad_enabled = true;
    uint32_t pad_menu = Pad::LB | Pad::Down;
    bool pad_quick = true;      // mantener pad_menu enciende o apaga la emisora
    bool pad_shortcuts = false; // los siguientes; 0 = sin asignar
    uint32_t pad_next = Pad::LB | Pad::Right, pad_prev = Pad::LB | Pad::Left, pad_toggle = Pad::LB | Pad::Up;
    uint32_t pad_play = 0, pad_volume_up = 0, pad_volume_down = 0, pad_ears = 0;

    // Deja todos los valores dentro de rangos seguros.
    void clamp();
    static Config parse(std::string_view ini);
    std::string serialize() const;
    // false si el archivo no existe o no se puede leer (out queda por defecto).
    static bool load(const std::filesystem::path& file, Config& out);
    // Escritura atómica: temporal + rename.
    bool save(const std::filesystem::path& file) const;
};

int parse_key(std::string_view s);
std::string key_name(int vk);
int64_t parse_pad(std::string_view s); // "LB+Right"; -1 si no se entiende
std::string pad_name(uint32_t buttons);
// El atajo que se acaba de completar, por su posición en la lista, o -1. Gana el que use más botones.
// Toque o pulsación mantenida de una misma combinación.
struct TapHold {
    enum Result { None, Tap, Hold };
    static constexpr double kHold = 0.5;
    double since = -1;
    bool done = true;
    Result step(bool start, bool held, double now) {
        if (start) { since = now; done = false; }
        if (done) return None;
        if (!held) { done = true; return Tap; }
        if (now - since < kHold) return None;
        done = true;
        return Hold;
    }
    void cancel() { done = true; }
};
int pad_chord(uint32_t held, uint32_t pressed, const uint32_t* chords, int count);

} // namespace va
