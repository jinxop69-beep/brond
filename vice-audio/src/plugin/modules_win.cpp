#include "plugin/modules_win.h"
#include "core/conflict.h"
#include <vector>
#include <windows.h>
#include <psapi.h>

namespace va {

std::string find_other_radio_mod() {
    std::vector<HMODULE> mods(512);
    DWORD need = 0;
    for (;;) {
        const DWORD size = DWORD(mods.size() * sizeof(HMODULE));
        if (!K32EnumProcessModules(GetCurrentProcess(), mods.data(), size, &need)) return {};
        if (need <= size) break;
        mods.resize(need / sizeof(HMODULE) + 64);
    }
    mods.resize(need / sizeof(HMODULE));
    std::wstring path(1024, L'\0');
    for (HMODULE m : mods) {
        const DWORD n = GetModuleFileNameW(m, path.data(), DWORD(path.size()));
        if (!n || n >= path.size()) continue;
        const std::wstring_view w(path.data(), n);
        const std::string name = radio_mod_of(path_to_utf8(std::filesystem::path(w)));
        if (name.empty()) continue;
        // Se retiene mientras se mira: podría descargarse a la vez.
        HMODULE held = nullptr;
        if (!GetModuleHandleExW(0, std::wstring(w).c_str(), &held)) continue;
        bool plugin = name.ends_with(".dll"); // sin punto de entrada de VISE o ViceHook no es un complemento
        for (const char* e : {"vise_plugin_init", "shvi_plugin_load", "ViceHookOnLoad"}) plugin = plugin || GetProcAddress(held, e);
        FreeLibrary(held);
        if (plugin) return name;
    }
    return {};
}

} // namespace va
