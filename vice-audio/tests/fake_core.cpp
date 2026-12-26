// vise_core.dll de mentira para va_asi_host: la tabla gameui que el complemento pide por su nombre exportado.
#include <cstdint>
#include <vise.hpp>
#include <vise/game_ui.hpp>
static volatile int32_t phone = 0;
static volatile uint32_t claimed = 0;
extern "C" __declspec(dllexport) void fake_phone(int32_t open) { phone = open; }
extern "C" __declspec(dllexport) uint32_t fake_claim() { return claimed; }
extern "C" __declspec(dllexport) int VISE_CALL vise_core_get_gameui_api(void* out, uint32_t size) {
    if (size != sizeof(vise_gameui_api_v1)) return 0;
    auto& t = *static_cast<vise_gameui_api_v1*>(out);
    t = {};
    t.size = sizeof t; t.version = VISE_GAMEUI_API_VERSION; t.available = 1;
    t.phone_is_open = [](void*, int32_t* o) { *o = phone; return VISE_OK; };
    t.phone_screen_rect = [](void*, float* x, float* y, float* w, float* h) { *x = 0.775f; *y = 0.445f; *w = 0.175f; *h = 0.485f; return VISE_OK; };
    t.phone_overlay_set = [](void*, uint32_t token, int32_t on, const char*) { claimed = on ? token : 0; return VISE_OK; };
    return 1;
}
