#include "ui/scene.h"
#include <array>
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
    // Desplazamiento: cualquier cursor, también entre dos filas, deja todo dentro y la fila elegida visible.
    v.menu = true; v.toast = false; v.scale = 1; v.tabs = {"a", "b", "c"};
    v.rows.clear();
    for (int i = 0; i < 40; ++i) v.rows.push_back({"fila" + std::to_string(i), "v", -1, true});
    for (float c = 0; c <= 39; c += 0.25f) {
        v.selected = int(c);
        const Scene s = build_scene(v, 2560, 1440, 1, 1, c);
        int shown = 0; bool sel = false;
        for (auto& d : s.cmds) {
            if (d.text.rfind("fila", 0) == 0) { ++shown; sel |= d.text == "fila" + std::to_string(int(c)); }
            if (d.x < -1 || d.y < -1 || d.x + d.w > float(s.w) + 1 || d.y + d.h > float(s.h) + 8) ++bad;
        }
        if (!sel || shown > kVisibleRows + 1) { ++bad; std::printf("desplazamiento %.2f: %d filas\n", c, shown); }
    }
    if (!(build_scene(v, 1920, 1080, 1, 1) == build_scene(v, 1920, 1080, 1, 1))) ++bad;
    v.rows.clear(); build_scene(v, 1920, 1080, 1, 1);
    v.rows.assign(6, {"Fila", "Valor", 0.5f, true});
    const int a = build_scene(v, 1920, 1080, 1, 1).h, b = build_scene(v, 3840, 2160, 1, 1).h;
    if (std::abs(b - 2 * a) > 1) ++bad;
    // Vice Music: sea cual sea el rectángulo que diga VISE, se queda dentro de la pantalla y se puede leer.
    v.menu = false; v.phone = true; v.title = v.artist = v.album = v.link = v.hint = "texto"; v.rows.assign(4, {"Fila", "Valor", 0.5f, true});
    for (auto [w, h] : {std::pair{1280, 720}, {1920, 1080}, {2560, 1440}, {3440, 1440}, {5120, 1440}, {640, 480}, {320, 240}})
        for (auto q : {std::array{0.775f, 0.445f, 0.175f, 0.485f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.95f, 0.95f, 0.03f, 0.06f}, {0.4f, 0.1f, 0.5f, 0.2f}, {1.0f, 1.0f, 1.0f, 1.0f}})
            for (bool art : {false, true}) {
                std::copy(q.begin(), q.end(), v.rect);
                v.cover = art ? std::make_shared<const std::vector<uint8_t>>(1) : nullptr;
                const Scene s = build_scene(v, w, h, 1, 1);
                if (s.w < 150 || s.h < 150 || s.x < 0 || s.y < 0 || s.x + s.w > w || s.y + s.h > h) { ++bad; std::printf("movil fuera %dx%d\n", w, h); }
                int images = 0;
                for (auto& c : s.cmds) {
                    images += c.kind == DrawCmd::Image;
                    if (c.x < -1 || c.y < -1 || c.w < 0 || c.h < 0 || c.x + c.w > float(s.w) + 1 || c.y + c.h > float(s.h) + 4) { ++bad; std::printf("movil desborda %s\n", c.text.c_str()); }
                }
                if (images != art || (s.cover != nullptr) != art) ++bad;
            }
    v.phone = false;
    if (!build_scene(v, 1920, 1080, 1, 1).cmds.empty()) ++bad;
    std::printf("escena: %d fallos\n", bad);
    return bad != 0;
}
