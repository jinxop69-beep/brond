#pragma once
#include "core/types.h"
#include <vector>

namespace va {

enum class Icon : uint8_t {
    None, Home, Search, Library, Note, Gear, Heart, HeartFull, List, Clock, Play, Pause, Next, Prev, Shuffle, Repeat, RepeatOne,
    Queue, Plus, Person, Disc, Chevron, Check, Trash, Pencil, Car, Headphones, Speaker, Phone, Refresh, Up, Down, Cross, Swim, Chat, Film, Shield, Erase, Space,
};
constexpr int kIcons = int(Icon::Space) + 1;

struct Row {
    std::string label, detail, value;
    Icon icon = Icon::None;
    float bar = -1;       // 0..1 dibuja una barra
    bool arrows = false;  // izquierda y derecha cambian el valor
    bool mark = false;    // la que suena o la que está en uso
    bool title = false;   // encabezado: no se puede elegir
    bool half = false;    // dos seguidas comparten línea
    bool heart = false;
    uint32_t tint = 0;    // distinto de 0: recuadro de color con la inicial, en lugar de icono
};

struct Button {
    Icon icon = Icon::None;
    bool on = false; // activado: aleatorio, repetir, favorita...
};

// Lo que enseña una pantalla. Se copia entera: la ventana no toca el estado del mod.
struct View {
    enum class Layout { List, Player, Keys };
    bool open = false;
    bool toast = false;
    bool docked = false;     // sobre la pantalla del móvil del personaje; si no, panel propio
    float rect[4] = {};      // pantalla del móvil: x, y, ancho y alto de 0 a 1
    float scale = 1, opacity = 0.96f;
    bool animations = true;

    Layout layout = Layout::List;
    uint32_t page = 0;       // cambia al ir a otra pantalla
    int slide = 0;           // desde dónde entra: 1 derecha, -1 izquierda
    std::string heading, sub, hint;
    bool can_back = false;
    int tab = 0;
    std::vector<Button> tabs;
    std::vector<std::string> tab_names;

    std::vector<Row> rows;   // solo las cercanas a la elegida
    int first = 0, total = 0, selected = 0; // first: posición de rows[0]
    bool list_focus = true;
    Cover head;              // cabecera de un álbum
    bool has_head = false;

    std::string text, prompt; // teclado
    int key = -1;            // tecla elegida; -1 si el foco está en la lista

    // Lo que suena.
    bool active = false, playing = false, ears = false;
    Source source = Source::Local;
    std::string station, title, artist, album, from;
    Cover cover;
    double position = 0, duration = 0;
    std::vector<Button> transport, actions;
    int focus = 1, column = 0; // en el reproductor: 0 barra, 1 transporte, 2 acciones, 3 volumen
    bool can_seek = false;
    float volume = -1;       // -1: no se controla desde aquí
};

// Teclado en pantalla: cuatro filas de diez teclas.
constexpr int kKeyColumns = 10, kKeyRows = 4;
inline constexpr char kKeys[] = "1234567890qwertyuiopasdfghjkl'zxcvbnm";
constexpr int kKeySpace = 37, kKeyErase = 38, kKeyDone = 39;

enum class Nav { None, Up, Down, Left, Right, Accept, Back, TabPrev, TabNext, Options, Play };

struct Input {
    bool menu = false, toggle = false, next = false, prev = false, ears = false, play = false; // flancos
    int volume = 0;      // 1 sube, -1 baja
    bool search = false, library = false; // abren Vice Music en esa sección
    Nav nav = Nav::None;
    char typed = 0; // letra, cifra o espacio del teclado; '\b' borra. Solo mientras hay un campo de texto
    bool quick = false;   // combinación del menú mantenida: encender o apagar sin abrir nada
    bool keyboard = false; // lo último que se ha usado es el teclado: los botones del mando quedan libres
    bool releasing = false; // menú ya cerrado, con un botón del mando aún pulsado
    bool gesture = false; // la combinación sigue pulsada: el juego no debe hacerle caso
};

} // namespace va
