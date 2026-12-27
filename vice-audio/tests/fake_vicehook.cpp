// ViceHook.dll de mentira para va_asi_host: guiones en fibras y lista de emisoras, con las firmas documentadas.
// No demuestra nada de la rueda real del juego.
#include <cstdint>
#include <cstring>
#include <string>
#include <windows.h>
#define API extern "C" __declspec(dllexport)
static void (*main_)() = nullptr;
static HMODULE owner = nullptr;
static LPVOID home = nullptr, fiber = nullptr;
static ULONGLONG wake = 0;
static uint32_t station = 0;
static int bad = 0, ready_in = 3;
static std::string shown;
static void CALLBACK enter(LPVOID) { main_(); for (;;) { ++bad; SwitchToFiber(home); } } // un guion no puede terminar
static bool in_script() { return fiber && GetCurrentFiber() == fiber; }
API void scriptRegister(HMODULE m, void (*f)()) { if (main_ || !m || !f) ++bad; owner = m; main_ = f; wake = 0; }
API void scriptUnregister(HMODULE m) { if (m != owner) ++bad; if (fiber) DeleteFiber(fiber); fiber = nullptr; main_ = nullptr; owner = nullptr; }
API void scriptWait(DWORD ms) { if (!in_script()) { ++bad; return; } wake = GetTickCount64() + ms / 20; SwitchToFiber(home); } // veinte veces más deprisa
API uint32_t getHookVersion() { return 0x002300; }
API int getHookFeature(const char* n) { return std::strcmp(n, "radioStationAdd") ? -1 : --ready_in < 0; }
API uint32_t radioStationAdd(const char* id, const char* name, const wchar_t* folder) {
    if (!in_script() || !id || !name || (folder && *folder) || station) { ++bad; return 0; }
    uint32_t h = 0;
    for (const char* s = id; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    shown = name;
    return station = h;
}
API BOOL radioStationRemove(uint32_t h) { if (!in_script()) ++bad; if (h != station || !h) return FALSE; station = 0; return TRUE; }
// Para el anfitrión de prueba.
API void fake_pump() {
    if (!main_ || GetTickCount64() < wake) return;
    if (!home) home = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(nullptr);
    if (!fiber) fiber = CreateFiber(0, enter, nullptr);
    SwitchToFiber(fiber);
}
API uint32_t fake_station() { return station; }
API int fake_state() { return bad * 100 + (main_ != nullptr) * 10 + (shown == "Vice Audio"); }
