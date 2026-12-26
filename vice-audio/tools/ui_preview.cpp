// Guarda en PNG el menú y el aviso con el mismo código de dibujo que usa el mod.
#include "ui/overlay_win.h"
#include <cstdio>
using namespace va;
int wmain(int argc, wchar_t** argv) {
    const std::filesystem::path dir = argc > 1 ? argv[1] : L".";
    View v;
    v.menu = v.active = v.playing = true;
    v.station = "Vice Audio"; v.title = "Océano de neón"; v.artist = "Artista de ejemplo";
    v.position = 83; v.duration = 214; v.selected = 2;
    v.tabs = {"Radio", "Listas", "Ajustes"};
    v.hint = "3 de 42";
    v.rows = {{"Emisora", "Encendida", -1, true}, {"Pausar / cambiar canción", "", -1, true}, {"Volumen", "80 %", 0.8f, true},
              {"Fuente", "Música local", -1, true}, {"Orden aleatorio", "Sí", -1, true}, {"Cerrar", ""}};
    bool ok = true;
    for (auto [w, h] : {std::pair{1920, 1080}, {2560, 1440}, {3840, 2160}}) ok &= render_view_png(v, w, h, dir / ("menu-" + std::to_string(h) + "p.png"));
    v.tab = 1; v.selected = 5; v.hint = "Aceptar: usar. Derecha: añadir esta canción. Izquierda: quitarla";
    v.rows = {{"Toda la música", "318"}, {"Rock", "42"}, {"Electrónica", "57"}, {"Conducción nocturna", "23", -1, true, true}, {"Lista 1", "12", -1, true},
              {"Una lista con un nombre muy largo", "incluida, 1204", -1, true}, {"Vieja", "8"}, {"Nueva lista con esta canción", ""}, {"Volver a buscar música", ""}};
    ok &= render_view_png(v, 2560, 1440, dir / "listas-1440p.png");
    v.tab = 2; v.selected = 3; v.hint = "Al sintonizarla suena Vice Audio. Izquierda: quitar";
    v.rows = {{"Al salir del coche", "Sigue en el coche", -1, true}, {"Audio espacial", "Sí", -1, true}, {"Callar en misiones", "Si hace falta", -1, true},
              {"Emisora en la rueda", "WKTT", -1, true}, {"Ocultar el menú solo", "12 s", -1, true}};
    v.source = Source::Spotify; v.playing = false; v.duration = 0; v.title = "Un título larguísimo que no cabe de ninguna manera en el panel";
    ok &= render_view_png(v, 2560, 1440, dir / "ajustes-1440p.png");
    v.menu = false; v.toast = v.playing = true; v.title = "Océano de neón";
    ok &= render_view_png(v, 1920, 1080, dir / "aviso-1080p.png");
    v.title = "Otro mod controla la radio"; v.artist = "Quita gta6-custom-radio.asi o Vice Audio"; v.playing = false;
    ok &= render_view_png(v, 1920, 1080, dir / "conflicto-1080p.png");
    std::printf("%s\n", ok ? "ok" : "error");
    return !ok;
}
