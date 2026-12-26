#include "ui/scene.h"
#include <cstdio>

namespace va {
namespace {
constexpr Color kGreen{255, 61, 220, 132}, kText{255, 240, 246, 243}, kDim{255, 158, 172, 166}, kTrack{255, 45, 56, 52};

struct Painter {
    Scene& s;
    float k; // píxeles por unidad de diseño (1080p)
    float fade;
    Color c(Color v) const { v.a = uint8_t(float(v.a) * fade); return v; }
    void rect(float x, float y, float w, float h, float r, Color col) { s.cmds.push_back({DrawCmd::Rect, x * k, y * k, w * k, h * k, r * k, c(col), {}, false, 0}); }
    void stroke(float x, float y, float w, float h, float r, Color col) { s.cmds.push_back({DrawCmd::Stroke, x * k, y * k, w * k, h * k, r * k, c(col), {}, false, 0}); }
    void tri(float x, float y, float w, float h, float dir, Color col) { s.cmds.push_back({DrawCmd::Triangle, x * k, y * k, w * k, h * k, dir, c(col), {}, false, 0}); }
    void text(float x, float y, float w, float size, Color col, std::string t, bool bold = false, int align = 0) {
        if (!t.empty()) s.cmds.push_back({DrawCmd::Text, x * k, y * k, w * k, size * 1.5f * k, size * k, c(col), std::move(t), bold, align});
    }
};

std::string mmss(double t) {
    char b[24];
    const int s = int(std::clamp(t, 0.0, 359999.0));
    std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}

void equalizer(Painter& p, float x, float y, float h, const View& v, double time) {
    for (int i = 0; i < 4; ++i) {
        const float phase = float(time) * (5.1f + float(i) * 1.7f) + float(i) * 1.9f;
        const float lv = !v.playing ? 0.18f : v.animations ? 0.35f + 0.65f * std::fabs(std::sin(phase)) : 0.4f + 0.2f * float(i % 3);
        p.rect(x + float(i) * 6, y + h * (1 - lv), 4, h * lv, 1.5f, v.playing ? kGreen : kDim);
    }
}

void progress(Painter& p, float x, float y, float w, const View& v) {
    if (v.duration <= 0) return;
    const float f = clamp01(float(v.position / v.duration));
    p.rect(x, y, w, 4, 2, kTrack);
    if (f > 0.005f) p.rect(x, y, std::max(4.0f, w * f), 4, 2, kGreen);
}

void transport(Painter& p, float cx, float cy, float u, bool on, bool playing) {
    const Color side = on ? kText : kDim, ink{255, 12, 17, 16};
    p.tri(cx - 80 * u, cy - 9 * u, 15 * u, 18 * u, -1, side);
    p.rect(cx - 84 * u, cy - 9 * u, 3 * u, 18 * u, 1, side);
    p.tri(cx + 65 * u, cy - 9 * u, 15 * u, 18 * u, 1, side);
    p.rect(cx + 81 * u, cy - 9 * u, 3 * u, 18 * u, 1, side);
    p.rect(cx - 23 * u, cy - 23 * u, 46 * u, 46 * u, 23 * u, kGreen);
    if (playing) {
        p.rect(cx - 8 * u, cy - 9 * u, 5 * u, 18 * u, 1.5f, ink);
        p.rect(cx + 3 * u, cy - 9 * u, 5 * u, 18 * u, 1.5f, ink);
    } else p.tri(cx - 6 * u, cy - 10 * u, 17 * u, 20 * u, 1, ink);
}

// Vice Music: ocupa justo la pantalla del móvil del personaje.
Scene phone_scene(const View& v, int gw, int gh, double time, float fade) {
    Scene s;
    s.w = std::clamp(int(v.rect[2] * float(gw)), std::min(200, gw), gw);
    s.h = std::clamp(int(v.rect[3] * float(gh)), std::min(310, gh), gh);
    s.x = std::clamp(int(v.rect[0] * float(gw)), 0, gw - s.w);
    s.y = std::clamp(int(v.rect[1] * float(gh)), 0, gh - s.h);
    const float k = std::min(float(s.w) / 300, float(s.h) / 474), W = float(s.w) / k, H = float(s.h) / k;
    Painter p{s, k, fade};
    p.rect(0, 0, W, H, 18, {248, 12, 17, 16});
    p.stroke(0.75f, 0.75f, W - 1.5f, H - 1.5f, 17, {70, 61, 220, 132});
    p.text(20, 10, W - 90, 13, kGreen, "Vice Music", true);
    equalizer(p, W - 44, 13, 13, v, time);

    const float side = std::min(W - 60, H - 306), cx = (W - side) / 2;
    if (v.cover) {
        s.cover = v.cover;
        s.cmds.push_back({DrawCmd::Image, cx * k, 36 * k, side * k, side * k, 10 * k, p.c({255, 0, 0, 0}), {}, false, 0});
    } else { // sin carátula: un disco
        const float m = side / 2, x = W / 2, y = 36 + m;
        p.rect(cx, 36, side, side, 10, {255, 24, 33, 30});
        p.stroke(x - m * 0.62f, y - m * 0.62f, m * 1.24f, m * 1.24f, m * 0.62f, kTrack);
        p.stroke(x - m * 0.42f, y - m * 0.42f, m * 0.84f, m * 0.84f, m * 0.42f, kTrack);
        p.rect(x - m * 0.2f, y - m * 0.2f, m * 0.4f, m * 0.4f, m * 0.2f, kGreen);
    }
    float y = 36 + side + 6;
    p.text(20, y, W - 40, 17, kText, v.title.empty() ? "Sin canción" : v.title, true, 1);
    p.text(20, y + 24, W - 40, 12, kDim, v.artist, false, 1);
    p.text(20, y + 41, W - 40, 11, kDim, v.album, false, 1);
    progress(p, 24, y + 62, W - 48, v);
    if (v.duration > 0) {
        p.text(24, y + 68, 70, 10, kDim, mmss(v.position));
        p.text(W - 94, y + 68, 70, 10, kDim, mmss(v.duration), false, 2);
    }
    if (v.selected == 0) p.rect(W / 2 - 80, y + 78, 160, 36, 10, {40, 61, 220, 132});
    transport(p, W / 2, y + 96, 0.7f, v.selected == 0, v.playing);
    y += 118;
    for (size_t i = 0; i < v.rows.size() && i < 4; ++i, y += 26) {
        const MenuRow& r = v.rows[i];
        const bool sel = v.selected == int(i) + 1;
        if (sel) p.rect(12, y, W - 24, 24, 8, {40, 61, 220, 132});
        p.text(22, y + 3, 110, 12, sel ? kText : kDim, r.label, sel);
        if (r.bar >= 0) {
            p.rect(W - 142, y + 10, 66, 4, 2, kTrack);
            if (r.bar > 0) p.rect(W - 142, y + 10, std::max(4.0f, 66 * clamp01(r.bar)), 4, 2, kGreen);
        }
        p.text(W - 166, y + 3, 144, 12, sel ? kText : kDim, r.value, sel, 2);
    }
    p.text(20, H - 34, W - 40, 10, kDim, v.link, false, 1);
    p.text(20, H - 20, W - 40, 10, kDim, v.hint, false, 1);
    return s;
}
} // namespace

Scene build_scene(const View& v, int gw, int gh, double time, float appear, float cursor) {
    Scene s;
    if (gw < 320 || gh < 240 || appear <= 0 || (!v.menu && !v.toast && !v.phone)) return s;
    if (v.phone) return phone_scene(v, gw, gh, time, appear);
    const float W = v.menu ? 420.0f : 380.0f, row_h = 38, list_y = 248;
    const float H = v.menu ? list_y + row_h * kVisibleRows + 52 : 92.0f; // altura fija: no salta al cambiar de página
    // En ventanas pequeñas o muy estrechas se reduce para que quepa siempre.
    const float k = std::min({float(gh) / 1080 * v.scale, float(gh) * 0.94f / H, float(gw) * 0.94f / W});
    s.w = int(std::ceil(W * k));
    s.h = int(std::ceil(H * k));
    const float ease = 1 - (1 - appear) * (1 - appear) * (1 - appear);
    const int margin = int(float(gw) * 0.03f);
    s.x = gw - s.w - margin + int((1 - ease) * 40 * k);
    s.y = v.menu ? (gh - s.h) / 2 : int(float(gh) * 0.05f);
    Painter p{s, k, ease};

    p.rect(0, 0, W, H, 16, {uint8_t(v.opacity * 255), 12, 17, 16});
    p.stroke(0.75f, 0.75f, W - 1.5f, H - 1.5f, 15, {70, 61, 220, 132});

    if (!v.menu) {
        equalizer(p, 22, 32, 28, v, time);
        p.text(62, 14, W - 84, 12, kGreen, v.station, true);
        p.text(62, 32, W - 84, 17, kText, v.title, true);
        p.text(62, 58, W - 84, 13, kDim, v.artist);
        return s;
    }

    equalizer(p, 24, 24, 18, v, time);
    p.text(56, 20, 220, 16, kGreen, v.station, true);
    const char* src = !v.active ? "Apagada" : v.source == Source::Spotify ? "Spotify" : "Música local";
    p.rect(W - 134, 20, 110, 24, 12, v.active ? Color{46, 61, 220, 132} : Color{255, 32, 40, 38});
    p.text(W - 134, 23, 110, 12, v.active ? kGreen : kDim, src, true, 1);

    p.text(24, 60, W - 48, 21, kText, v.title.empty() ? "Sin canción" : v.title, true);
    p.text(24, 92, W - 48, 14, kDim, v.artist);
    progress(p, 24, 124, W - 48, v);
    if (v.duration > 0) {
        p.text(24, 134, 80, 11, kDim, mmss(v.position));
        p.text(W - 104, 134, 80, 11, kDim, mmss(v.duration), false, 2);
    }

    // Transporte: anterior, reproducir/pausar, siguiente.
    transport(p, W / 2, 172, 1, v.tab == 0 && v.selected == 1, v.playing);

    if (!v.tabs.empty()) {
        const float tw = (W - 48) / float(v.tabs.size());
        for (size_t i = 0; i < v.tabs.size(); ++i) {
            const bool cur = int(i) == v.tab;
            const float x = 24 + tw * float(i);
            p.text(x, 210, tw, 13, cur ? kText : kDim, v.tabs[i], cur, 1);
            p.rect(x, 234, tw, 2, 1, cur ? kGreen : kTrack);
        }
    }

    const float n = float(v.rows.size());
    if (cursor < 0) cursor = float(v.selected);
    cursor = std::clamp(cursor, 0.0f, std::max(0.0f, n - 1));
    const float max_first = std::max(0.0f, n - kVisibleRows), first = std::clamp(cursor - float(kVisibleRows / 2), 0.0f, max_first);
    if (n > 0) {
        const float y = list_y + row_h * (cursor - first);
        p.rect(12, y, W - 24, row_h - 4, 9, {40, 61, 220, 132});
        p.rect(12, y + 8, 3, row_h - 20, 1.5f, kGreen);
    }
    for (size_t i = 0; i < v.rows.size(); ++i) {
        const float slot = float(i) - first;
        // Las filas que entran o salen al desplazarse se desvanecen en vez de recortarse.
        const float seen = std::min(1.0f, 1 - std::max(-slot, slot - float(kVisibleRows - 1)));
        if (seen <= 0) continue;
        Painter q{s, k, ease * seen};
        const auto& r = v.rows[i];
        const bool sel = int(i) == v.selected;
        const float y = list_y + row_h * std::clamp(slot, 0.0f, float(kVisibleRows - 1));
        const float ty = y + 6, lx = r.mark ? 40.0f : 26.0f;
        if (r.mark) q.rect(26, y + 14, 7, 7, 3.5f, kGreen);
        q.text(lx, ty, (r.value.empty() ? W - 40 : 236) - lx, 14, sel || r.mark ? kText : kDim, r.label, sel);
        const float right = W - (sel && r.arrows ? 46 : 28);
        if (sel && r.arrows) {
            q.tri(W - 36, y + 12, 7, 10, 1, kGreen);
            if (!r.value.empty()) q.tri(W - 182, y + 12, 7, 10, -1, kGreen);
        }
        if (r.bar >= 0) {
            q.rect(W - 170, y + 15, 66, 4, 2, kTrack);
            if (r.bar > 0) q.rect(W - 170, y + 15, std::max(4.0f, 66 * clamp01(r.bar)), 4, 2, kGreen);
        }
        q.text(right - 128, ty, 128, 14, sel ? kText : kDim, r.value, sel, 2);
    }
    if (max_first > 0) { // barra de desplazamiento
        const float h = row_h * kVisibleRows - 4, t = h * kVisibleRows / n;
        p.rect(W - 8, list_y + (h - t) * first / max_first, 3, t, 1.5f, kTrack);
    }
    p.rect(24, H - 44, W - 48, 1, 0, {255, 38, 48, 44});
    p.text(24, H - 34, W - 48, 12, kDim, v.hint.empty() ? "Cruceta: mover y cambiar. LB y RB: página" : v.hint);
    return s;
}

} // namespace va
