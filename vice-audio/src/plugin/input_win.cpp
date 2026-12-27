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

enum : uint32_t { kUp = Pad::Up, kDown = Pad::Down, kLeft = Pad::Left, kRight = Pad::Right, kA = Pad::A, kB = Pad::B, kLB = Pad::LB, kRB = Pad::RB, kX = Pad::X, kY = Pad::Y };
} // namespace

InputReader::InputReader(const Config& c) : c_(c), pad_on_(c.pad_enabled) {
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
            | (b & 0x4 ? kA : 0) | (b & 0x8 ? kB : 0) | (b & 0x10 ? kX : 0) | (b & 0x20 ? kY : 0) | (b & 0x400 ? kLB : 0) | (b & 0x800 ? kRB : 0);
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
        | (b & XINPUT_GAMEPAD_X ? kX : 0) | (b & XINPUT_GAMEPAD_Y ? kY : 0)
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

Input InputReader::poll(double now, bool open, bool text) {
    now_ = now;
    Input in;
    DWORD pid = 0;
    if (HWND f = GetForegroundWindow()) GetWindowThreadProcessId(f, &pid);
    if (pid != GetCurrentProcessId()) {
        lmb_hold(false);
        menu_pad_.cancel();
        pad_prev_ = 0xFFFFFFFF; // al volver, lo ya pulsado no cuenta como flanco
        std::fill(std::begin(down_), std::end(down_), true);
        held_ = Nav::None;
        return in;
    }
    // Una tecla asignada que también escribe no actúa mientras hay un campo de texto.
    const auto writes = [](int vk) { return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) || vk == VK_SPACE; };
    const auto hot = [&](int vk) { return (text && writes(vk)) ? false : key(vk); };
    in.menu = hot(c_.key_menu);
    in.toggle = hot(c_.key_toggle);
    in.next = hot(c_.key_next);
    in.prev = hot(c_.key_prev);
    in.ears = hot(c_.key_ears);
    in.play = hot(c_.key_play);
    in.volume = int(hot(c_.key_volume_up)) - int(hot(c_.key_volume_down));
    in.search = hot(c_.key_search);
    in.library = hot(c_.key_library);
    const uint32_t p = pad(), edge = p & ~pad_prev_;
    if (p) keyboard_ = false;
    else for (int vk : {int('W'), int('A'), int('S'), int('D'), VK_SHIFT, VK_SPACE, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, VK_PRIOR, VK_NEXT})
        if (GetAsyncKeyState(vk) & 0x8000) keyboard_ = true;
    in.keyboard = keyboard_;
    pad_prev_ = p;
    const uint32_t chords[] = {c_.pad_menu, c_.pad_next, c_.pad_prev, c_.pad_toggle, c_.pad_play, c_.pad_volume_up, c_.pad_volume_down, c_.pad_ears};
    const int chord = pad_chord(p, edge, chords, c_.pad_shortcuts && !open ? 8 : 1);
    const bool quick = c_.pad_quick && !open, held = c_.pad_menu && (p & c_.pad_menu) == c_.pad_menu;
    if (!quick || chord > 0) menu_pad_.cancel();
    else {
        const auto r = menu_pad_.step(chord == 0, held, now);
        in.menu |= r == TapHold::Tap;
        in.quick = r == TapHold::Hold;
        in.gesture = held;
    }
    switch (chord) {
    case 0: in.menu |= !quick; break;
    case 1: in.next = true; break;
    case 2: in.prev = true; break;
    case 3: in.toggle = true; break;
    case 4: in.play = true; break;
    case 5: in.volume = 1; break;
    case 6: in.volume = -1; break;
    case 7: in.ears = true; break;
    default: break;
    }

    static constexpr struct { int vk; uint32_t pad; Nav nav; } map[] = {
        {VK_UP, kUp, Nav::Up}, {VK_DOWN, kDown, Nav::Down}, {VK_LEFT, kLeft, Nav::Left},
        {VK_RIGHT, kRight, Nav::Right}, {VK_RETURN, kA, Nav::Accept}, {VK_BACK, kB, Nav::Back},
        {VK_PRIOR, kLB, Nav::TabPrev}, {VK_NEXT, kRB, Nav::TabNext},
        {VK_INSERT, kX, Nav::Options}, {VK_END, kY, Nav::Play}};
    // Tras cerrar se retienen los controles hasta soltar los botones o la tecla, y un instante más: el juego también
    // reacciona al soltar, y ni la pulsación que cierra ni su final deben llegarle.
    bool down = p != 0;
    for (const auto& m : map) down = down || (GetAsyncKeyState(m.vk) & 0x8000);
    if (open || (waiting_release_ && down)) { waiting_release_ = true; release_until_ = now + 0.15; }
    else if (now >= release_until_) waiting_release_ = false;
    lmb_hold(open || (waiting_release_ && p));
    in.releasing = !open && waiting_release_;
    if (!open) { // se siguen leyendo: si no, la primera pulsación al volver a abrir se perdería
        for (const auto& m : map) key(m.vk);
        typing_ = false;
        held_ = Nav::None;
        return in;
    }
    if (in.menu) return in;

    if (text) {
        const auto type = [&](int vk, char c) { const bool k = key(vk); if (k && typing_ && !in.typed) in.typed = c; };
        for (int c = 'A'; c <= 'Z'; ++c) type(c, char(c + 32));
        for (int c = '0'; c <= '9'; ++c) { type(c, char(c)); type(VK_NUMPAD0 + c - '0', char(c)); }
        type(VK_SPACE, ' ');
        type(VK_BACK, '\b');
    }
    typing_ = text; // lo que ya estaba pulsado al llegar al campo no se escribe
    if (in.typed) return in;

    Nav cur = Nav::None;
    for (const auto& m : map) {
        const bool k = !(text && m.vk == VK_BACK) && key(m.vk);
        if (k || (edge & m.pad)) in.nav = m.nav;
        if ((down_[m.vk] && !(text && m.vk == VK_BACK)) || (p & m.pad)) cur = m.nav;
    }
    if (in.nav != Nav::None) { held_ = in.nav; repeat_at_ = now + 0.40; }
    else if (cur == Nav::None || cur != held_) held_ = Nav::None;
    else if (now >= repeat_at_ && (held_ == Nav::Up || held_ == Nav::Down || held_ == Nav::Left || held_ == Nav::Right)) { in.nav = held_; repeat_at_ = now + 0.09; }
    return in;
}

} // namespace va
