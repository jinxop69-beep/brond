#include "plugin/input_win.h"
#include <windows.h>
#include <xinput.h>

namespace va {
namespace {
// Página que LMB publica con LARP_TRAINER=1 para que un menú retenga el mando.
// Implementación propia a partir del protocolo descrito en su documentación.
struct LmbPage { volatile LONG magic, version, buttons, menu_open, heartbeat; };
constexpr uintptr_t kLmbAddress = 0x5A524F580000;

LmbPage* lmb_page() {
    MEMORY_BASIC_INFORMATION mi{};
    auto* at = reinterpret_cast<LmbPage*>(kLmbAddress);
    if (!VirtualQuery(at, &mi, sizeof mi) || mi.State != MEM_COMMIT || mi.Protect != PAGE_READWRITE || mi.BaseAddress != at) return nullptr;
    return at->magic == 0x5A524F58 && at->version == 1 ? at : nullptr;
}

enum : uint32_t { kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kA = 16, kB = 32, kLB = 64, kRB = 128 };
} // namespace

InputReader::InputReader(const Config& c) : menu_(c.key_menu), toggle_(c.key_toggle), next_(c.key_next), prev_(c.key_prev), ears_(c.key_ears), pad_on_(c.pad_enabled) {
    if (!pad_on_) return;
    // Por nombre completo de System32: xinput1_4.dll junto al juego es el cargador de VISE.
    wchar_t dir[MAX_PATH];
    const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    if (!n || n > MAX_PATH - 20) return;
    HMODULE m = LoadLibraryW((std::wstring(dir) + L"\\xinput1_4.dll").c_str());
    xinput_ = m;
    if (m) get_state_ = reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState"));
}

InputReader::~InputReader() {
    lmb_hold(false);
    if (xinput_) FreeLibrary(static_cast<HMODULE>(xinput_));
}

bool InputReader::key(int vk) { // flanco de bajada
    if (vk <= 0 || vk > 255) return false;
    const bool d = GetAsyncKeyState(vk) & 0x8000;
    const bool edge = d && !down_[vk];
    down_[vk] = d;
    return edge;
}

uint32_t InputReader::pad() {
    if (!pad_on_) return 0;
    uint32_t r = 0;
    if (LmbPage* p = lmb_page()) { // botones que LMB ya ha leído (formato GameInput)
        const auto b = uint32_t(p->buttons);
        r = (b & 0x40 ? kUp : 0) | (b & 0x80 ? kDown : 0) | (b & 0x100 ? kLeft : 0) | (b & 0x200 ? kRight : 0)
            | (b & 0x4 ? kA : 0) | (b & 0x8 ? kB : 0) | (b & 0x400 ? kLB : 0) | (b & 0x800 ? kRB : 0);
        return r;
    }
    if (!get_state_) return 0;
    const auto get = reinterpret_cast<DWORD(WINAPI*)(DWORD, XINPUT_STATE*)>(get_state_);
    XINPUT_STATE s{};
    if (pad_index_ < 0) { // buscar mandos ausentes es lento: una vez cada 3 s
        if (now_ < next_pad_scan_) return 0;
        next_pad_scan_ = now_ + 3;
        for (int i = 0; i < 4 && pad_index_ < 0; ++i)
            if (get(DWORD(i), &s) == ERROR_SUCCESS) pad_index_ = i;
        if (pad_index_ < 0) return 0;
    } else if (get(DWORD(pad_index_), &s) != ERROR_SUCCESS) { pad_index_ = -1; return 0; }
    const WORD b = s.Gamepad.wButtons;
    return (b & XINPUT_GAMEPAD_DPAD_UP ? kUp : 0) | (b & XINPUT_GAMEPAD_DPAD_DOWN ? kDown : 0) | (b & XINPUT_GAMEPAD_DPAD_LEFT ? kLeft : 0)
        | (b & XINPUT_GAMEPAD_DPAD_RIGHT ? kRight : 0) | (b & XINPUT_GAMEPAD_A ? kA : 0) | (b & XINPUT_GAMEPAD_B ? kB : 0)
        | (b & XINPUT_GAMEPAD_LEFT_SHOULDER ? kLB : 0) | (b & XINPUT_GAMEPAD_RIGHT_SHOULDER ? kRB : 0);
}

void InputReader::lmb_hold(bool open) {
    if (!open && !holding_) return; // no pisar a otro menú que use la misma página
    LmbPage* p = lmb_page();
    if (p) {
        InterlockedExchange(&p->menu_open, open ? 1 : 0);
        if (open) InterlockedIncrement(&p->heartbeat);
    }
    holding_ = open && p;
}

Input InputReader::poll(double now, bool open) {
    now_ = now;
    Input in;
    DWORD pid = 0;
    if (HWND f = GetForegroundWindow()) GetWindowThreadProcessId(f, &pid);
    if (pid != GetCurrentProcessId()) {
        lmb_hold(false);
        pad_prev_ = 0xFFFFFFFF; // al volver, lo ya pulsado no cuenta como flanco
        std::fill(std::begin(down_), std::end(down_), true);
        held_ = Nav::None;
        return in;
    }
    in.menu = key(menu_);
    in.toggle = key(toggle_);
    in.next = key(next_);
    in.prev = key(prev_);
    in.ears = key(ears_);
    const uint32_t p = pad(), edge = p & ~pad_prev_;
    pad_prev_ = p;
    if ((p & kLB) && (edge & kDown)) in.menu = true; // LB + cruceta abajo

    // Tras cerrar se retiene el mando hasta soltar los botones, para que B no llegue al juego.
    if (open) waiting_release_ = true;
    else if (!p) waiting_release_ = false;
    lmb_hold(open || waiting_release_);
    static constexpr struct { int vk; uint32_t pad; Nav nav; } map[] = {
        {VK_UP, kUp, Nav::Up}, {VK_DOWN, kDown, Nav::Down}, {VK_LEFT, kLeft, Nav::Left},
        {VK_RIGHT, kRight, Nav::Right}, {VK_RETURN, kA, Nav::Accept}, {VK_BACK, kB, Nav::Back},
        {VK_PRIOR, kLB, Nav::TabPrev}, {VK_NEXT, kRB, Nav::TabNext}};
    if (!open) { // se siguen leyendo: si no, la primera pulsación al volver a abrir se perdería
        for (const auto& m : map) key(m.vk);
        held_ = Nav::None;
        return in;
    }
    if (in.menu) return in;

    Nav cur = Nav::None;
    for (const auto& m : map) {
        const bool k = key(m.vk);
        if (k || (edge & m.pad)) in.nav = m.nav;
        if (down_[m.vk] || (p & m.pad)) cur = m.nav;
    }
    if (in.nav != Nav::None) { held_ = in.nav; repeat_at_ = now + 0.40; }
    else if (cur == Nav::None || cur != held_) held_ = Nav::None;
    else if (now >= repeat_at_ && held_ != Nav::Accept && held_ != Nav::Back && held_ != Nav::TabPrev && held_ != Nav::TabNext) { in.nav = held_; repeat_at_ = now + 0.09; }
    return in;
}

} // namespace va
