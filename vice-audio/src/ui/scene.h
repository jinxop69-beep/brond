#pragma once
#include "core/view.h"

namespace va {

struct Color {
    uint8_t a, r, g, b;
    bool operator==(const Color&) const = default;
};

struct DrawCmd {
    // Clip limita lo que sigue; con ancho 0, deja de limitar.
    enum Kind { Rect, Stroke, Text, Image, Glyph, Clip } kind;
    float x = 0, y = 0, w = 0, h = 0; // píxeles
    float r = 0;                      // radio o tamaño del texto
    Color color{};
    std::string text;
    bool bold = false;
    int align = 0;   // 0 izquierda, 1 centro, 2 derecha; en Image, cuál
    Color to{};      // en Rect, segundo color de un degradado en diagonal; transparente del todo: sin degradado
    Icon icon = Icon::None;
    bool operator==(const DrawCmd&) const = default;
};

struct Scene {
    int x = 0, y = 0, w = 0, h = 0; // ventana, relativa al área cliente del juego
    std::vector<DrawCmd> cmds;
    Cover art[2];
    bool operator==(const Scene&) const = default; // si nada cambia, no se vuelve a pintar
};

struct Motion {
    double time = 0;   // mueve el ecualizador
    float appear = 1;  // entrada de la ventana, 0..1
    float page = 1;    // entrada de la pantalla, 0..1
    float cursor = -1; // fila resaltada, fraccionaria mientras se desliza; negativo: la seleccionada
};

// Función pura: misma entrada, misma imagen. Todo escala con la altura del juego.
Scene build_scene(const View& v, int game_w, int game_h, const Motion& m);

} // namespace va
