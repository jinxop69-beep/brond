#include "ui/icons.h"
#include "ui/scene.h"
#include <array>
#include <cstdio>
using namespace va;
static int bad = 0;
static void fail(const char* what, const std::string& extra = "") { ++bad; std::printf("%s %s\n", what, extra.c_str()); }

static Row row(std::string l, std::string v = "", std::string d = "", uint32_t tint = 0) { Row r; r.label = std::move(l); r.value = std::move(v); r.detail = std::move(d); r.tint = tint; return r; }
static void check(const View& v, int w, int h, const Motion& m = {}) {
    const Scene s = build_scene(v, w, h, m);
    if (s.w < 40 || s.h < 8 || s.x < 0 || s.y < 0 || s.x + s.w > w || s.y + s.h > h) fail("ventana fuera de pantalla", std::to_string(w) + "x" + std::to_string(h));
    float top = 0, bottom = float(s.h);
    bool clip = false;
    for (auto& c : s.cmds) {
        if (c.kind == DrawCmd::Clip) { clip = c.w > 0; top = c.y; bottom = clip ? c.y + c.h : float(s.h); if (!clip) top = 0; continue; }
        const float slack = m.page < 1 ? float(s.w) * 0.1f : 1; // al entrar, la pantalla se desliza
        if (c.x < -slack || c.w < 0 || c.h < 0 || c.x + c.w > float(s.w) + slack || (clip ? c.y + c.h < top - 60 * float(s.w) / 300 || c.y > bottom + 60 * float(s.w) / 300 : c.y < -1 || c.y + c.h > float(s.h) + 6)) fail("desborda", c.text + " " + std::to_string(int(c.kind)));
        if (!std::isfinite(c.x + c.y + c.w + c.h + c.r)) fail("no es un número");
    }
    if (clip) fail("recorte sin cerrar");
}

int main() {
    for (int i = 0; i < kIcons; ++i) { // los iconos están bien escritos y caben en su rejilla
        const IconArt a = icon_art(Icon(i));
        if (i && !*a.fill && !*a.line) fail("icono vacío", std::to_string(i));
        for (const char* p : {a.fill, a.line})
            if (!each_step(p, [&](char op, const float* v) {
                    const int n = op == 'C' ? 6 : op == 'Z' ? 0 : 2;
                    for (int k = 0; k < n; ++k) if (v[k] < 1 || v[k] > 23) fail("icono fuera de la rejilla", std::to_string(i));
                    if (op == 'O' && (v[2] <= 0 || v[0] - v[2] < 1 || v[0] + v[2] > 23 || v[1] - v[2] < 1 || v[1] + v[2] > 23)) fail("círculo fuera de la rejilla", std::to_string(i));
                })) fail("icono mal escrito", std::to_string(i));
    }
    if (std::string(kKeys).size() != size_t(kKeySpace)) fail("teclado");

    View base;
    base.open = true; base.title = "Un título larguísimo que no cabe de ninguna manera"; base.artist = "Artista"; base.album = "Álbum"; base.heading = "Canciones"; base.sub = "40 canciones"; base.hint = "Ayuda";
    base.duration = 100; base.position = 40; base.can_seek = base.can_back = true; base.volume = 0.5f;
    base.tabs.assign(5, {Icon::Home, false}); base.tab_names.assign(5, "Biblioteca");
    base.transport = {{Icon::Shuffle, true}, {Icon::Prev}, {Icon::Play}, {Icon::Next}, {Icon::Repeat}};
    base.actions = {{Icon::Heart}, {Icon::Plus}, {Icon::Queue}, {Icon::List}};
    for (int i = 0; i < 40; ++i) {
        Row r = row("fila" + std::to_string(i), i % 3 ? "Un valor bastante largo" : "", i % 2 ? "Detalle" : "", i % 4 ? 0 : 7u);
        r.half = i == 1 || i == 2 || i == 3; r.title = i == 5; r.arrows = i % 3; r.heart = i % 5 == 0; r.icon = Icon::Car;
        if (i % 7 == 1) r.bar = 0.5f;
        base.rows.push_back(r);
    }
    base.total = 40;
    const Cover pic = std::make_shared<const std::vector<uint8_t>>(1);
    std::vector<View> views(6, base);
    views[1].layout = View::Layout::Player; views[1].cover = pic;
    views[2].layout = View::Layout::Keys; views[2].key = kKeyDone; views[2].text = "oceano";
    views[3].has_head = true; views[3].head = pic; views[3].cover = pic;
    views[4].rows.clear(); views[4].total = 0; views[4].prompt = "Nada"; views[4].title.clear();
    views[5].layout = View::Layout::Player; views[5].transport = {{Icon::Pause}}; views[5].actions.clear(); views[5].volume = -1; views[5].duration = 0; views[5].title.clear();
    for (View v : views) {
        for (auto [w, h] : {std::pair{1280, 720}, {1920, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}, {800, 600}, {400, 900}, {320, 240}})
            for (float sc : {0.6f, 1.0f, 2.0f}) for (int focus = 0; focus < 4; ++focus) for (float page : {0.0f, 0.4f, 1.0f}) for (float in : {0.3f, 1.0f}) {
                v.scale = sc; v.focus = focus; v.docked = false; v.slide = focus % 2 ? 1 : -1;
                check(v, w, h, {1, in, page});
            }
        // Sobre el móvil: sea cual sea el rectángulo que diga VISE, se queda dentro de la pantalla.
        v.docked = true;
        for (auto [w, h] : {std::pair{1280, 720}, {1920, 1080}, {2560, 1440}, {3440, 1440}, {5120, 1440}, {640, 480}, {320, 240}})
            for (auto q : {std::array{0.775f, 0.445f, 0.175f, 0.485f}, {0.0f, 0.0f, 1.0f, 1.0f}, {0.95f, 0.95f, 0.03f, 0.06f}, {0.4f, 0.1f, 0.5f, 0.2f}, {1.0f, 1.0f, 1.0f, 1.0f}}) {
                std::copy(q.begin(), q.end(), v.rect);
                check(v, w, h);
            }
        const Scene s = build_scene(v, 2560, 1440, {});
        int images[2] = {};
        for (auto& c : s.cmds) if (c.kind == DrawCmd::Image) ++images[c.align];
        if (images[0] != (v.cover != nullptr) || images[1] != v.has_head || (s.art[0] != nullptr) != (v.cover != nullptr)) fail("carátulas");
    }
    // Desplazamiento: cualquier cursor, también entre dos filas, deja visible la fila elegida; y con solo una ventana de filas, igual.
    for (int first : {0, 12}) for (float c = float(first); c <= 39; c += 0.25f) {
        View v = base;
        v.rows.erase(v.rows.begin(), v.rows.begin() + first);
        v.first = first; v.selected = int(c);
        const Scene s = build_scene(v, 2560, 1440, {1, 1, 1, c});
        float top = 0, bottom = 0;
        int shown = 0; bool sel = false;
        for (auto& d : s.cmds) {
            if (d.kind == DrawCmd::Clip && d.w > 0) { top = d.y; bottom = d.y + d.h; }
            if (d.text.rfind("fila", 0) != 0) continue;
            ++shown;
            sel |= d.text == "fila" + std::to_string(int(c)) && d.y >= top - 1 && d.y + d.h <= bottom + 6;
        }
        if (!sel || shown > 14) fail("desplazamiento", std::to_string(c) + ": " + std::to_string(shown));
        check(v, 2560, 1440, {1, 1, 1, c});
    }
    if (!(build_scene(base, 1920, 1080, {1}) == build_scene(base, 1920, 1080, {1}))) fail("no es determinista");
    const int a = build_scene(base, 1920, 1080, {}).h, b = build_scene(base, 3840, 2160, {}).h;
    if (std::abs(b - 2 * a) > 1) fail("escala");
    View t = base;
    t.open = false; t.toast = true;
    for (auto [w, h] : {std::pair{1280, 720}, {2560, 1440}, {400, 900}, {320, 240}}) check(t, w, h);
    t.toast = false;
    if (!build_scene(t, 1920, 1080, {}).cmds.empty()) fail("dibuja en reposo");
    std::printf("escena: %d fallos\n", bad);
    return bad != 0;
}
