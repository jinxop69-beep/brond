#include "ui/scene.h"
#include <cstdio>
using namespace va;
int main() {
    View v;
    v.menu = true; v.title = "T"; v.duration = 100; v.position = 40;
    v.rows.assign(9, {"Fila", "Valor", 0.5f, true});
    int bad = 0;
    for (auto [w, h] : {std::pair{1280, 720}, {1920, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}, {800, 600}, {400, 900}})
        for (float sc : {0.6f, 1.0f, 2.0f})
            for (bool menu : {true, false}) {
                v.scale = sc; v.menu = menu; v.toast = !menu;
                const Scene s = build_scene(v, w, h, 1, 1);
                if (s.w <= 0 || s.x < 0 || s.y < 0 || s.x + s.w > w || s.y + s.h > h) { ++bad; std::printf("fuera de pantalla %dx%d x%.1f\n", w, h, sc); }
                for (auto& c : s.cmds)
                    if (c.x < -1 || c.y < -1 || c.x + c.w > float(s.w) + 1 || c.y + c.h > float(s.h) + 8) { ++bad; std::printf("desborda %s\n", c.text.c_str()); }
            }
    v.menu = true; v.toast = false; v.scale = 1;
    const int a = build_scene(v, 1920, 1080, 1, 1).h, b = build_scene(v, 3840, 2160, 1, 1).h;
    if (std::abs(b - 2 * a) > 1) ++bad;
    v.menu = false;
    if (!build_scene(v, 1920, 1080, 1, 1).cmds.empty()) ++bad;
    std::printf("escena: %d fallos\n", bad);
    return bad != 0;
}
