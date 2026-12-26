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
} // namespace

Scene build_scene(const View& v, int gw, int gh, double time, float appear, float cursor) {
    Scene s;
    if (gw < 320 || gh < 240 || appear <= 0 || (!v.menu && !v.toast)) return s;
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
    const float cy = 172, cx = W / 2;
    const bool on = v.tab == 0 && v.selected == 1;
    const Color side = on ? kText : kDim;
    p.tri(cx - 80, cy - 9, 15, 18, -1, side);
    p.rect(cx - 84, cy - 9, 3, 18, 1, side);
    p.tri(cx + 65, cy - 9, 15, 18, 1, side);
    p.rect(cx + 81, cy - 9, 3, 18, 1, side);
    p.rect(cx - 23, cy - 23, 46, 46, 23, kGreen);
    if (v.playing) {
        p.rect(cx - 8, cy - 9, 5, 18, 1.5f, {255, 12, 17, 16});
        p.rect(cx + 3, cy - 9, 5, 18, 1.5f, {255, 12, 17, 16});
    } else p.tri(cx - 6, cy - 10, 17, 20, 1, {255, 12, 17, 16});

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
