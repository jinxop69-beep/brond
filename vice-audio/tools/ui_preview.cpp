// Guarda en PNG el menú y el aviso con el mismo código de dibujo que usa el mod.
#include "ui/overlay_win.h"
#include <cstdio>
using namespace va;
int wmain(int argc, wchar_t** argv) {
    const std::filesystem::path dir = argc > 1 ? argv[1] : L".";
    View v;
    v.menu = v.active = v.playing = true;
    v.station = "Vice Audio"; v.title = "Océano de neón"; v.artist = "Artista de ejemplo";
    v.position = 83; v.duration = 214; v.hint = "3 de 42"; v.selected = 2;
    v.rows = {{"Emisora", "Encendida", -1, true}, {"Pausar / cambiar canción", "", -1, true}, {"Volumen", "80 %", 0.8f, true},
              {"Fuente", "Música local", -1, true}, {"Orden aleatorio", "Sí", -1, true}, {"Al salir del coche", "Sigue en el coche", -1, true},
              {"Audio espacial", "Sí", -1, true}, {"Volver a buscar música", "", -1, false}, {"Cerrar", "", -1, false}};
    bool ok = true;
    for (auto [w, h] : {std::pair{1920, 1080}, {2560, 1440}, {3840, 2160}}) ok &= render_view_png(v, w, h, dir / ("menu-" + std::to_string(h) + "p.png"));
    v.selected = 5; v.source = Source::Spotify; v.playing = false; v.duration = 0; v.title = "Un título larguísimo que no cabe de ninguna manera en el panel";
    ok &= render_view_png(v, 1920, 1080, dir / "menu-largo.png");
    v.menu = false; v.toast = v.playing = true; v.title = "Océano de neón";
    ok &= render_view_png(v, 1920, 1080, dir / "aviso-1080p.png");
    std::printf("%s\n", ok ? "ok" : "error");
    return !ok;
}
