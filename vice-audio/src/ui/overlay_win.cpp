#include "ui/overlay_win.h"
#include "ui/icons.h"
#include "ui/scene.h"
#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <windows.h>
#include <objidl.h>
#include <algorithm>
namespace Gdiplus { using std::max; using std::min; }
#include <gdiplus.h>

namespace va {
namespace {

std::wstring wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(std::max(n, 0)), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

Gdiplus::Color col(Color c) { return Gdiplus::Color(c.a, c.r, c.g, c.b); }

void round_path(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r) {
    r = std::min({r, w / 2, h / 2});
    if (r < 0.5f) { p.AddRectangle(Gdiplus::RectF(x, y, w, h)); return; }
    const float d = r * 2;
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
}

// La carátula, descodificada una vez y reducida al tamaño que se dibuja. Solo memoria.
struct Art {
    Cover of;
    int size = 0;
    std::unique_ptr<Gdiplus::Bitmap> bmp;
    Gdiplus::Bitmap* get(const Cover& c, int px) {
        if (c == of && px == size) return bmp.get();
        of = c; size = px; bmp.reset();
        if (!c || px <= 0) return nullptr;
        const HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, c->size());
        void* at = mem ? GlobalLock(mem) : nullptr;
        if (!at) { if (mem) GlobalFree(mem); return nullptr; }
        std::copy(c->begin(), c->end(), static_cast<uint8_t*>(at));
        GlobalUnlock(mem);
        IStream* stream = nullptr;
        if (CreateStreamOnHGlobal(mem, TRUE, &stream) != S_OK) { GlobalFree(mem); return nullptr; }
        {
            Gdiplus::Bitmap full(stream);
            const float w = float(full.GetWidth()), h = float(full.GetHeight()), side = std::min(w, h);
            if (full.GetLastStatus() == Gdiplus::Ok && side >= 1) { // recorte central cuadrado
                auto scaled = std::make_unique<Gdiplus::Bitmap>(px, px, PixelFormat32bppPARGB);
                Gdiplus::Graphics g(scaled.get());
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                if (g.DrawImage(&full, Gdiplus::RectF(0, 0, float(px), float(px)), (w - side) / 2, (h - side) / 2, side, side, Gdiplus::UnitPixel) == Gdiplus::Ok)
                    bmp = std::move(scaled);
            }
        }
        stream->Release();
        return bmp.get();
    }
};

void icon_path(Gdiplus::GraphicsPath& p, const char* text, float x, float y, float k) {
    Gdiplus::PointF at;
    const auto pt = [&](float a, float b) { return Gdiplus::PointF(x + a * k, y + b * k); };
    each_step(text, [&](char op, const float* v) {
        switch (op) {
        case 'M': p.StartFigure(); at = pt(v[0], v[1]); break;
        case 'L': p.AddLine(at, pt(v[0], v[1])); at = pt(v[0], v[1]); break;
        case 'C': p.AddBezier(at, pt(v[0], v[1]), pt(v[2], v[3]), pt(v[4], v[5])); at = pt(v[4], v[5]); break;
        case 'O': p.StartFigure(); p.AddEllipse(x + (v[0] - v[2]) * k, y + (v[1] - v[2]) * k, v[2] * 2 * k, v[2] * 2 * k); break;
        case 'Z': p.CloseFigure(); break;
        }
    });
}

void paint(Gdiplus::Graphics& g, const Scene& s, Art (&art)[2]) {
    g.Clear(Gdiplus::Color(0, 0, 0, 0));
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias); // ClearType no admite transparencia
    Gdiplus::FontFamily segoe(L"Segoe UI");
    const Gdiplus::FontFamily* family = segoe.IsAvailable() ? &segoe : Gdiplus::FontFamily::GenericSansSerif();
    Gdiplus::StringFormat fmt(Gdiplus::StringFormatFlagsNoWrap);
    fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    for (const auto& c : s.cmds) {
        Gdiplus::SolidBrush brush(col(c.color));
        switch (c.kind) {
        case DrawCmd::Rect: {
            Gdiplus::GraphicsPath p;
            round_path(p, c.x, c.y, c.w, c.h, c.r);
            if (c.to.a) {
                const Gdiplus::LinearGradientBrush grad(Gdiplus::RectF(c.x - 1, c.y - 1, c.w + 2, c.h + 2), col(c.color), col(c.to), Gdiplus::LinearGradientModeForwardDiagonal);
                g.FillPath(&grad, &p);
            } else g.FillPath(&brush, &p);
            break;
        }
        case DrawCmd::Image: {
            Gdiplus::GraphicsPath p;
            round_path(p, c.x, c.y, c.w, c.h, c.r);
            const size_t which = c.align == 1 ? 1 : 0;
            if (Gdiplus::Bitmap* b = art[which].get(s.art[which], int(c.w))) {
                Gdiplus::ColorMatrix fade = {{{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, float(c.color.a) / 255, 0}, {0, 0, 0, 0, 1}}};
                Gdiplus::ImageAttributes attr;
                attr.SetColorMatrix(&fade);
                Gdiplus::TextureBrush t(b, Gdiplus::RectF(0, 0, float(b->GetWidth()), float(b->GetHeight())), &attr);
                t.TranslateTransform(c.x, c.y);
                g.FillPath(&t, &p);
            } else g.FillPath(&brush, &p);
            break;
        }
        case DrawCmd::Clip:
            if (c.w > 0) g.SetClip(Gdiplus::RectF(c.x, c.y, c.w, c.h)); else g.ResetClip();
            break;
        case DrawCmd::Glyph: {
            const IconArt a = icon_art(c.icon);
            const float u = c.w / 24;
            if (*a.fill) { Gdiplus::GraphicsPath p(Gdiplus::FillModeWinding); icon_path(p, a.fill, c.x, c.y, u); g.FillPath(&brush, &p); }
            if (*a.line) {
                Gdiplus::GraphicsPath p;
                icon_path(p, a.line, c.x, c.y, u);
                Gdiplus::Pen pen(col(c.color), std::max(1.0f, 1.8f * u));
                pen.SetLineJoin(Gdiplus::LineJoinRound);
                pen.SetStartCap(Gdiplus::LineCapRound);
                pen.SetEndCap(Gdiplus::LineCapRound);
                g.DrawPath(&pen, &p);
            }
            break;
        }
        case DrawCmd::Stroke: {
            Gdiplus::GraphicsPath p;
            round_path(p, c.x, c.y, c.w, c.h, c.r);
            Gdiplus::Pen pen(col(c.color), std::max(1.0f, float(s.w) / 300));
            g.DrawPath(&pen, &p);
            break;
        }
        case DrawCmd::Text: {
            Gdiplus::Font font(family, c.r, c.bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            fmt.SetAlignment(c.align == 1 ? Gdiplus::StringAlignmentCenter : c.align == 2 ? Gdiplus::StringAlignmentFar : Gdiplus::StringAlignmentNear);
            const std::wstring w = wide(c.text);
            g.DrawString(w.c_str(), INT(w.size()), &font, Gdiplus::RectF(c.x, c.y, c.w, c.h), &fmt, &brush);
            break;
        }
        }
    }
}

struct GdiplusSession {
    ULONG_PTR token = 0;
    bool ok = false;
    GdiplusSession() {
        Gdiplus::GdiplusStartupInput in;
        ok = Gdiplus::GdiplusStartup(&token, &in, nullptr) == Gdiplus::Ok;
    }
    ~GdiplusSession() { if (ok) Gdiplus::GdiplusShutdown(token); }
};

} // namespace

struct Overlay::Impl {
    std::function<View()> source;
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::atomic<bool> quit{false}, busy{false}, failed{false};
    std::thread thread;

    HWND hwnd = nullptr;
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    int bw = 0, bh = 0;
    void* bits = nullptr;
    bool visible = false;
    Scene drawn;
    Art art[2]; // la que suena y la cabecera de un álbum
    POINT drawn_at{};

    void free_bitmap() {
        if (dc && old) SelectObject(dc, old);
        if (bmp) DeleteObject(bmp);
        if (dc) DeleteDC(dc);
        dc = nullptr; bmp = nullptr; old = nullptr; bits = nullptr; bw = bh = 0;
    }
    bool surface(int w, int h) {
        if (w == bw && h == bh && bits) return true;
        free_bitmap();
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        dc = CreateCompatibleDC(nullptr);
        bmp = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
        if (!bmp) { free_bitmap(); return false; }
        old = SelectObject(dc, bmp);
        bw = w; bh = h;
        return true;
    }
    void hide() {
        if (visible) ShowWindow(hwnd, SW_HIDE);
        visible = false;
        drawn = {};
        for (Art& a : art) a = {}; // antes de cerrar GDI+
        free_bitmap();
    }
    void destroy_window() {
        if (hwnd) DestroyWindow(hwnd);
        hwnd = nullptr;
    }
    static HWND game_window() {
        const HWND f = GetForegroundWindow();
        DWORD pid = 0;
        if (f) GetWindowThreadProcessId(f, &pid);
        return pid == GetCurrentProcessId() ? f : nullptr;
    }
    bool above(HWND game) const { // ¿seguimos por encima del juego?
        HWND w = game;
        for (int i = 0; i < 256 && w; ++i) if ((w = GetWindow(w, GW_HWNDPREV)) == hwnd) return true;
        return false;
    }
    void present(const Scene& s, POINT origin, HWND game) {
        if (visible && s == drawn && origin.x == drawn_at.x && origin.y == drawn_at.y && above(game)) return; // nada nuevo que enseñar
        if (!surface(s.w, s.h)) return;
        {
            Gdiplus::Bitmap target(bw, bh, bw * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
            Gdiplus::Graphics g(&target);
            paint(g, s, art);
        }
        POINT pos{origin.x + s.x, origin.y + s.y}, zero{0, 0};
        SIZE size{s.w, s.h};
        BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd, nullptr, &pos, &size, dc, &zero, 0, &bf, ULW_ALPHA);
        // LMB se pone en primer plano él mismo: hay que reafirmar el orden, pero solo cuando de verdad ha quedado debajo.
        // Cada cambio de orden obliga a Windows a revisar cómo presenta el juego.
        if (!visible || !above(game)) SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | (visible ? 0 : SWP_SHOWWINDOW));
        visible = true;
        drawn = s;
        drawn_at = origin;
    }

    void run() {
        // Coordenadas en píxeles reales aunque Windows escale al 125 % o 150 %.
        using SetCtx = DPI_AWARENESS_CONTEXT(WINAPI*)(DPI_AWARENESS_CONTEXT);
        if (auto f = reinterpret_cast<SetCtx>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext"))))
            f(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&render_view_png), &self);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = self;
        wc.lpszClassName = L"ViceAudioOverlay";
        std::unique_ptr<GdiplusSession> gdi;
        using clk = std::chrono::steady_clock;
        const auto t0 = clk::now();
        float appear = 0, cursor = -1, page = 1;
        uint32_t page_id = 0;
        View last;
        double last_t = 0, last_draw = -1;
        while (!quit) {
            if (!busy && !hwnd) {
                WaitForSingleObject(event, INFINITE); // reposo total: ni ventana ni temporizador
                last_t = std::chrono::duration<double>(clk::now() - t0).count() - 0.016;
            } else if (!busy) {
                // Con la ventana creada hay que atender sus mensajes: si no, los avisos generales
                // de Windows se quedarían esperándola. A los 10 s sin uso se destruye.
                const DWORD r = MsgWaitForMultipleObjects(1, &event, FALSE, 10000, QS_ALLINPUT);
                if (r == WAIT_TIMEOUT) { for (Art& a : art) a = {}; destroy_window(); gdi.reset(); continue; }
                last_t = std::chrono::duration<double>(clk::now() - t0).count() - 0.016;
            }
            else MsgWaitForMultipleObjects(1, &event, FALSE, 33, QS_ALLINPUT);
            if (quit) break;
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }

            View v = source();
            const double t = std::chrono::duration<double>(clk::now() - t0).count();
            const float dt = std::min(0.1f, float(t - last_t));
            last_t = t;
            const bool show = v.open || v.toast;
            if (show) last = v;
            const float speed = last.animations ? dt / 0.18f : 1.0f;
            appear = clamp01(appear + (show ? speed : -speed));
            busy = show || appear > 0;
            const float want = float(last.selected);
            if (page_id != last.page || cursor < 0 || !last.animations || appear <= 0 || std::fabs(want - cursor) > 20) cursor = want;
            else cursor = std::fabs(want - cursor) < 0.01f ? want : cursor + (want - cursor) * std::min(1.0f, dt * 18);
            if (page_id != last.page) { page_id = last.page; page = last.animations && last.slide ? 0.0f : 1.0f; }
            page = clamp01(page + (last.animations ? dt / 0.2f : 1.0f));
            const HWND game = game_window();
            if (!busy || !game) { hide(); continue; }
            if (!hwnd) { // se crea la primera vez que hace falta
                gdi = std::make_unique<GdiplusSession>();
                if (!gdi->ok) break;
                RegisterClassExW(&wc);
                hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                       wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, self, nullptr);
                if (!hwnd) break;
            }
            // 30 fps mientras algo se mueve, 12 fps con el menú quieto.
            if (appear >= 1 && show && cursor == want && page >= 1 && t - last_draw < 0.08) continue;
            RECT rc{};
            POINT origin{0, 0};
            GetClientRect(game, &rc);
            ClientToScreen(game, &origin);
            const Scene s = build_scene(last, rc.right, rc.bottom, {t, appear, page, cursor});
            if (s.w > 0 && s.h > 0) present(s, origin, game);
            last_draw = t;
        }
        for (Art& a : art) a = {};
        free_bitmap();
        destroy_window();
        UnregisterClassW(wc.lpszClassName, self);
    }
};

Overlay::Overlay(std::function<View()> source) : p_(std::make_unique<Impl>()) {
    if (!p_->event) throw std::runtime_error("No se pudo crear la ventana de Vice Audio");
    p_->source = std::move(source);
    p_->thread = std::thread([i = p_.get()] {
        try { i->run(); } catch (...) {} // un fallo de dibujo nunca llega al juego
        i->failed = !i->quit;
    });
}

Overlay::~Overlay() {
    p_->quit = true;
    SetEvent(p_->event);
    p_->thread.join();
    CloseHandle(p_->event);
}

bool Overlay::failed() const { return p_->failed; }

void Overlay::wake() { if (!p_->busy) SetEvent(p_->event); }

bool render_view_png(const View& v, int gw, int gh, const std::filesystem::path& out) {
    GdiplusSession gdi;
    if (!gdi.ok) return false;
    const Scene s = build_scene(v, gw, gh, {1.3});
    if (s.w <= 0) return false;
    Gdiplus::Bitmap b(s.w, s.h, PixelFormat32bppPARGB);
    { Art art[2]; Gdiplus::Graphics g(&b); paint(g, s, art); }
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    return b.Save(out.c_str(), &png, nullptr) == Gdiplus::Ok;
}

} // namespace va
