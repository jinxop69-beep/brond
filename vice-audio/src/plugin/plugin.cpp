// Punto de entrada del complemento .asi para VISE.
#include "core/app.h"
#include "core/text.h"
#include "plugin/input_win.h"
#include "plugin/vise_adapter.h"
#include "ui/overlay_win.h"
#include <cstring>
#include <windows.h>

namespace {
using namespace va;

struct Mod {
    const vise_host_api_v1* host;
    std::unique_ptr<ViseAdapter> game;
    std::unique_ptr<App> app;
    std::unique_ptr<InputReader> input;
    std::unique_ptr<Overlay> overlay; // se destruye antes que app
    vise_handle_t tick{};
    double now = 1;
    int errors = 0;
};
std::unique_ptr<Mod> g_mod;

void log(const vise_host_api_v1* h, vise_log_level_t l, std::string_view m) {
    const std::string s = "[Vice Audio] " + std::string(m);
    h->log(h->ctx, l, {s.data(), s.size()});
}

std::filesystem::path plugin_dir() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&plugin_dir), &m);
    std::wstring b(32768, L'\0');
    b.resize(GetModuleFileNameW(m, b.data(), DWORD(b.size())));
    auto dir = std::filesystem::path(b).parent_path();
    // Con enable_plugin_watch, VISE ejecuta una copia en plugins/.vise-hot: los datos siguen en plugins.
    while (dir.has_parent_path() && dir != dir.root_path() && dir.native().find(L".vise-hot") != std::wstring::npos) dir = dir.parent_path();
    return dir;
}

bool get_game_ui(vise_gameui_api_v1& out) {
    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    if (!core) return false;
    using Fn = int(VISE_CALL*)(void*, uint32_t);
    const auto f = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_get_gameui_api")));
    return f && f(&out, sizeof out) == 1;
}

void VISE_CALL on_tick(void* user, double dt) {
    auto& m = *static_cast<Mod*>(user);
    if (m.errors > 5) return; // tras fallos repetidos el mod se aparta
    try {
        m.now += dt > 0 && dt < 1 ? dt : 0.016;
        m.app->tick(m.now, m.input->poll(m.now, m.app->menu_open()));
        if (m.overlay && m.app->wants_overlay()) m.overlay->wake();
    } catch (const std::exception& e) {
        if (++m.errors == 6) m.app->engine().set_playing(false);
        log(m.host, VISE_LOG_ERROR, e.what());
    } catch (...) {
        if (++m.errors == 6) m.app->engine().set_playing(false);
    }
}
} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!info || !ViseAdapter::host_usable(host)) return VISE_ERR_ABI_MISMATCH;
    if (g_mod) return VISE_ERR_ALREADY_REGISTERED;
    static constexpr char name[] = "Vice Audio", version[] = VA_VERSION, author[] = "Vice Audio";
    info->size = sizeof *info;
    info->abi_major = 1;
    info->abi_minor = 2;
    info->name = {name, sizeof name - 1};
    info->version = {version, sizeof version - 1};
    info->author = {author, sizeof author - 1};

    std::string build;
    switch (ViseAdapter::check(host, build)) {
    case ViseAdapter::Compat::Ok: break;
    case ViseAdapter::Compat::NoNatives: log(host, VISE_LOG_ERROR, "VISE no ofrece nativas en esta version; el mod no se activa"); return VISE_ERR_UNAVAILABLE;
    default: log(host, VISE_LOG_ERROR, "Version del juego no admitida (" + build + "); solo 1.0.2.1. El mod no se activa"); return VISE_ERR_NOT_SUPPORTED;
    }
    try {
        auto m = std::make_unique<Mod>();
        m->host = host;
        const auto data = plugin_dir() / L"ViceAudio";
        Config cfg;
        Config::load(data / "vice-audio.ini", cfg);
        m->game = std::make_unique<ViseAdapter>(host, get_game_ui, cfg.native_notices, cfg.wheel_station, cfg.station_name);
        m->app = std::make_unique<App>(data, *m->game, cfg.spotify_enabled ? make_system_media_control() : nullptr);
        m->input = std::make_unique<InputReader>(cfg);
        if (cfg.ui_window) m->overlay = std::make_unique<Overlay>([a = m->app.get()] { return a->view(); });
        const vise_status_t st = host->register_tick(host->ctx, on_tick, m.get(), &m->tick);
        if (st != VISE_OK) return st;
        g_mod = std::move(m);
        log(host, VISE_LOG_INFO, "Listo. Menu: " + key_name(cfg.key_menu) + ", encender/apagar: " + key_name(cfg.key_toggle));
        return VISE_OK;
    } catch (const std::exception& e) {
        log(host, VISE_LOG_ERROR, e.what());
        return VISE_ERR_INTERNAL;
    } catch (...) {
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    if (!g_mod) return;
    host->unregister_tick(host->ctx, g_mod->tick);
    g_mod->overlay.reset();
    g_mod->input.reset();
    g_mod->app->shutdown();
    g_mod.reset();
    log(host, VISE_LOG_INFO, "Cerrado");
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID reserved) {
    // Si el proceso termina sin aviso, los hilos ya no existen: destruirlos aquí lo colgaría.
    if (reason == DLL_PROCESS_DETACH && reserved) (void)g_mod.release();
    return TRUE;
}
