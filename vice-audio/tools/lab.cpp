// Prueba el sonido sin el juego: vice-audio-lab.exe "C:\Mi música"
// vice-audio-lab.exe --restaurar-volumen <carpeta de datos>: devuelve a Spotify el volumen que tenía en Windows si el
// juego se cerró de golpe. Salida: 0 hecho o nada pendiente, 3 Spotify no está abierto, 4 Windows no responde.
// Simula bajarse del coche, abrir la puerta, rodearlo y alejarse. Usa el mismo motor que el mod.
#include "audio/engine.h"
#include "media/level.h"
#include <cstdio>
#include <thread>
using namespace va;

static int run(const std::filesystem::path& dir) {
    Engine e;
    Config cfg;
    e.set_library(dir);
    e.set_volume(0.8f);
    e.set_target(interior(cfg));
    e.set_playing(true);
    const char* stage = "";
    Listener l;
    for (double t = 0; t < 32; t += 0.016) {
        Cabin c;
        Vec3 car{2.5f, 0, 0};
        const char* now;
        AcousticTarget a;
        if (t < 6) { now = "Dentro del coche"; a = interior(cfg); }
        else {
            if (t < 11) now = "Fuera, todo cerrado, coche a tu derecha";
            else if (t < 16) { now = "Puerta abierta"; c.door[0] = 1; }
            else if (t < 24) { now = "Giras alrededor"; c.door[0] = 1; l.yaw = float((t - 16) / 8 * 6.2832); }
            else { now = "Te alejas hasta 45 m"; c.door[0] = 1; l.yaw = 0; car = {2.5f, float((t - 24) * 6), 0}; }
            a = exterior(cfg, c, l, car);
        }
        if (now != stage) { stage = now; std::printf("%4.0f s  %s\n", t, stage); std::fflush(stdout); }
        e.set_target(a);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        if (t > 2 && t < 2.017) {
            const auto s = e.status();
            if (!s.error.empty()) { std::printf("Error: %s\n", s.error.c_str()); return 1; }
            std::printf("        %s - %s\n", s.track.title.c_str(), s.track.artist.c_str());
        }
    }
    std::printf("Cortes de audio: %llu\n", static_cast<unsigned long long>(e.underruns()));
    return 0;
}

#ifdef _WIN32
#include <windows.h>
int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    if (argc == 3 && std::wstring_view(argv[1]) == L"--restaurar-volumen") {
        const std::filesystem::path note = std::filesystem::path(argv[2]) / "spotify-volumen.txt";
        std::error_code ec;
        if (!std::filesystem::exists(note, ec)) return 0;
        try { return restore_levels(*make_mixer_backend(), note) ? 0 : 3; } catch (...) { return 4; }
    }
#else
int main(int argc, char** argv) {
#endif
    if (argc < 2) { std::printf("Uso: vice-audio-lab <carpeta con musica>\n"); return 2; }
    return run(argv[1]);
}
