// Carga el .asi real y lo recorre de principio a fin con el mundo simulado.
#include "fake_host.h"
#include "fake_radio.h"
#include <algorithm>
#include <chrono>
#include <thread>
#include <windows.h>

extern "C" { int client_steps(int on); int client_command(uint32_t, double); int client_hold(void); int client_after_unload(void); }

static int failures = 0;
#define CHECK(x) do { const bool ok = (x); std::printf("%s %s\n", ok ? "[ok]   " : "[FALLO]", #x); if (!ok) ++failures; } while (0)

static FakeWorld w;
static double worst = 0, total = 0;
static int ticks = 0;
static FakeRadio radio;
// Un "juego" con lo justo para que la búsqueda por patrones funcione de verdad: cabecera, código y a dónde salta.
static uint64_t fake_image(size_t size) {
    auto* b = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    IMAGE_DOS_HEADER d{}; d.e_magic = IMAGE_DOS_SIGNATURE; d.e_lfanew = 0x80; std::memcpy(b, &d, sizeof d);
    IMAGE_NT_HEADERS64 h{}; h.Signature = IMAGE_NT_SIGNATURE; h.FileHeader.NumberOfSections = 1; h.FileHeader.SizeOfOptionalHeader = sizeof h.OptionalHeader; std::memcpy(b + 0x80, &h, sizeof h);
    IMAGE_SECTION_HEADER s{}; s.VirtualAddress = 0x1000; s.Misc.VirtualSize = DWORD(size - 0x2000); s.Characteristics = IMAGE_SCN_MEM_EXECUTE; std::memcpy(b + 0x80 + sizeof h, &s, sizeof s);
    const auto rel = [&](size_t next, size_t to) { const int32_t r = int32_t(int64_t(to) - int64_t(next)); std::memcpy(b + next - 4, &r, 4); };
    const auto write = [&](size_t at, const char* p) { for (; *p; ) { if (*p == ' ' || *p == '?') { at += *p++ == '?'; continue; } char* e; b[at++] = uint8_t(std::strtoul(p, &e, 16)); p = e; } };
    const size_t slot = size - 0x800, code = 0x1000 + (size_t(1) << 20) - 20; // a caballo entre dos trozos de la búsqueda
    write(0x1100, kManagerPattern); rel(0x1107, slot);
    write(code, kBuildPattern); rel(code + 10, 0x1300); rel(code + 29, 0x1320);
    for (auto [at, f] : {std::pair{size_t(0x1300), uint64_t(uintptr_t(&FakeRadio::alloc))}, {size_t(0x1320), uint64_t(uintptr_t(&FakeRadio::build))}}) { b[at] = 0xFF; b[at + 1] = 0x25; std::memcpy(b + at + 6, &f, 8); }
    std::memcpy(b + slot, &radio.slot, 8);
    return uint64_t(uintptr_t(b));
}
static void (*pump)() = nullptr;
static std::vector<double> times;
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) { return DefWindowProcW(h, m, a, b); }
static void run(int ms) {
    for (int t = 0; t < ms; t += 16) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        const auto a = std::chrono::steady_clock::now();
        w.in_tick = true;
        if (w.tick) w.tick(w.user, 0.016);
        w.in_tick = false;
        if (pump) pump();
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count();
        worst = std::max(worst, us); total += us; ++ticks; times.push_back(us);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}
static void tap(BYTE vk) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = vk;
    SendInput(1, &i, sizeof i); run(96); // Wine tarda en reflejar el teclado; con 64 perdía alguna pulsación
    i.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &i, sizeof i); run(64);
}
static bool exists(const std::wstring& f) { return GetFileAttributesW(f.c_str()) != INVALID_FILE_ATTRIBUTES; }
static bool owed() { return GetEnvironmentVariableW(L"VICE_AUDIO_RADIO_OWED", nullptr, 0) != 0; }
static std::wstring owed_what() { wchar_t v[8] = {}; GetEnvironmentVariableW(L"VICE_AUDIO_RADIO_OWED", v, 8); return v; }
static HWND overlay() { return FindWindowW(L"ViceAudioOverlay", nullptr); }

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    SetConsoleOutputCP(CP_UTF8);
    WNDCLASSW c{};
    c.lpfnWndProc = proc; c.lpszClassName = L"Juego"; c.hInstance = GetModuleHandleW(nullptr);
    RegisterClassW(&c);
    HWND game = CreateWindowW(L"Juego", L"Juego", WS_POPUP | WS_VISIBLE, 0, 0, 1920, 1080, nullptr, nullptr, c.hInstance, nullptr);
    SetForegroundWindow(game);
    const HMODULE core = LoadLibraryW(L"vise_core.dll"); // el de mentira, junto a este programa
    CHECK(core != nullptr);
    if (!core) return 1;
    const auto phone = reinterpret_cast<void (*)(int32_t)>(reinterpret_cast<void*>(GetProcAddress(core, "fake_phone")));
    const auto claim = reinterpret_cast<uint32_t (*)()>(reinterpret_cast<void*>(GetProcAddress(core, "fake_claim")));
    const auto enter = reinterpret_cast<void (*)(int32_t)>(reinterpret_cast<void*>(GetProcAddress(core, "fake_enter")));
    const auto press = reinterpret_cast<void (*)(const char*)>(reinterpret_cast<void*>(GetProcAddress(core, "fake_press")));
    const auto line = reinterpret_cast<const char* (*)(int32_t)>(reinterpret_cast<void*>(GetProcAddress(core, "fake_line")));
    const auto clean = reinterpret_cast<int32_t (*)()>(reinterpret_cast<void*>(GetProcAddress(core, "fake_clean")));
    std::wstring guard = argv[1];
    guard = guard.substr(0, guard.find_last_of(L"\\/") + 1) + L"ViceAudio\\arranque.tmp";
    DeleteFileW((guard.substr(0, guard.find_last_of(L"\\/") + 1) + L"sesion.txt").c_str()); // si no, seguiría por donde acabó la prueba anterior
    w.in_tick = false;
    for (int round = 0; round < 3; ++round) { // cargar, descargar y volver a cargar
        if (round == 2) { // el mismo complemento, con el nombre de otro mod y en plugins\, hace de rival
            const std::wstring dir = guard.substr(0, guard.find(L"ViceAudio\\arranque.tmp")) + L"plugins";
            CreateDirectoryW(dir.c_str(), nullptr);
            CHECK(CopyFileW(argv[1], (dir + L"\\spotify_radio.asi").c_str(), FALSE));
            CHECK(LoadLibraryW((dir + L"\\spotify_radio.asi").c_str()) != nullptr);
        }
        const std::wstring ini = guard.substr(0, guard.find_last_of(L"\\/") + 1) + L"vice-audio.ini";
        CHECK(WritePrivateProfileStringW(L"radio", L"wheel_plays", L"last", ini.c_str())); // aquí no hay Spotify
        if (round == 1) { // ahora sí hay dónde añadir la emisora propia
            w.image_size = 3 << 20;
            w.image = fake_image(size_t(w.image_size));
            pump = [] { if (radio.get<uint8_t>(0x978)) radio.sort(true); };
        }
        CHECK(WritePrivateProfileStringW(L"ui", L"phone_native", round == 1 ? L"true" : L"false", ini.c_str()));
        HMODULE m = LoadLibraryW(argv[1]);
        CHECK(m != nullptr);
        if (!m) return 1;
        auto init = reinterpret_cast<vise_plugin_entry_fn>(reinterpret_cast<void*>(GetProcAddress(m, "vise_plugin_init")));
        auto stop = reinterpret_cast<vise_plugin_shutdown_fn>(reinterpret_cast<void*>(GetProcAddress(m, "vise_plugin_shutdown")));
        CHECK(init && stop);
        vise_plugin_info_v1 info{};
        if (round == 0) {
            w.build = "9.9.9.9";
            CHECK(init(&w.api, &info) == VISE_ERR_NOT_SUPPORTED && !w.tick);
            w.build = "1.0.2.1";
        }
        CHECK(init(&w.api, &info) == VISE_OK);
        CHECK(info.abi_major == 1 && info.name.len == 10);
        CHECK(exists(guard));
        CHECK(!overlay()); // la ventana no existe hasta que hace falta
        CHECK(round == 0 || !w.radio_on);
        run(400);
        CHECK(client_steps(-1) == 0);
        if (round == 2) { // una segunda copia no arranca ni estropea la primera
            const HMODULE twin = GetModuleHandleW(L"spotify_radio.asi");
            const auto again = reinterpret_cast<vise_plugin_entry_fn>(reinterpret_cast<void*>(GetProcAddress(twin, "vise_plugin_init")));
            vise_plugin_info_v1 other{};
            CHECK(again && again(&w.api, &other) == VISE_ERR_ALREADY_REGISTERED && w.tick);
        }
        if (round == 0) {
            tap(VK_F3);
            run(300);
            CHECK(w.radio_off_calls > 0 && !w.radio_on);
            CHECK(client_steps(1) == 0);
            CHECK(client_command(8, 0) == 0); // abrir y cerrar Vice Music desde otro mod
            run(500);
            CHECK(overlay() && IsWindowVisible(overlay()));
            CHECK(client_command(9, 0) == 0);
            run(800);
            CHECK(!IsWindowVisible(overlay()));
            tap(VK_F6);
            run(700);
            CHECK(w.disabled > 0);
            HWND o = overlay();
            CHECK(o && IsWindowVisible(o));
            const LONG ex = o ? GetWindowLongW(o, GWL_EXSTYLE) : 0;
            CHECK((ex & (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOPMOST)) == (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOPMOST));
            CHECK(GetForegroundWindow() == game);
            RECT panel{};
            CHECK(GetWindowRect(o, &panel) && panel.right <= 1920 && panel.bottom <= 1080 && panel.bottom - panel.top > (panel.right - panel.left) * 3 / 2); // con forma de móvil
            tap(VK_NEXT); // Buscar: se escribe con el teclado
            run(250);
            tap(VK_RETURN); run(120); // Intro empieza a escribir
            const int before = w.disabled;
            for (int k : {int('A'), int('Z'), VK_BACK, VK_BACK}) { tap(k); run(60); }
            CHECK(w.disabled > before);
            CHECK(IsWindowVisible(overlay())); // borrar letras no cierra el panel
            for (int i = 0; i < 4; ++i) { tap(VK_NEXT); run(120); } // el resto de páginas, y de vuelta a Inicio
            tap(VK_DOWN);
            run(400);
            tap(VK_BACK);
            run(800);
            CHECK(!IsWindowVisible(overlay()));
            { // la tecla que cierra: mientras siga pulsada, y al soltarla, el juego no puede disparar ni saltar
                const uint32_t attack = 0x07CE1E61u; // INPUT_ATTACK, calculado aparte
                const auto key = [](BYTE vk, bool on) { INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = vk; i.ki.dwFlags = on ? 0 : KEYEVENTF_KEYUP; SendInput(1, &i, sizeof i); };
                tap(VK_F6); run(400);
                CHECK(IsWindowVisible(overlay()) && w.locked[attack] > 0);
                key(VK_BACK, true); run(900);
                CHECK(!IsWindowVisible(overlay()));
                int n0 = w.locked[attack]; run(200); CHECK(w.locked[attack] > n0);
                key(VK_BACK, false); run(500);
                n0 = w.locked[attack]; run(300); CHECK(w.locked[attack] == n0); // y después lo recupera todo
            }
            DWORD_PTR ignored = 0; // oculta debe seguir atendiendo a Windows; en 0.1.0 no lo hacía
            CHECK(overlay() && SendMessageTimeoutW(overlay(), WM_NULL, 0, 0, SMTO_BLOCK, 1000, &ignored));
            std::puts("marca: dentro"); std::fflush(stdout);
            run(2500);
            w.in_vehicle = false; w.car[0] = 6; // el coche queda a la derecha
            run(2500);
            w.door_fl = 1;
            run(2000);
            w.car[0] = 100;
            run(4500);
            int extra = 0; // el aviso de una canción nueva la reabre y vuelve a contar
            while (overlay() && extra < 16000) { run(250); extra += 250; }
            std::printf("ventana destruida, espera extra %d ms\n", extra);
            CHECK(!overlay()); // a los 10 s sin uso se destruye
        }
        if (round == 1) { // sintonizarla en la rueda la enciende; sintonizar otra la apaga
            w.in_vehicle = true; run(1500);
            CHECK(radio.built == 1 && radio.get<uint32_t>(0x840) == 142 && radio.get<uint32_t>(0x964) == 23 && radio.key(22) == kMine);
            tap(VK_F3); run(3000); // apagada
            w.radio_on = true; w.station = 0xA1; run(5000);
            const int offs = w.radio_off_calls;
            w.station = kMine; run(1000);
            CHECK(client_steps(1) == 0 && w.radio_on && w.radio_off_calls == offs); // la radio del juego sigue encendida, en una emisora que no emite nada
            CHECK(w.log.find("Emisora propia: anadida como") != std::string::npos);
            w.station = 0xA1; run(1000); CHECK(client_steps(0) == 0 && w.radio_on && w.radio_off_calls == offs);
            w.station = 0x8AA15692; run(1000); tap(VK_F3); run(400);
        }
        if (round == 1) { // la emisora sigue encendida de la vuelta anterior; al apagarla vuelve la original
            w.in_vehicle = true;
            run(1200);
            CHECK(!w.radio_on);
            tap(VK_F3);
            run(400);
            CHECK(w.radio_on && !owed());
            tap(VK_F3); // se descarga encendida: la siguiente vuelta hereda la deuda
            run(400);
            CHECK(owed_what() == L"1");
            w.dress(); // a pie, con los auriculares puestos y su propia radio sonando
            w.worn(0x2B6BA4B2, true);
            w.in_vehicle = false; w.radio_on = true;
            run(3500);
            CHECK(!w.radio_on && owed_what() == L"3");
            phone(1);
            run(200);
            tap(VK_F6);
            run(700);
            RECT q{};
            CHECK(overlay() && IsWindowVisible(overlay()) && GetWindowRect(overlay(), &q));
            CHECK(std::abs(q.right - q.left - 336) <= 2 && std::abs(q.left - 1488) <= 2 && claim() != 0); // justo sobre la pantalla del móvil
            tap(VK_RIGHT);
            phone(0);
            run(800);
            CHECK(claim() == 0);
            { RECT z{}; const HWND o = overlay(); if (o && IsWindowVisible(o)) { GetWindowRect(o, &z); std::printf("visible %ld,%ld %ldx%ld\n", z.left, z.top, z.right - z.left, z.bottom - z.top); } }
            CHECK(!IsWindowVisible(overlay()));
        }
        if (round == 1) { // el reproductor en la pantalla del propio móvil: sin ventana, y se descarga con ella abierta
            CHECK(clean() == 0 && std::string(line(0)).empty());
            phone(1); run(400);
            enter(0); run(100); enter(1); run(600);
            CHECK(std::string(line(0)) == "Siguiente canción" && std::string(line(1)) == "Cambiar opción");
            const std::string now = line(2);
            CHECK(now.find("Suena: ") == 0 || now.find("Pausa: ") == 0);
            press("PLUGIN_SCANNER"); run(700);
            CHECK(line(2) != now); // de sonar a pausa, o al revés
            press("RINGTONE"); run(400); CHECK(std::string(line(2)) == "Canción anterior");
            CHECK(!overlay() || !IsWindowVisible(overlay()));
            press("PLUGIN_SCANNER"); run(200); CHECK(client_steps(1) == 0);
        }
        if (round == 2) { // recarga con otro mod de radio: bloqueada, y la radio original vuelve sola
            w.in_vehicle = true;
            run(4000);
            CHECK(w.log.find("Conflicto con spotify_radio.asi") != std::string::npos);
            CHECK(w.radio_on && owed_what() == L"2"); // la de los auriculares espera a que vuelva a ir a pie
            w.in_vehicle = false;
            run(3500);
            CHECK(w.radio_on && !owed());
            w.in_vehicle = true;
            run(500);
            const int offs = w.radio_off_calls;
            tap(VK_F3);
            run(1500);
            CHECK(w.radio_on && w.radio_off_calls == offs);
        }
        if (round) CHECK(radio.built == 1 && radio.get<uint32_t>(0x840) == 142 && radio.get<uint16_t>(0x10) == 23); // una sola vez, aunque el complemento se recargue
        const int stray = w.stray;
        const auto a = std::chrono::steady_clock::now();
        CHECK(client_hold() == 1);
        stop(&w.api);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
        std::printf("cierre: %.0f ms\n", ms);
        CHECK(round != 1 || clean() == 1); // Ajustes, como estaba
        phone(0);
        CHECK(!exists(guard));
        CHECK(ms < 3000 && !w.tick && !overlay());
        CHECK(client_after_unload() == 1);
        CHECK(w.stray == stray); // ninguna nativa durante el cierre
        CHECK(owed() == (round < 2));
        CHECK(FreeLibrary(m));
    }
    CHECK(w.bad == 0);
    std::sort(times.begin(), times.end());
    std::printf("tick: mediana %.1f us, p99 %.0f us\n", times[times.size() / 2], times[times.size() * 99 / 100]);
    std::printf("tick: media %.1f us, peor %.0f us (%d ticks)\nregistro:\n%s", total / ticks, worst, ticks, w.log.c_str());
    std::printf("%d fallos\n", failures);
    return failures ? 1 : 0;
}
