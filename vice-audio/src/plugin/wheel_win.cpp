#include "plugin/wheel_win.h"
#include "core/text.h"
#include <atomic>
#include <cstdio>
#include <iterator>
#include <windows.h>

namespace va {
namespace {
// Declaraciones propias a partir de la documentación de ViceHook (sdk/inc/main.h, 0.24.0 y posteriores).
struct Hook {
    void (*script_register)(HMODULE, void (*)()) = nullptr;
    void (*script_unregister)(HMODULE) = nullptr;
    void (*script_wait)(DWORD) = nullptr;
    uint32_t (*version)() = nullptr;
    int (*feature)(const char*) = nullptr;
    uint32_t (*add)(const char*, const char*, const wchar_t*) = nullptr;
    BOOL (*remove)(uint32_t) = nullptr;
};
constexpr char kId[] = "vice_music_station"; // ViceHook usa su hash como identificador
constexpr uint32_t hash_of(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
constexpr uint32_t kHash = hash_of(kId);

enum : int { Waiting, Added, Refused };
Hook g_hook;
char g_name[128];
HMODULE g_self = nullptr;
std::atomic<int> g_state{Waiting};
std::atomic<bool> g_inside{false};

template <class F> bool take(HMODULE m, const char* name, F& f) { return (f = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name)))) != nullptr; }

// La copia que trae VISE con el mismo nombre no sirve: su radioStationAdd acaba sustituyendo una emisora original.
bool is_real(HMODULE m) { return !GetProcAddress(m, "vise_compat_vicehook_init"); }

// Guion de ViceHook: corre en su hilo de guiones, como piden sus funciones de radio. Sin objetos vivos entre esperas:
// si el complemento se descarga, ViceHook lo abandona aquí.
void station_script() {
    for (int i = 0; i < 45; ++i) { // la radio del juego tarda en existir
        g_inside = true;
        if (g_hook.feature("radioStationAdd") == 1) {
            g_hook.remove(kHash); // la que dejó una carga anterior de este complemento
            // Sin carpeta: ViceHook no reproduce nada en ella. El sonido lo pone Vice Audio al verla sintonizada.
            if (g_hook.add(kId, g_name, nullptr) == kHash) g_state = Added;
        }
        if (i == 44 && g_state != Added) g_state = Refused;
        g_inside = false;
        if (g_state != Waiting) break;
        g_hook.script_wait(4000);
    }
    for (;;) g_hook.script_wait(60000);
}
} // namespace

WheelStation::WheelStation(const std::string& name) {
    std::snprintf(g_name, sizeof g_name, "%s", sanitize_utf8(name, 60).c_str());
    g_state = Waiting;
    g_hook = {};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&station_script), &g_self);
}

WheelStation::~WheelStation() {
    if (!g_hook.script_unregister) return;
    g_hook.script_unregister(g_self);
    for (int i = 0; i < 100 && g_inside; ++i) Sleep(2); // si ViceHook la estuviera ejecutando en otro hilo
}

uint32_t WheelStation::station() const { return g_state == Added ? kHash : 0; }

const char* WheelStation::poll(double now) {
    if (now < next_) return nullptr;
    next_ = now + 2;
    if (!g_hook.script_register) {
        if (looks_ > 30) return nullptr;
        const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
        Hook h;
        if (!m || !is_real(m)) return ++looks_ == 30 ? "Emisora propia: no hay un ViceHook cargado; la rueda no cambia" : nullptr;
        if (!take(m, "getHookVersion", h.version) || h.version() < 0x002000 || !take(m, "getHookFeature", h.feature) || !take(m, "scriptRegister", h.script_register)
            || !take(m, "scriptUnregister", h.script_unregister) || !take(m, "scriptWait", h.script_wait) || !take(m, "radioStationAdd", h.add) || !take(m, "radioStationRemove", h.remove)) {
            looks_ = 31;
            return "Emisora propia: hace falta ViceHook 0.32.0 o posterior";
        }
        g_hook = h;
        g_hook.script_register(g_self, station_script);
        return "Emisora propia: pedida a ViceHook";
    }
    const int s = g_state;
    if (s == told_) return nullptr;
    told_ = s;
    return s == Added ? "Emisora propia anadida a la rueda (experimental)" : "Emisora propia: ViceHook no la acepto; mira ViceHook.log";
}

} // namespace va
