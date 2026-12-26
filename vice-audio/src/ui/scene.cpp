#include "ui/scene.h"
#include <cstdio>

namespace va {
namespace {
// Tinta y atardecer: fondo azul muy oscuro, coral para lo que se elige y turquesa para lo que suena.
constexpr Color kInk{255, 14, 19, 31}, kInk2{255, 24, 32, 52}, kCard{255, 32, 42, 66}, kLine{255, 46, 59, 88};
constexpr Color kAccent{255, 255, 138, 76}, kAccent2{255, 255, 92, 122}, kLive{255, 82, 214, 214}, kText{255, 244, 242, 238}, kDim{255, 152, 164, 188};
constexpr Color kGlow{52, 255, 138, 76}, kNone4{0, 0, 0, 0};

Color with(Color c, float a) { c.a = uint8_t(float(c.a) * clamp01(a)); return c; }

struct Painter {
    Scene& s;
    float k;        // píxeles por unidad de diseño
    float fade;
    float dx = 0;   // desplazamiento de la pantalla que entra
    Color c(Color v) const { return with(v, fade); }
    DrawCmd& add(DrawCmd::Kind kind, float x, float y, float w, float h, float r, Color col) {
        DrawCmd d{};
        d.kind = kind;
        d.x = (x + dx) * k; d.y = y * k; d.w = w * k; d.h = h * k; d.r = r * k;
        d.color = c(col);
        s.cmds.push_back(std::move(d));
        return s.cmds.back();
    }
    void rect(float x, float y, float w, float h, float r, Color col, Color to = kNone4) { add(DrawCmd::Rect, x, y, w, h, r, col).to = c(to); }
    void stroke(float x, float y, float w, float h, float r, Color col) { add(DrawCmd::Stroke, x, y, w, h, r, col); }
    void text(float x, float y, float w, float size, Color col, std::string t, bool bold = false, int align = 0) {
        if (t.empty() || w < 4) return;
        DrawCmd& d = add(DrawCmd::Text, x, y, w, size * 1.5f, size, col);
        d.text = std::move(t);
        d.bold = bold;
        d.align = align;
    }
    void icon(Icon i, float x, float y, float size, Color col) { if (i != Icon::None) add(DrawCmd::Glyph, x, y, size, size, 0, col).icon = i; }
    void clip(float x, float y, float w, float h) { add(DrawCmd::Clip, x, y, w, h, 0, {}); }
    void unclip() { add(DrawCmd::Clip, 0, 0, 0, 0, 0, {}); }
};

std::string mmss(double t) {
    char b[24];
    const int s = int(std::clamp(t, 0.0, 359999.0));
    std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}

std::string initial(const std::string& s) { // el primer carácter, en mayúscula si es ASCII
    if (s.empty()) return "";
    size_t n = 1;
    while (n < s.size() && (uint8_t(s[n]) & 0xC0) == 0x80) ++n;
    std::string c = s.substr(0, n);
    if (c[0] >= 'a' && c[0] <= 'z') c[0] = char(c[0] - 32);
    return c;
}

float rough_width(const std::string& s, float size) { // para que rótulo y valor no se pisen
    int n = 0;
    for (char c : s) n += (uint8_t(c) & 0xC0) != 0x80;
    return float(n) * size * 0.6f + 12; // GDI+ deja aire a los dos lados
}

void equalizer(Painter& p, float x, float y, float h, const View& v, double time) {
    for (int i = 0; i < 4; ++i) {
        const float phase = float(time) * (4.1f + float(i) * 1.3f) + float(i) * 1.9f;
        const float lv = !v.playing ? 0.18f : v.animations ? 0.3f + 0.7f * std::fabs(std::sin(phase)) : 0.4f + 0.2f * float(i % 3);
        p.rect(x + float(i) * 4.4f, y + h * (1 - lv), 2.8f, h * lv, 1.4f, v.playing ? kLive : kDim);
    }
}

void tile(Painter& p, float x, float y, float side, uint32_t tint, const std::string& name) { // sin disco: color fijo e inicial
    static constexpr Color a[] = {{255, 255, 138, 76}, {255, 82, 186, 214}, {255, 178, 120, 235}, {255, 240, 96, 130}, {255, 92, 190, 150}, {255, 226, 176, 80}};
    static constexpr Color b[] = {{255, 190, 62, 92}, {255, 46, 84, 160}, {255, 92, 62, 168}, {255, 134, 48, 128}, {255, 38, 96, 112}, {255, 176, 88, 62}};
    p.rect(x, y, side, side, side * 0.2f, a[tint % 6], b[(tint / 6) % 6]);
    p.text(x, y + side * 0.18f, side, side * 0.42f, kText, initial(name), true, 1);
}

void art(Painter& p, int which, const Cover& c, float x, float y, float side, const View& v, const std::string& name) {
    if (c) {
        p.s.art[which] = c;
        p.add(DrawCmd::Image, x, y, side, side, side * 0.06f, {255, 32, 42, 66}).align = which;
        return;
    }
    p.rect(x, y, side, side, side * 0.06f, kCard, kInk2);
    const float cx = x + side / 2, cy = y + side / 2;
    for (float r : {0.40f, 0.31f, 0.22f}) p.stroke(cx - side * r, cy - side * r, side * r * 2, side * r * 2, side * r, kLine);
    p.rect(cx - side * 0.12f, cy - side * 0.12f, side * 0.24f, side * 0.24f, side * 0.12f, kAccent, kAccent2);
    p.text(cx - side * 0.12f, cy - side * 0.085f, side * 0.24f, side * 0.115f, kInk, initial(name.empty() ? v.title : name), true, 1);
}

float height_of(const Row& r) { return r.title ? 26.0f : r.half ? 46.0f : !r.detail.empty() || r.tint ? 44.0f : 36.0f; }

struct Box { float x, y, w, h; };

void draw_row(Painter& p, const Row& r, const Box& b, bool sel) {
    const Color strong = sel || r.mark ? kText : with(kText, 0.86f);
    if (r.title) { p.text(b.x + 4, b.y + 6, b.w - 8, 11, kDim, r.label, true); return; }
    if (r.half) {
        p.rect(b.x, b.y, b.w, b.h - 6, 10, kCard);
        p.icon(r.icon, b.x + 9, b.y + 11, 18, kAccent);
        const float ty = r.detail.empty() ? b.y + 11 : b.y + 5;
        p.text(b.x + 33, ty, b.w - 38, 12, strong, r.label, true);
        p.text(b.x + 33, b.y + 21, b.w - 38, 10, kDim, r.detail);
        return;
    }
    const bool two = height_of(r) > 40;
    const float mid = b.y + (b.h - 2) / 2;
    float x = b.x + 8;
    if (r.tint) { tile(p, x, mid - 16, 32, r.tint, r.label); x += 42; }
    else if (r.icon != Icon::None) { p.icon(r.icon, x + (two ? 7.0f : 0), mid - 9, 18, sel ? kAccent : kDim); x += two ? 42.0f : 28.0f; }
    float right = b.x + b.w - 8;
    if (r.arrows) {
        if (sel) p.text(right - 8, mid - 10, 10, 13, kAccent, "›", true);
        right -= 11;
    }
    if (r.heart) { p.icon(Icon::HeartFull, right - 13, mid - 6.5f, 13, kAccent2); right -= 19; }
    const float vw = r.value.empty() ? 0 : std::min(rough_width(r.value, 12), (right - x) * 0.62f);
    if (vw > 0) p.text(right - vw, mid - 9, vw + 2, 12, sel ? kAccent : kDim, r.value, sel, 2);
    right -= vw;
    if (r.arrows && sel) { p.text(right - 9, mid - 10, 10, 13, kAccent, "‹", true); }
    if (r.arrows) right -= 12;
    if (r.bar >= 0) {
        const float bw = std::min(56.0f, (right - x) * 0.4f);
        p.rect(right - bw, mid - 1.5f, bw, 3, 1.5f, kLine);
        if (r.bar > 0) p.rect(right - bw, mid - 1.5f, std::max(3.0f, bw * clamp01(r.bar)), 3, 1.5f, kAccent);
        right -= bw + 6;
    }
    if (two) {
        p.text(x, r.detail.empty() ? mid - 9 : mid - 17, right - x - 4, 13, r.mark ? kLive : strong, r.label, sel || r.mark);
        p.text(x, mid + 1, right - x - 4, 11, kDim, r.detail);
    } else p.text(x, mid - 9, right - x - 4, 13, r.mark ? kLive : strong, r.label, sel);
}

void list(Painter& p, const View& v, float W, float top, float bottom, float cursor) {
    if (v.rows.empty()) {
        if (v.layout == View::Layout::List) p.text(24, (top + bottom) / 2 - 10, W - 48, 12, kDim, v.prompt, false, 1);
        return;
    }
    const float x0 = 12, w = W - 24, view = bottom - top;
    std::vector<Box> at(v.rows.size());
    float y = 0;
    for (size_t i = 0; i < v.rows.size(); ++i) {
        const Row& r = v.rows[i];
        const float h = height_of(r);
        at[i] = {x0, y, w, h};
        if (r.half) {
            const float hw = (w - 6) / 2;
            at[i].w = hw;
            if (i + 1 < v.rows.size() && v.rows[i + 1].half) { at[i + 1] = {x0 + hw + 6, y, hw, h}; ++i; }
        }
        y += h;
    }
    const float n = float(v.rows.size());
    const float c = std::clamp((cursor < 0 ? float(v.selected) : cursor) - float(v.first), 0.0f, n - 1);
    const size_t a = size_t(c), z = std::min(a + 1, v.rows.size() - 1);
    const float f = c - float(a);
    const Box hl{lerp(at[a].x, at[z].x, f), lerp(at[a].y, at[z].y, f), lerp(at[a].w, at[z].w, f), lerp(at[a].h, at[z].h, f)};
    float scroll = hl.y + hl.h / 2 - view / 2;
    const bool ends = v.first + int(v.rows.size()) >= v.total;
    if (ends) scroll = std::min(scroll, y - view);
    if (v.first == 0) scroll = std::max(scroll, 0.0f);
    p.clip(0, top, W, view);
    if (v.list_focus) p.rect(hl.x, top + hl.y - scroll, hl.w, hl.h - (hl.h > 45 ? 6.0f : 2.0f), 10, kGlow);
    for (size_t i = 0; i < v.rows.size(); ++i) {
        Box b = at[i];
        b.y += top - scroll;
        if (b.y + b.h <= top || b.y >= bottom) continue;
        const bool sel = v.list_focus && int(i) + v.first == v.selected;
        draw_row(p, v.rows[i], b, sel);
        if (sel && v.rows[i].half) p.stroke(b.x + 0.5f, b.y + 0.5f, b.w - 1, b.h - 7, 10, kAccent);
    }
    p.unclip();
    if (v.total > int(v.rows.size()) || y > view + 1) {
        const float shown = std::clamp(view / (float(v.total) * 42), 0.06f, 1.0f), where = v.total > 1 ? clamp01((float(v.first) + c) / float(v.total - 1)) : 0;
        p.rect(W - 6, top + (view - view * shown) * where, 2, view * shown, 1, kLine);
    }
}

void progress(Painter& p, float x, float y, float w, const View& v, bool focus) {
    if (v.duration <= 0) return;
    const float f = clamp01(float(v.position / v.duration)), h = focus ? 5.0f : 3.0f;
    p.rect(x, y - h / 2, w, h, h / 2, kLine);
    if (f > 0) p.rect(x, y - h / 2, std::max(h, w * f), h, h / 2, kAccent, kAccent2);
    if (v.can_seek) { const float d = focus ? 12.0f : 7.0f; p.rect(x + w * f - d / 2, y - d / 2, d, d, d / 2, kText); }
}

void buttons(Painter& p, const std::vector<Button>& b, float W, float y, float gap, float size, int column, bool main) {
    const float n = float(b.size());
    for (size_t i = 0; i < b.size(); ++i) {
        const bool big = main && (b[i].icon == Icon::Play || b[i].icon == Icon::Pause), sel = int(i) == column;
        const float cx = W / 2 + (float(i) - (n - 1) / 2) * gap;
        if (big) {
            if (sel) p.stroke(cx - 26, y - 26, 52, 52, 26, kAccent);
            p.rect(cx - 22, y - 22, 44, 44, 22, kAccent, kAccent2);
            p.icon(b[i].icon, cx - 11, y - 11, 22, kInk);
        } else {
            if (sel) p.rect(cx - size * 0.85f, y - size * 0.85f, size * 1.7f, size * 1.7f, size * 0.85f, kGlow);
            p.icon(b[i].icon, cx - size / 2, y - size / 2, size, sel ? kAccent : b[i].on ? kLive : main ? kText : kDim);
            if (b[i].on && !sel) p.rect(cx - 1.5f, y + size * 0.62f, 3, 3, 1.5f, kLive);
        }
    }
}

void player(Painter& p, const View& v, float W, float top, float bottom) {
    const float below = 188, side = std::clamp(std::min(W - 72, bottom - top - below), 60.0f, 260.0f);
    const float spare = std::max(0.0f, bottom - top - below - side);
    float y = top + spare / 2;
    art(p, 0, v.cover, (W - side) / 2, y, side, v, v.album);
    y += side + 8;
    p.text(20, y, W - 40, 16, kText, v.title.empty() ? "Sin canción" : v.title, true, 1);
    p.text(20, y + 24, W - 40, 12, kDim, v.artist.empty() ? v.album : v.album.empty() ? v.artist : v.artist + " · " + v.album, false, 1);
    progress(p, 24, y + 52, W - 48, v, v.focus == 0);
    if (v.duration > 0) {
        p.text(24, y + 58, 70, 10, kDim, mmss(v.position));
        p.text(W - 94, y + 58, 70, 10, kDim, mmss(v.duration), false, 2);
    }
    buttons(p, v.transport, W, y + 92, 48, 20, v.focus == 1 ? v.column : -1, true);
    buttons(p, v.actions, W, y + 132, 48, 18, v.focus == 2 ? v.column : -1, false);
    if (v.volume >= 0) {
        const bool f = v.focus == 3;
        p.icon(Icon::Speaker, 40, y + 152, 14, f ? kAccent : kDim);
        p.rect(62, y + 157.5f, W - 104, 3, 1.5f, kLine);
        p.rect(62, y + 157.5f, std::max(3.0f, (W - 104) * clamp01(v.volume)), 3, 1.5f, f ? kAccent : kDim);
        if (f) p.rect(62 + (W - 104) * clamp01(v.volume) - 5, y + 154, 10, 10, 5, kText);
    }
}

void keyboard(Painter& p, const View& v, float W, float y) {
    const float gap = 3, w = (W - 24 - gap * 9) / 10, h = 25;
    for (int i = 0; i < kKeyColumns * kKeyRows; ++i) {
        const float x = 12 + float(i % 10) * (w + gap), ky = y + float(i / 10) * (h + gap);
        const bool sel = i == v.key;
        p.rect(x, ky, w, h, 6, sel ? kAccent : kCard, sel ? kAccent2 : kNone4);
        const Color ink = sel ? kInk : kText;
        const Icon special = i == kKeySpace ? Icon::Space : i == kKeyErase ? Icon::Erase : i == kKeyDone ? Icon::Check : Icon::None;
        if (special != Icon::None) p.icon(special, x + w / 2 - 8, ky + h / 2 - 8, 16, ink);
        else p.text(x, ky + 3, w, 13, ink, std::string(1, kKeys[i]), sel, 1);
    }
}

void app(Painter& p, const View& v, float W, float H, const Motion& m) {
    const bool player_page = v.layout == View::Layout::Player, mini = !player_page && (!v.title.empty());
    const float tabs_y = H - 44, mini_y = tabs_y - (mini ? 44.0f : 0), hint_y = mini_y - 17;
    p.rect(0, 0, W, H, v.docked ? 18.0f : 26.0f, with(kInk2, v.docked ? 1 : v.opacity + 0.1f), with(kInk, v.docked ? 1 : v.opacity + 0.1f));
    p.stroke(0.75f, 0.75f, W - 1.5f, H - 1.5f, v.docked ? 17.0f : 25.0f, kLine);

    const float e = 1 - (1 - m.page) * (1 - m.page) * (1 - m.page);
    Painter q{p.s, p.k, p.fade * e, float(v.slide) * (1 - e) * 24};
    float x = 18;
    if (v.can_back) { q.icon(Icon::Chevron, 12, 13, 18, kDim); x = 34; }
    const bool sub = !v.sub.empty();
    if (player_page) {
        q.text(x, 8, W - x * 2, 11, kLive, v.from.empty() ? v.heading : v.from, true, 1);
        q.text(x, 23, W - x * 2, 10, kDim, v.sub, false, 1);
    } else {
        q.text(x, sub ? 6.0f : 11.0f, W - x - 50, 17, kText, v.heading, true);
        if (sub) q.text(x, 29, W - x - 20, 11, kDim, v.sub);
    }
    if (!player_page) equalizer(p, W - 36, 15, 13, v, m.time);

    float top = sub && !player_page ? 50.0f : 44.0f;
    if (player_page) player(q, v, W, top, hint_y);
    else {
        if (v.layout == View::Layout::Keys) {
            q.rect(12, top, W - 24, 30, 9, kCard);
            q.icon(v.total || v.tab == 1 ? Icon::Search : Icon::Pencil, 20, top + 7, 16, kDim);
            const bool blink = !v.animations || std::fmod(m.time, 1.0) < 0.55;
            if (v.text.empty()) q.text(42, top + 6, W - 62, 12, kDim, v.prompt);
            else q.text(42, top + 5, W - 62, 13, kText, v.text + (v.key >= 0 && blink ? "|" : ""), true);
            top += 38;
            if (v.key >= 0) { keyboard(q, v, W, top); top += 4 * 28 + 6; }
        }
        if (v.has_head) {
            const float side = std::min(110.0f, (hint_y - top) * 0.4f);
            art(q, 1, v.head, (W - side) / 2, top, side, v, v.heading);
            top += side + 8;
        }
        if (hint_y - top > 30) list(q, v, W, top, hint_y - 2, m.cursor);
    }
    p.text(16, hint_y, W - 32, 10, kDim, v.hint, false, 1);

    if (mini) {
        p.rect(10, mini_y, W - 20, 40, 11, kCard);
        art(p, 0, v.cover, 14, mini_y + 4, 32, v, v.album);
        const bool who = !v.artist.empty();
        p.text(54, mini_y + (who ? 4.0f : 11.0f), W - 104, 12, kText, v.title, true);
        p.text(54, mini_y + 20, W - 104, 10, kDim, v.artist);
        p.icon(v.playing ? Icon::Pause : Icon::Play, W - 40, mini_y + 11, 18, kText);
        if (v.duration > 0) p.rect(54, mini_y + 37, std::max(2.0f, (W - 104) * clamp01(float(v.position / v.duration))), 1.5f, 0.7f, kAccent);
    }
    const float tw = (W - 16) / float(std::max<size_t>(1, v.tabs.size()));
    for (size_t i = 0; i < v.tabs.size(); ++i) {
        const bool cur = int(i) == v.tab;
        const float tx = 8 + tw * float(i);
        p.icon(v.tabs[i].icon, tx + tw / 2 - 9, tabs_y + 5, 18, cur ? kAccent : kDim);
        if (i < v.tab_names.size()) p.text(tx, tabs_y + 24, tw, 9, cur ? kText : kDim, v.tab_names[i], cur, 1);
    }
}
} // namespace

Scene build_scene(const View& v, int gw, int gh, const Motion& m) {
    Scene s;
    if (gw < 320 || gh < 240 || m.appear <= 0 || (!v.open && !v.toast)) return s;
    const float ease = 1 - (1 - m.appear) * (1 - m.appear) * (1 - m.appear);
    if (v.open && v.docked) { // justo sobre la pantalla del móvil del personaje
        s.w = std::clamp(int(v.rect[2] * float(gw)), std::min(200, gw), gw);
        s.h = std::clamp(int(v.rect[3] * float(gh)), std::min(310, gh), gh);
        s.x = std::clamp(int(v.rect[0] * float(gw)), 0, gw - s.w);
        s.y = std::clamp(int(v.rect[1] * float(gh)), 0, gh - s.h);
        const float k = std::min(float(s.w) / 300, float(s.h) / 474);
        Painter p{s, k, ease};
        app(p, v, float(s.w) / k, float(s.h) / k, m);
        return s;
    }
    const float W = v.open ? 300.0f : 270.0f, H = v.open ? 560.0f : 54.0f;
    // En ventanas pequeñas o muy estrechas se reduce para que quepa siempre.
    const float k = std::min({float(gh) / 1080 * (v.open ? 1.3f : 1.2f) * v.scale, float(gh) * 0.94f / H, float(gw) * 0.94f / W});
    s.w = int(std::ceil(W * k));
    s.h = int(std::ceil(H * k));
    const int margin = int(float(gw) * 0.03f), rise = int((1 - ease) * 30 * k); // el panel sube como un móvil al sacarlo
    s.x = std::max(0, gw - s.w - margin);
    s.y = v.open ? std::min(gh - s.h, gh - s.h - int(float(gh) * 0.05f) + rise) : int(float(gh) * 0.05f);
    s.y = std::max(0, s.y);
    Painter p{s, k, ease};
    if (v.open) { app(p, v, W, H, m); return s; }
    p.rect(0, 0, W, H, 15, with(kInk2, v.opacity + 0.05f), with(kInk, v.opacity + 0.05f));
    p.rect(12, 14, 26, 26, 8, kAccent, kAccent2);
    p.icon(Icon::Note, 16, 18, 18, kInk);
    p.text(48, v.artist.empty() ? 17.0f : 8.0f, W - 90, 13, kText, v.title, true);
    p.text(48, 28, W - 90, 11, kDim, v.artist);
    equalizer(p, W - 32, 21, 13, v, m.time);
    return s;
}

} // namespace va
