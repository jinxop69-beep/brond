// vise_core.dll de mentira para va_asi_host: la tabla gameui que el complemento pide por su nombre exportado.
#include <cstdint>
#include <vise.hpp>
#include <vise/game_ui.hpp>
static bool in_tick = true;
#include "fake_phone.h"
static FakePhone phone;
extern "C" __declspec(dllexport) void fake_phone(int32_t open) { fp = &phone; if (open && !phone.open) ++phone.fills; phone.open = open != 0; if (!open) phone.screen = false; }
extern "C" __declspec(dllexport) uint32_t fake_claim() { return phone.overlay; }
// Poner el foco en nuestro icono y abrirlo; pulsar una fila; qué enseña la pantalla; y si no queda nada nuestro.
extern "C" __declspec(dllexport) void fake_enter(int32_t open) { phone.focus_clone(); if (open) phone.press_tile(); }
extern "C" __declspec(dllexport) void fake_press(const char* row) { phone.press(row); }
extern "C" __declspec(dllexport) const char* fake_line(int32_t i) { static std::string s; s = i < 2 ? phone.line[i] : phone.third(); return s.c_str(); }
extern "C" __declspec(dllexport) int32_t fake_clean() { return phone.clean() && !phone.clone_of; }
extern "C" __declspec(dllexport) int VISE_CALL vise_core_get_gameui_api(void* out, uint32_t size) {
    if (size != sizeof(vise_gameui_api_v1)) return 0;
    auto& t = *static_cast<vise_gameui_api_v1*>(out);
    t = {};
    t.size = sizeof t; t.version = VISE_GAMEUI_API_VERSION; t.available = 1;
    fp = &phone;
    fake_phone_table(t);
    t.picture_rgba = [](void*, const char*, uint32_t, uint32_t, const uint8_t*, size_t, uint64_t* k) { *k = 77; return VISE_OK; };
    t.text_key = [](void*, const char* s, uint32_t* h) { *h = std::string(s) == "Vice Music" ? 0x4C41424Du : 0x4C41424Eu; return VISE_OK; };
    t.phone_screen_rect = [](void*, float* x, float* y, float* w, float* h) { *x = 0.775f; *y = 0.445f; *w = 0.175f; *h = 0.485f; return VISE_OK; };
    return 1;
}
