#pragma once
#include "core/types.h"
#include <vector>

namespace va {

struct MenuRow {
    std::string label, value;
    float bar = -1;       // 0..1 dibuja una barra
    bool arrows = false;  // izquierda/derecha cambia el valor
    bool mark = false;    // punto verde: lista en uso
};

// Todo lo que la interfaz necesita. Se copia entera: la ventana no toca el estado del mod.
struct View {
    bool menu = false;
    bool toast = false;
    bool phone = false;      // pantalla de Vice Music sobre el móvil
    float rect[4] = {};      // pantalla del móvil: x, y, ancho y alto de 0 a 1
    std::string album, link; // link: estado de la fuente
    Cover cover;
    bool active = false, playing = false;
    Source source = Source::Local;
    std::string station, title, artist, hint;
    double position = 0, duration = 0;
    std::vector<MenuRow> rows;
    int selected = 0;
    std::vector<std::string> tabs;
    int tab = 0;
    float scale = 1, opacity = 0.86f;
    bool animations = true;
};

enum class Nav { None, Up, Down, Left, Right, Accept, Back, TabPrev, TabNext };

struct Input {
    bool menu = false, toggle = false, next = false, prev = false, ears = false; // flancos
    Nav nav = Nav::None;
};

} // namespace va
