// Punto de entrada del complemento .asi para VISE.
#include "core/app.h"
#include "core/conflict.h"
#include "core/interop.h"
#include "core/recovery.h"
#include "core/text.h"
#include "plugin/input_win.h"
#include "plugin/modules_win.h"
#include "plugin/shell_win.h"
#include "plugin/vise_adapter.h"
#include "plugin/own_station_win.h"
#include "ui/overlay_win.h"
#include <cstring>
#include <windows.h>

namespace {
using namespace va;

// Resultado de la revisión de módulos, que se hace fuera del fotograma.
struct Scan {
    std::mutex mu;
    bool pending = false, ready = false;
    std::string found;
};

struct Mod {
    const vise_host_api_v1* host;
    std::unique_ptr<ViseAdapter> game;
    std::shared_ptr<RadioScan> radio; // nullptr: no se añade emisora
    std::unique_ptr<OwnStation> own;
    Config::OwnStation own_mode = Config::OwnStation::Off;
    bool replace = false, scanning = false;
    double wheel_until = 0;           // hasta entonces el arranque aún no es "estable"
    std::unique_ptr<App> app;
    std::unique_ptr<InputReader> input;
    std::unique_ptr<Overlay> overlay; // se destruye antes que app
    vise_handle_t tick{};
    double now = 1;
    Breaker breaker;
    std::filesystem::path guard;
    bool stable = false;
    std::shared_ptr<Scan> scan = std::make_shared<Scan>();
    ConflictTracker conflict;
    double next_scan = 2; // los demás complementos pueden cargar después
    double next_idle = 0;
    int errors_logged = 0;
};
std::unique_ptr<Mod> g_mod;
Interop g_interop; // dura lo que el módulo: quien lo retenga recibe NOT_RUNNING, no un fallo

// Una sola Vice Music por juego, aunque haya dos copias del archivo en carpetas distintas.
class OnlyOne {
public:
    bool take() {
        h_ = CreateMutexW(nullptr, FALSE, (L"Local\\ViceMusic-" + std::to_wstring(GetCurrentProcessId())).c_str());
        if (h_ && GetLastError() == ERROR_ALREADY_EXISTS) { drop(); return false; }
        return true; // si Windows no lo crea, no se impide usar el mod
    }
    void drop() { if (h_) CloseHandle(std::exchange(h_, nullptr)); }

private:
    HANDLE h_ = nullptr;
} g_only;

int32_t VICE_MUSIC_CALL api_state(vice_music_state_v1* o) { return g_interop.state(o); }
int32_t VICE_MUSIC_CALL api_command(const char* c, uint32_t k, double v) { return g_interop.command(c, k, v); }
int32_t VICE_MUSIC_CALL api_quiet(const char* c, float l, uint32_t ms) { return g_interop.quiet(c, l, ms); }
int32_t VICE_MUSIC_CALL api_host_ui(const char* c, uint32_t ms) { return g_interop.host_ui(c, ms); }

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

// La marca vive en el entorno del proceso: la hereda la instancia que VISE cargue en lugar de esta
// y desaparece al cerrar el juego. No se escribe en disco.
constexpr wchar_t kOwed[] = L"VICE_AUDIO_RADIO_OWED";
int owed_before() {
    wchar_t v[8] = {};
    const DWORD n = GetEnvironmentVariableW(kOwed, v, 8);
    return n == 1 && v[0] >= L'1' && v[0] <= L'3' ? v[0] - L'0' : 0;
}

void apply_scan(Mod& m, const std::string& found) {
    const bool changed = m.conflict.update(found);
    m.app->set_suspect(m.conflict.suspect());
    if (!changed) return;
    m.app->set_conflict(m.conflict.confirmed());
    log(m.host, VISE_LOG_WARN, m.conflict.confirmed().empty() ? "El otro mod de radio ya no esta cargado"
        : "Conflicto con " + m.conflict.confirmed() + ": los dos controlan la radio. Vice Audio queda bloqueada; quita uno");
}

void check_conflicts(Mod& m) {
    {
        std::lock_guard l(m.scan->mu);
        if (m.scan->ready) { m.scan->ready = false; apply_scan(m, m.scan->found); }
        if (m.scan->pending || m.now < m.next_scan) return;
        m.scan->pending = true;
    }
    m.next_scan = m.now + (m.conflict.suspect() ? 1 : m.now < 60 ? 5 : 30);
    m.app->background([s = m.scan] {
        std::string f;
        try { f = find_other_radio_mod(); } catch (...) {}
        std::lock_guard l(s->mu);
        s->found = std::move(f);
        s->pending = false;
        s->ready = true;
    });
}

void on_error(Mod& m, const char* what) noexcept {
    try {
        const bool tripped = m.breaker.fail(m.now);
        if (m.errors_logged < 40) { ++m.errors_logged; log(m.host, VISE_LOG_ERROR, what); }
        if (!tripped) return;
        m.app->stand_down(m.breaker.dead());
        log(m.host, VISE_LOG_ERROR, m.breaker.dead() ? "Demasiados errores: apagado hasta reiniciar el juego" : "Errores repetidos: el mod se aparta y lo intentara de nuevo");
    } catch (...) {
    }
}

// Emisora propia: se busca dónde está la radio del juego, se añade y, si no se puede, la pone VISE.
void step_wheel(Mod& m) {
    using Mode = Config::OwnStation;
    if (m.own_mode == Mode::Off) return;
    const auto say = [&m](const std::string& l) { m.app->wheel_note(l); };
    if (m.replace) {
        const int r = m.game->replace_station(m.now);
        if (r) { say(r > 0 ? "la emisora propia ocupa el sitio de una original hasta reiniciar" : "VISE no puede ponerla; queda la original elegida en Ajustes"); m.own_mode = Mode::Off; m.wheel_until = m.now + 30; }
        return;
    }
    const auto give_up = [&](const std::string& why) {
        say(why);
        const bool crashed = m.own && m.own->crashed();
        m.own.reset();
        if (m.own_mode == Mode::Auto && !crashed) m.replace = true;
        else m.own_mode = Mode::Off;
    };
    uint32_t name = 0;
    uint64_t icon = 0;
    if (!m.own) {
        if (!m.scanning) {
            vise_target_image_info_v1 i{};
            i.size = sizeof i;
            if (m.host->target_image(m.host->ctx, &i) != VISE_OK || !i.base_address || !i.image_size) return give_up("VISE no dice donde esta el juego");
            m.scanning = true;
            m.app->background([r = m.radio, b = i.base_address, n = i.image_size] { scan_radio(*r, b, n); });
        }
        if (!m.radio->done) return;
        if (!m.radio->trouble.empty()) return give_up("no se puede anadir: " + m.radio->trouble);
        auto env = own_station_env(say);
        env.before = [&m] { // si el juego cayera ahora, el arranque siguiente debe saberlo aunque ya se diera por estable
            m.wheel_until = m.now + 30;
            if (m.stable) { m.stable = false; std::ofstream(m.guard, std::ios::trunc) << 1; }
        };
        m.own = std::make_unique<OwnStation>(std::move(env), m.radio->code);
        say("codigo de radio del juego encontrado");
    }
    if (!m.game->wheel_face(m.now, name, icon)) return;
    const auto st = m.own->poll(m.now, name, icon);
    m.game->also_ours(m.own->station());
    if (st == OwnStation::State::Failed) give_up("no se pudo anadir");
}

void VISE_CALL on_tick(void* user, double dt) {
    auto& m = *static_cast<Mod*>(user);
    m.now += dt > 0 && dt < 1 ? dt : 0.016;
    if (m.breaker.open(m.now)) { // apartado: solo termina de devolver la radio original
        if (m.now >= m.next_idle) { m.next_idle = m.now + 0.25; m.app->idle_tick(m.now); }
        return;
    }
    try {
        if (!m.stable && m.now > 60 && m.now > m.wheel_until) {
            m.stable = true;
            m.app->background([g = m.guard] { std::error_code ec; std::filesystem::remove(g, ec); });
        }
        check_conflicts(m);
        step_wheel(m);
        m.app->set_window(m.overlay && !m.overlay->failed());
        m.app->tick(m.now, m.input->poll(m.now, m.app->menu_open(), m.app->typing()));
        if (m.overlay && m.app->wants_overlay()) m.overlay->wake();
        m.breaker.ok();
    } catch (const std::exception& e) {
        on_error(m, e.what());
    } catch (...) {
        on_error(m, "Error desconocido");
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
    if (!g_only.take()) { log(host, VISE_LOG_ERROR, "Ya hay otra copia de Vice Audio en marcha; esta no se activa"); return VISE_ERR_ALREADY_REGISTERED; }
    struct Undo { ~Undo() { if (!g_mod) g_only.drop(); } } undo;
    try {
        auto m = std::make_unique<Mod>();
        m->host = host;
        const auto data = plugin_dir() / L"ViceAudio";
        std::error_code ec;
        std::filesystem::create_directories(data, ec);
        m->guard = data / "arranque.tmp";
        const bool safe = StartGuard(m->guard).safe_mode();
        if (safe) log(host, VISE_LOG_WARN, "Los dos ultimos arranques acabaron mal: modo seguro, sin ventana, Spotify ni rueda, y con la emisora apagada. El siguiente sera normal");
        Config cfg;
        Config::load(data / "vice-audio.ini", cfg);
        m->game = std::make_unique<ViseAdapter>(host, get_game_ui, ViseAdapter::Options{cfg.native_notices, cfg.station_name});
        const bool spotify = cfg.spotify_enabled && !safe;
        m->app = std::make_unique<App>(data, *m->game, spotify ? make_system_media_control() : nullptr,
            App::Options{true, safe, owed_before(),
                         [](int owed) { const wchar_t v[] = {wchar_t(L'0' + owed), 0}; SetEnvironmentVariableW(kOwed, owed ? v : nullptr); },
                         clipboard_text, open_in_spotify, safe ? nullptr : &g_interop, [host](const std::string& l) { log(host, VISE_LOG_INFO, l); }},
            // Aunque Spotify esté desactivado, si quedó un volumen apuntado hay que devolverlo.
            spotify || (!safe && std::filesystem::exists(data / "spotify-volumen.txt", ec)) ? make_system_level_control(data / "spotify-volumen.txt") : nullptr);
        if (!safe && cfg.own_station != Config::OwnStation::Off) {
            m->own_mode = cfg.own_station;
            m->replace = cfg.own_station == Config::OwnStation::Replace;
            m->radio = std::make_shared<RadioScan>();
        }
        m->input = std::make_unique<InputReader>(cfg);
        if (cfg.ui_window && !safe) m->overlay = std::make_unique<Overlay>([a = m->app.get()] { return a->view(); });
        std::string other;
        try { other = find_other_radio_mod(); } catch (...) {} // se repite a los pocos segundos
        apply_scan(*m, other); // antes del primer fotograma: no competir ni un instante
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
    g_interop.close();
    // VISE rechaza las nativas en este punto: si la radio original está apagada por el mod, la marca kOwed
    // hace que la devuelva la instancia siguiente.
    const std::filesystem::path guard = g_mod->guard;
    g_mod->game->phone_let_go();
    g_mod->input.reset();
    std::shared_ptr<Mod> dying(std::move(g_mod));
    // Un controlador de audio o el servicio multimedia colgados no pueden congelar el juego.
    bool closed = false;
    try {
        closed = run_bounded([d = std::move(dying)]() mutable {
            d->overlay.reset();
            d->app->shutdown();
            d.reset();
        }, std::chrono::milliseconds(2500));
    } catch (...) { // no se pudo crear el hilo: se cierra aquí mismo al salir
        closed = true;
    }
    if (!closed) {
        HMODULE self = nullptr; // el código debe seguir en memoria mientras ese hilo exista
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&plugin_dir), &self);
        log(host, VISE_LOG_WARN, "El cierre tarda demasiado; termina en segundo plano");
    }
    std::error_code ec;
    std::filesystem::remove(guard, ec);
    g_only.drop();
    log(host, VISE_LOG_INFO, "Cerrado");
}

extern "C" __declspec(dllexport) int32_t VICE_MUSIC_CALL vice_music_get_api(uint32_t version, vice_music_api_v1* out) {
    if (!out || out->size < sizeof *out) return VICE_MUSIC_BAD_ARGUMENT;
    if (version != VICE_MUSIC_API_VERSION) return VICE_MUSIC_BAD_VERSION;
    *out = {sizeof *out, VICE_MUSIC_API_VERSION, VA_VERSION, api_state, api_command, api_quiet, api_host_ui};
    return VICE_MUSIC_OK;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID reserved) {
    // Si el proceso termina sin aviso, los hilos ya no existen: destruirlos aquí lo colgaría.
    if (reason == DLL_PROCESS_DETACH && reserved) {
        if (g_mod) DeleteFileW(g_mod->guard.c_str()); // salida normal del juego, no un fallo
        (void)g_mod.release();
    }
    return TRUE;
}
