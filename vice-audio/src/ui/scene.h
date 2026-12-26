#pragma once
#include "core/view.h"

namespace va {

struct Color { uint8_t a, r, g, b; };

struct DrawCmd {
    enum Kind { Rect, Stroke, Triangle, Text } kind;
    float x = 0, y = 0, w = 0, h = 0; // píxeles; en Triangle, la caja que lo contiene
    float r = 0;                      // radio, grosor del texto (px) o sentido del triángulo (+1/-1)
    Color color{};
    std::string text;
    bool bold = false;
    int align = 0; // 0 izquierda, 1 centro, 2 derecha
};

struct Scene {
    int x = 0, y = 0, w = 0, h = 0; // ventana, relativa al área cliente del juego
    std::vector<DrawCmd> cmds;
};

// Función pura: misma entrada, misma imagen. Todo escala con la altura del juego.
// time mueve el ecualizador; appear 0..1 es la animación de entrada.
Scene build_scene(const View& v, int game_w, int game_h, double time, float appear);

} // namespace va
