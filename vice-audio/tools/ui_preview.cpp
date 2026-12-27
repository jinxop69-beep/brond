// Guarda en PNG la interfaz con el mismo código que usa el mod: la aplicación, su navegación y el dibujo son los de
// verdad; el juego y Spotify, simulados. Uso: va_ui_preview <carpeta de salida>
#include "core/app.h"
#include "core/cover.h"
#include "core/text.h"
#include "ui/overlay_win.h"
#include <cstdio>
#include <fstream>
#include <thread>
#include <windows.h>
using namespace va;
namespace fs = std::filesystem;

namespace {
struct Game final : GameAdapter {
    GameState s;
    GameState poll(double, const Handle&, const Demand&) override { return s; }
    void set_game_radio(bool on) override { s.game_radio_on = on; }
    bool notice(std::string_view, std::string_view) override { return false; }
    void hold_menu_controls(bool, bool) override {}
};
struct Volume final : LevelControl {
    void set(const LevelGoal&, bool) override {}
    void release() override {}
    bool ready() const override { return true; }
};
struct Spotify final : MediaControl {
    MediaStatus& s;
    explicit Spotify(MediaStatus& x) : s(x) {}
    void status(MediaStatus& o) override { o = s; }
    void set_goal(MediaGoal, bool) override {}
    void user_play(bool) override {}
    void skip(bool) override {}
};

std::string bytes(uint32_t v, int n) { std::string s; while (n--) s += char(v >> (8 * n)); return s; }
void u32(std::ofstream& o, uint32_t v) { o.write(reinterpret_cast<const char*>(&v), 4); }

// Un MP3 no se puede generar aquí, pero un WAV en silencio sí; título y artista van en el nombre.
void song(const fs::path& p, int seconds) {
    fs::create_directories(p.parent_path());
    const uint32_t n = uint32_t(seconds) * 8000;
    std::ofstream o(p, std::ios::binary);
    o << "RIFF"; u32(o, 36 + n); o << "WAVEfmt "; u32(o, 16); u32(o, 0x00010001); u32(o, 8000); u32(o, 8000); u32(o, 0x00080001); o << "data"; u32(o, n);
    o << std::string(n, char(0x80));
}

// Una carátula propia de ejemplo: un degradado en PNG sin comprimir.
void cover(const fs::path& p, int shift) {
    constexpr int side = 128;
    std::string raw;
    for (int y = 0; y < side; ++y) {
        raw += '\0';
        for (int x = 0; x < side; ++x) {
            const bool sun = (x - 64) * (x - 64) + (y - 58) * (y - 58) < 900 && (y < 58 || y % 8 < 5);
            raw += char(sun ? 255 : 40 + y); raw += char(sun ? 150 + y / 2 - shift : 24 + (x + shift) / 4); raw += char(sun ? 90 + shift : 96 + x / 3);
        }
    }
    uint32_t a = 1, b = 0;
    for (char c : raw) { a = (a + uint8_t(c)) % 65521; b = (b + a) % 65521; }
    std::string z("\x78\x01", 2);
    for (size_t i = 0; i < raw.size(); i += 65535) {
        const auto n = uint32_t(std::min<size_t>(65535, raw.size() - i));
        z += char(i + n >= raw.size()); z += char(n); z += char(n >> 8); z += char(~n); z += char(~n >> 8);
        z += raw.substr(i, n);
    }
    z += bytes(b << 16 | a, 4);
    const auto chunk = [](const std::string& t, const std::string& d) {
        uint32_t c = ~0u;
        for (char ch : t + d) { c ^= uint8_t(ch); for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
        return bytes(uint32_t(d.size()), 4) + t + d + bytes(~c, 4);
    };
    std::ofstream(p, std::ios::binary) << std::string("\x89PNG\r\n\x1a\n", 8) << chunk("IHDR", bytes(side, 4) + bytes(side, 4) + std::string("\x08\x02\0\0\0", 5)) << chunk("IDAT", z) << chunk("IEND", "");
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    const fs::path out = argc > 1 ? argv[1] : L".", data = out / "datos-de-ejemplo";
    std::error_code ec;
    fs::remove_all(data, ec);
    const char* songs[] = {"Costa Serena - Océano de neón", "Costa Serena - Luces de Ocean Beach", "Marea Alta - Autopista 88", "Marea Alta - Medianoche en el puente", "Los Flamencos - Calor de agosto",
                           "Los Flamencos - Sin prisa", "Vera Montes - Palmeras", "Vera Montes - Última llamada", "Radio Pantano - Mosquitos", "Radio Pantano - Lluvia tropical", "Nina Coral - Dos vasos", "Nina Coral - Carretera al sur"};
    int k = 0;
    for (const char* s : songs) song(data / "music" / (k < 6 ? "Noche" : "Tarde") / path_from_utf8(std::string(s) + ".wav"), 150 + 13 * k), ++k;
    cover(data / "music/Noche/cover.png", 0);
    cover(data / "music/Tarde/cover.png", 80);
    std::ofstream(data / path_from_utf8("music/Conducción nocturna.m3u8"), std::ios::binary) << "Noche/Costa Serena - Océano de neón.wav\nNoche/Marea Alta - Autopista 88.wav\nTarde/Nina Coral - Carretera al sur.wav\n";
    std::ofstream(data / "music/Playa.m3u8", std::ios::binary) << "Tarde/Vera Montes - Palmeras.wav\n";
    std::ofstream(data / "music/Favoritos.m3u8", std::ios::binary) << "Noche/Costa Serena - Océano de neón.wav\nTarde/Vera Montes - Palmeras.wav\nTarde/Nina Coral - Dos vasos.wav\n";
    {
        const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        std::vector<Played> h;
        for (int i = 0; i < 6; ++i) h.push_back({data / "music" / (i < 6 ? "Noche" : "Tarde") / path_from_utf8(std::string(songs[5 - i]) + ".wav"), now - 400 * (i + 1) * (i + 1)});
        write_history(data / "historial.txt", h);
    }
    std::ofstream(data / "spotify-accesos.txt", std::ios::binary) << "spotify:playlist:aaaaaaaaaaaaaaaaaaaaa1 Para conducir\nspotify:album:aaaaaaaaaaaaaaaaaaaaa2 Disco del verano\nspotify:artist:aaaaaaaaaaaaaaaaaaaaa3 Mi grupo\nspotify:playlist:aaaaaaaaaaaaaaaaaaaaa4 Correr por la playa\n";
    Game game;
    game.s.ready = game.s.in_vehicle = true;
    game.s.vehicle = {1, 1};
    MediaStatus sp;
    App app(data, game, std::make_unique<Spotify>(sp), {false, false, 0, {}}, std::make_unique<Volume>());
    double t = 100;
    bool ok = true;
    const auto wait = [&](auto f) { for (int i = 0; i < 400 && !f(); ++i) { app.tick(t += 0.1, {}); Sleep(5); } ok &= bool(f()); };
    const auto run = [&](Input in = {}) { app.tick(t += 0.12, in); app.tick(t += 0.12, {}); };
    const auto key = [&](Nav n, int times = 1) { while (times--) { Input i; i.nav = n; run(i); } };
    const auto tab = [&](int n) { while (app.view().tab != n) key(Nav::TabNext); };
    const auto on = [&](const std::string& label) {
        for (int i = 0; i < 60; ++i) {
            const View v = app.view();
            const int at = v.selected - v.first;
            if (at >= 0 && at < int(v.rows.size()) && v.rows[size_t(at)].label == label) return;
            key(at >= 0 && at < int(v.rows.size()) && v.rows[size_t(at)].half && i % 2 == 0 ? Nav::Right : Nav::Down);
        }
        ok = false;
        std::printf("no está: %s\n", label.c_str());
    };
    const auto shot = [&](const char* name, int h = 1440) { run(); ok &= render_view_png(app.view(), h * 16 / 9, h, out / (std::string(name) + "-" + std::to_string(h) + "p.png")); };
    const auto menu = [&] { Input i; i.menu = true; run(i); };

    wait([&] { return app.engine().status().has_track; });
    app.engine().set_shuffle(false);
    app.engine().play("Conducción nocturna", data / path_from_utf8("music/Noche/Costa Serena - Océano de neón.wav"));
    { Input i; i.toggle = true; run(i); }
    wait([&] { return app.engine().status().track.title == "Océano de neón"; });
    app.engine().seek(83);
    app.engine().enqueue(data / path_from_utf8("music/Tarde/Vera Montes - Palmeras.wav"), false);
    shot("aviso", 1080);
    menu();
    wait([&] { return app.view().cover != nullptr; });
    shot("inicio"); shot("inicio", 1080); shot("inicio", 2160);
    tab(1);
    for (char c : std::string("coral")) { Input i; i.typed = c; run(i); }
    wait([&] { return !app.engine().hits()->songs.empty() && app.view().total > 2; });
    shot("buscar");
    tab(2); shot("biblioteca");
    on("Canciones"); key(Nav::Accept); key(Nav::Down, 5); shot("canciones");
    key(Nav::Options); shot("opciones-cancion"); key(Nav::Back, 2);
    on("Playlists"); key(Nav::Accept); shot("playlists");
    on("Conducción nocturna"); key(Nav::Accept); shot("playlist"); key(Nav::Back);
    on("Nueva playlist"); key(Nav::Accept); shot("teclado"); key(Nav::Back, 2);
    on("Historial"); key(Nav::Accept); shot("historial"); key(Nav::Back);
    on("Cola"); key(Nav::Accept); shot("cola"); key(Nav::Back);
    tab(3); shot("sonando"); shot("sonando", 1080);
    tab(4); on("Al salir"); shot("ajustes");
    on("Según la situación"); key(Nav::Accept); on("Conversaciones"); shot("situaciones"); key(Nav::Back);
    key(Nav::Back);
    // Sobre el móvil del personaje, a pie con auriculares.
    game.s.in_vehicle = false; game.s.worn = 1; game.s.phone_open = true;
    const float rect[4] = {0.775f, 0.445f, 0.175f, 0.485f};
    std::copy(rect, rect + 4, game.s.phone_rect);
    for (int i = 0; i < 10; ++i) run();
    menu();
    wait([&] { return app.view().cover != nullptr; });
    tab(3); shot("movil-sonando"); shot("movil-sonando", 1080);
    tab(0); shot("movil-inicio");
    sp.available = sp.running = sp.playing = sp.can_seek = sp.can_shuffle = sp.can_repeat = true;
    sp.track = {"Título de ejemplo", "Artista de ejemplo", "Álbum de ejemplo"};
    sp.position = 61; sp.duration = 201;
    tab(4); on("Fuente"); key(Nav::Accept); tab(3); shot("movil-spotify");
    menu();
    game.s.phone_open = false; game.s.in_vehicle = true;
    for (int i = 0; i < 20; ++i) run();
    menu(); tab(3); shot("spotify-sonando");
    tab(0); shot("spotify-inicio");
    tab(2); on("Accesos"); key(Nav::Accept); shot("spotify-accesos");
    tab(1); for (int i = 0; i < 9; ++i) { Input b; b.typed = '\b'; if (!app.view().text.empty()) run(b); }
    for (char c : std::string("playa")) { Input i; i.typed = c; run(i); } key(Nav::Accept); shot("spotify-buscar");
    tab(4); on("Spotify en el mundo"); shot("spotify-ajustes");
    app.shutdown();
    fs::remove_all(data, ec);
    std::printf("%s\n", ok ? "ok" : "error");
    return !ok;
}
