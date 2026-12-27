#pragma once
#include <algorithm>

namespace va {

// Una consulta que falla puede ser cosa de un momento o no existir en esa versión de VISE. Tras tres fallos seguidos
// descansa, cada vez más, y vuelve a probar: ni se insiste en cada fotograma ni se da por perdida para toda la partida.
struct Retry {
    int fails = 0;
    double at = 0;
    bool down() const { return fails >= 3; }
    bool resting(double now) const { return down() && now < at; }
    void ok() { fails = 0; }
    void fail(double now, double first = 5, double most = 60) {
        if (++fails >= 3) at = now + std::min(most, first * double(1 << std::min(fails - 3, 10)));
    }
};

} // namespace va
