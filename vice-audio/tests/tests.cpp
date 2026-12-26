#include "core/app.h"
#include "core/conflict.h"
#include "core/recovery.h"
#include "miniaudio.h"
#include "core/text.h"
#include <cstdio>
#include <fstream>
#include <functional>
#include <thread>

using namespace va;
namespace fs = std::filesystem;

constexpr double kPi = 3.14159265358979323846;
static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("  FALLO %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

static fs::path tmp_dir(const char* name) {
    auto p = fs::temp_directory_path() / "vice-audio-tests" / name;
    fs::remove_all(p);
    fs::create_directories(p);
    return p;
}

static void write_wav(const fs::path& p, double seconds, double hz, float amp = 0.5f) {
    const uint32_t n = uint32_t(seconds * kRate), bytes = n * 4;
    std::ofstream o(p, std::ios::binary);
    auto u32 = [&](uint32_t v) { o.write(reinterpret_cast<char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { o.write(reinterpret_cast<char*>(&v), 2); };
    o << "RIFF"; u32(36 + bytes); o << "WAVEfmt "; u32(16); u16(1); u16(2); u32(kRate); u32(kRate * 4); u16(4); u16(16);
    o << "data"; u32(bytes);
    for (uint32_t i = 0; i < n; ++i) {
        const int16_t s = int16_t(std::sin(2 * kPi * hz * i / kRate) * amp * 32767);
        u16(uint16_t(s)); u16(uint16_t(s));
    }
}

static bool wait_for(const std::function<bool()>& f, int ms = 5000) {
    for (int i = 0; i < ms; ++i) {
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

struct Level { float rms_l, rms_r, max_step, peak; };
static float g_last = 0;
static Level pull(Engine& e, size_t frames) {
    std::vector<float> b(960);
    double l = 0, r = 0;
    Level v{};
    for (size_t done = 0; done < frames; done += 480) {
        if (e.playing()) wait_for([&] { return e.buffered() >= 480; }, 300);
        e.render(b.data(), 480);
        for (int i = 0; i < 480; ++i) {
            l += b[i * 2] * b[i * 2]; r += b[i * 2 + 1] * b[i * 2 + 1];
            v.max_step = std::max(v.max_step, std::fabs(b[i * 2] - g_last));
            v.peak = std::max(v.peak, std::fabs(b[i * 2]));
            g_last = b[i * 2];
        }
    }
    v.rms_l = float(std::sqrt(l / double(frames))); v.rms_r = float(std::sqrt(r / double(frames)));
    return v;
}

struct FakeGame : GameAdapter {
    GameState s;
    int radio_calls = 0, notices = 0, holds = 0;
    bool accept_notice = false, stubborn = false, last_need = false;
    std::string last_notice;
    GameState poll(double, const Handle&, bool need) override { last_need = need; return s; }
    void set_game_radio(bool on) override { ++radio_calls; if (!stubborn) s.game_radio_on = on; }
    bool notice(std::string_view, std::string_view b) override { ++notices; last_notice = b; return accept_notice; }
    void hold_menu_controls() override { ++holds; }
};

// Reproductor simulado gobernado por el MediaPilot real; cada fotograma son 0,05 s.
struct FakeMedia : MediaControl {
    MediaStatus& s; std::vector<MediaCommand>& log; bool& enabled;
    MediaPilot pilot;
    double t = 0;
    FakeMedia(MediaStatus& a, std::vector<MediaCommand>& b, bool& c) : s(a), log(b), enabled(c) {}
    void status(MediaStatus& out) override { s.user_paused = pilot.user_paused(); out = s; }
    void set_goal(MediaGoal g, bool watch) override {
        t += 0.05;
        enabled = watch || g != MediaGoal::Off;
        pilot.set_goal(g, t);
        const auto o = pilot.step(s, t);
        if (o == MediaPilot::Order::None) return;
        log.push_back(o == MediaPilot::Order::Play ? MediaCommand::Play : MediaCommand::Pause);
        s.playing = o == MediaPilot::Order::Play;
    }
    void user_play(bool on) override { pilot.user_play(on, t); }
    void skip(bool f) override { log.push_back(f ? MediaCommand::Next : MediaCommand::Prev); pilot.skipped(t); }
};

static void test_config() {
    auto d = tmp_dir("config");
    Config c;
    c.volume = 0.35f; c.active = true; c.exit_mode = ExitMode::Follow; c.key_next = 'N'; c.station_name = "Ñandú FM"; c.source = Source::Spotify;
    CHECK(c.save(d / "a.ini"));
    Config r;
    CHECK(Config::load(d / "a.ini", r));
    CHECK(r.serialize() == c.serialize());
    CHECK(!fs::exists(d / "a.ini.tmp"));
    fs::create_directories(d / "ocupado/x"); // un destino que no se puede sustituir: falla sin dejar restos
    CHECK(!c.save(d / "ocupado") && fs::exists(d / "ocupado/x") && !fs::exists(d / "ocupado.tmp"));
    auto bad = Config::parse("\xEF\xBB\xBF[radio]\r\nvolume=99\r\ncrossfade_ms=nan\r\nbasura\r\n=\r\n[spatial]\nmin_distance=80\nmax_distance=1\n[input]\nmenu=F99\n");
    CHECK(bad.volume == 1 && bad.max_distance > bad.min_distance && bad.key_menu == 0x75);
    CHECK(!Config::load(d / "no.ini", r) && r.volume == Config{}.volume);
    CHECK(parse_key("f12") == 0x7B && parse_key("none") == 0 && parse_key("zz") == -1);
}

static void test_text() {
    CHECK(sanitize_utf8("a\xFF" "b") == "a\xEF\xBF\xBD" "b");
    CHECK(sanitize_utf8("ok\xE2\x82") == "ok\xEF\xBF\xBD\xEF\xBF\xBD");
    CHECK(sanitize_utf8("\xC0\xAF").find('/') == std::string::npos);
    CHECK(sanitize_utf8("ñññ", 5) == "ññ");
    CHECK(utf16_to_utf8(std::string_view("\x3D\xD8\x00\xDE", 4), false) == "\xF0\x9F\x98\x80");
}

static void test_tags() {
    auto d = tmp_dir("tags");
    auto frame = [](const char* id, std::string body) {
        std::string s(id);
        const size_t n = body.size();
        s += char(n >> 24); s += char(n >> 16); s += char(n >> 8); s += char(n); s += '\0'; s += '\0';
        return s + body;
    };
    std::string body = frame("APIC", std::string(300000, 'x')) + frame("TIT2", std::string("\x01\xFF\xFE" "A\0\xF1\0", 7)) + frame("TPE1", std::string("\0Beyonc\xE9", 8));
    const size_t n = body.size();
    std::string h = "ID3"; h += '\x03'; h += '\0'; h += '\0';
    h += char(n >> 21 & 127); h += char(n >> 14 & 127); h += char(n >> 7 & 127); h += char(n & 127);
    std::ofstream(d / "x.mp3", std::ios::binary) << h << body;
    auto t = read_tags(d / "x.mp3");
    CHECK(t.title == "Añ" && t.artist == "Beyoncé");
    write_wav(d / "Artista - Tema.wav", 0.1, 440);
    t = read_tags(d / "Artista - Tema.wav");
    CHECK(t.title == "Tema" && t.artist == "Artista");
    // Entradas corruptas: ni excepciones ni lecturas fuera de rango (se ejecuta también con ASan).
    std::mt19937 rng(7);
    for (int i = 0; i < 1500; ++i) {
        const char* ext[] = {"mp3", "flac", "ogg"};
        const char* magic[] = {"ID3\x03", "fLaC", "OggS"};
        std::string s(magic[i % 3], 4);
        for (int k = int(rng() % 300); k > 0; --k) s += char(rng() % 4 ? rng() % 8 : rng());
        auto p = d / (std::string("f.") + ext[i % 3]);
        std::ofstream(p, std::ios::binary) << s;
        read_tags(p); estimate_duration(p);
    }
    CHECK(true);
}

static void test_playlist() {
    std::vector<Track> v;
    for (int i = 0; i < 5; ++i) v.push_back({"t" + std::to_string(i), {}});
    Playlist p(1);
    CHECK(!p.current() && !p.next() && !p.prev());
    p.set_tracks(v);
    CHECK(p.current()->path == "t0" && p.prev()->path == "t4" && p.next()->path == "t0");
    p.next();
    p.set_shuffle(true);
    CHECK(p.current()->path == "t1");
    std::string last;
    for (int r = 0; r < 40; ++r) { std::string n = p.next()->path.string(); CHECK(n != last); last = n; }
    p.set_shuffle(false);
    CHECK(p.current()->path == last);
}

static void test_acoustics() {
    Config c;
    Listener l; // mira a +y; derecha = +x
    Cabin closed, open;
    open.door[0] = 1; open.window[0] = open.window[1] = true;
    CHECK(cabin_openness(closed) == 0);
    CHECK(cabin_openness(open) > 0.6f && cabin_openness(open) < 1);
    Cabin hood; hood.door[4] = 1;
    CHECK(cabin_openness(hood) == 0);
    float prev = 2;
    for (float d = 0; d < 60; d += 0.5f) {
        auto t = exterior(c, closed, l, {0, d, 0});
        CHECK(t.gain <= prev && t.gain >= 0);
        prev = t.gain;
    }
    CHECK(prev == 0);
    CHECK(exterior(c, closed, l, {0, c.max_distance - 0.01f, 0}).gain < 1e-5f);
    auto a = exterior(c, closed, l, {5, 0, 0}), b = exterior(c, open, l, {-5, 0, 0});
    CHECK(a.pan > 0.5f && b.pan < -0.5f && b.gain > a.gain && b.cutoff_hz > a.cutoff_hz * 3);
    l.yaw = float(kPi) / 2; // mira a -x; +y queda a la derecha
    CHECK(exterior(c, closed, l, {0, 5, 0}).pan > 0.5f);
    CHECK(exterior(c, closed, l, {NAN, 0, 0}).gain == 0);
    // La puerta del conductor se oye más desde su lado. Coche en el origen mirando a +y.
    l.yaw = 0;
    Cabin door; door.door[0] = 1;
    auto from = [&](float x, float y) { Listener o; o.pos = {x, y, 0}; return exterior(c, door, o, {0, 0, 0}, {0, 1, 0}); };
    CHECK(from(-6, 0).gain > from(6, 0).gain * 1.1f && from(-6, 0).cutoff_hz > from(6, 0).cutoff_hz * 1.3f);
    Cabin boot; boot.door[5] = 1;
    CHECK(cabin_openness(boot, 0, -1) > cabin_openness(boot, 0, 1));
    // Girar el coche mueve la puerta con él.
    Listener o; o.pos = {0, 6, 0};
    CHECK(exterior(c, door, o, {0, 0, 0}, {1, 0, 0}).gain > exterior(c, door, o, {0, 0, 0}, {-1, 0, 0}).gain * 1.1f);
    // Detrás del coche, la puerta izquierda abierta tira del sonido hacia la izquierda.
    o.pos = {0, -4, 0};
    CHECK(exterior(c, door, o, {0, 0, 0}, {0, 1, 0}).pan < -0.05f && std::fabs(exterior(c, closed, o, {0, 0, 0}, {0, 1, 0}).pan) < 1e-4f);
    // Detrás de la cámara, algo más apagado.
    CHECK(exterior(c, open, l, {0, -8, 0}).cutoff_hz < exterior(c, open, l, {0, 8, 0}).cutoff_hz * 0.8f);
    // Datos absurdos: siempre dentro de rango.
    std::mt19937 rng(3);
    auto any = [&] { const float v[] = {0, 1, -1, 1e-20f, 1e20f, 1e38f, NAN, INFINITY, 3, -40}; return v[rng() % 10]; };
    bool sane = true;
    for (int i = 0; i < 20000; ++i) {
        Cabin k; for (auto& d : k.door) d = any(); k.roof = any(); k.window[rng() % 4] = true;
        Listener q; q.pos = {any(), any(), any()}; q.yaw = any();
        auto t = exterior(c, k, q, {any(), any(), any()}, {any(), any(), any()});
        sane &= t.gain >= 0 && t.gain <= 1 && t.cutoff_hz >= 60 && t.cutoff_hz <= 20000 && t.pan >= -1 && t.pan <= 1 && t.width >= 0 && t.width <= 1;
    }
    CHECK(sane);
}

static void test_filter() {
    auto level = [](double hz, float fc) {
        SpatialProcessor p;
        p.set_target({1, fc, 0, 1});
        std::vector<float> b(kRate * 2);
        for (uint32_t i = 0; i < kRate; ++i) b[i * 2] = b[i * 2 + 1] = float(0.5 * std::sin(2 * kPi * hz * i / kRate));
        p.process(b.data(), kRate, 1);
        double e = 0;
        for (uint32_t i = kRate / 2; i < kRate; ++i) e += b[i * 2] * b[i * 2];
        return std::sqrt(e / (kRate / 2)) / (0.5 / std::sqrt(2));
    };
    CHECK(std::fabs(level(1000, 20000) - 1) < 0.01);
    CHECK(level(100, 480) > 0.95 && level(4800, 480) < 0.02);
}

static void test_engine() {
    auto d = tmp_dir("engine");
    write_wav(d / "1.wav", 1.5, 220);
    write_wav(d / "2.wav", 1.5, 330);
    std::ofstream(d / "3.mp3") << "esto no es audio";
    write_wav(d / "4.wav", 0.2, 440); // más corta que el fundido
    Engine e(false);
    e.set_crossfade_ms(500);
    e.set_library(d);
    e.set_volume(1);
    e.set_target({1, 20000, 0, 1});
    CHECK(wait_for([&] { return e.status().has_track; }));
    CHECK(e.status().track.title == "1" && e.status().count == 4 && std::fabs(e.status().duration - 1.5) < 0.01);
    CHECK(pull(e, 4800).peak == 0);
    e.set_playing(true);
    pull(e, 24000);
    auto a = pull(e, 24000);
    CHECK(std::fabs(a.rms_l - 0.3535f) < 0.03f);
    // Recorre toda la lista: encadena, salta el archivo roto y no hay chasquidos.
    std::string seen;
    uint32_t serial = 0;
    float step = 0, peak = 0;
    for (int i = 0; i < 80; ++i) {
        auto s = e.status();
        if (s.serial != serial) {
            // El tema de 0,2 s puede empezar y acabar entre dos lecturas: el contador lo delata.
            if (serial && s.serial == serial + 2) seen += '4';
            CHECK(!serial || s.serial <= serial + 2);
            serial = s.serial; seen += s.track.title;
        }
        auto v = pull(e, 4800);
        step = std::max(step, v.max_step); peak = std::max(peak, v.peak);
    }
    std::printf("  orden=%s paso máx=%.4f pico=%.3f vacíos=%llu\n", seen.c_str(), step, peak, (unsigned long long)e.underruns());
    CHECK(seen.find("1241") != std::string::npos);
    CHECK(step < 0.06f && peak <= 1);
    // Dos saltos seguidos, el segundo en pleno fundido.
    step = 0;
    for (int i = 0; i < 12; ++i) { e.next(); step = std::max(step, pull(e, 9600).max_step); }
    std::printf("  saltos encadenados: paso máx=%.4f\n", step);
    CHECK(step < 0.06f);
    // La pausa se funde y congela la posición.
    CHECK(wait_for([&] { return e.buffered() > 9600; })); // aquí se lee más rápido que en tiempo real
    e.set_playing(false);
    CHECK(pull(e, 9600).max_step < 0.06f);
    CHECK(pull(e, 4800).peak == 0);
    // Latido detenido: silencio automático.
    e.set_playing(true);
    pull(e, 24000);
    e.heartbeat();
    CHECK(pull(e, 4800).peak > 0.1f);
    std::this_thread::sleep_for(std::chrono::milliseconds(1600));
    pull(e, 9600);
    CHECK(pull(e, 4800).peak == 0);
    e.heartbeat();
    pull(e, 9600);
    CHECK(pull(e, 4800).peak > 0.1f);
    for (int i = 0; i < 200; ++i) i % 3 ? e.next() : e.prev(); // aluvión de órdenes
    e.set_library(tmp_dir("vacia"));
    CHECK(wait_for([&] { auto s = e.status(); return !s.has_track && !s.error.empty() && !s.scanning; }));
    e.stop(); e.stop();
}

static void test_formats(const fs::path& fixtures) {
    if (!fs::exists(fixtures)) { std::printf("  (sin fixtures)\n"); ++failures; return; }
    for (const char* f : {"tone.mp3", "tone.flac", "tone.ogg"}) {
        auto d = tmp_dir("formats");
        fs::copy_file(fixtures / f, d / f);
        Engine e(false);
        e.set_crossfade_ms(0);
        e.set_library(d);
        e.set_volume(1);
        e.set_target({1, 20000, 0, 1});
        const bool ok = wait_for([&] { return e.status().has_track; });
        CHECK(ok);
        auto s = e.status();
        std::printf("  %s: \"%s\" / \"%s\" %.2f s\n", f, s.track.title.c_str(), s.track.artist.c_str(), s.duration);
        CHECK(s.track.title == "Tono de prueba" && s.track.artist == "Vice Audio");
        CHECK(std::fabs(s.duration - 2) < 0.1);
        e.set_playing(true);
        pull(e, 24000);
        CHECK(std::fabs(pull(e, 24000).rms_l - 0.3535f) < 0.04f);
    }
}

struct Rig {
    fs::path dir;
    FakeGame game;
    MediaStatus ms;
    std::vector<MediaCommand> log;
    bool media_on = false;
    std::unique_ptr<App> app;
    double now = 10;
    explicit Rig(const char* name, bool media = true) : dir(tmp_dir(name)) {
        fs::create_directories(dir / "music");
        write_wav(dir / "music/a.wav", 3, 220);
        write_wav(dir / "music/b.wav", 3, 330);
        game.s.ready = true;
        open(media);
    }
    App::Options opt{false, false, false, {}};
    void open(bool media = true) {
        app = std::make_unique<App>(dir, game, media ? std::make_unique<FakeMedia>(ms, log, media_on) : nullptr, opt);
        wait_for([&] { return app->engine().status().has_track; });
    }
    void run(double seconds, Input in = {}) {
        for (double t = 0; t < seconds; t += 0.05) { app->tick(now += 0.05, in); in = {}; }
    }
    void key(Nav n) { Input i; i.nav = n; run(0.05, i); }
    void select(int row) { while (app->view().selected != row) key(Nav::Down); }
    void tab(int n) { while (app->view().tab != n) key(Nav::TabNext); }
    void enter(uint64_t id) { game.s.in_vehicle = true; game.s.vehicle = {id, 1}; }
    void leave(float x = 0) { game.s.in_vehicle = false; game.s.source_ok = true; game.s.source_pos = {x, 0, 0}; }
    static Input toggle() { Input i; i.toggle = true; return i; }
    static Input menu() { Input i; i.menu = true; return i; }
};

static void test_app_radio() {
    Rig r("app1");
    r.enter(1);
    r.game.s.game_radio_on = true;
    r.run(1);
    CHECK(!r.app->engine().playing() && r.game.radio_calls == 0); // apagada: no toca nada del juego
    r.run(0.5, Rig::toggle());
    CHECK(r.app->config().active && !r.game.s.game_radio_on && r.app->engine().playing());
    pull(r.app->engine(), 24000);
    CHECK(r.app->engine().audible_level() > 0.7f);
    CHECK(r.app->view().toast);
    r.run(6);
    CHECK(!r.app->view().toast);
    // El jugador enciende una emisora original: Vice Audio cede.
    r.game.s.game_radio_on = true;
    r.run(0.2);
    CHECK(!r.app->config().active && r.game.s.game_radio_on);
    // Encender y apagar devuelve la radio original.
    r.run(0.5, Rig::toggle());
    CHECK(!r.game.s.game_radio_on);
    r.run(0.5, Rig::toggle());
    CHECK(r.game.s.game_radio_on);
    // Otro coche: el juego enciende su radio al entrar y debe volver a callarse.
    r.game.s.game_radio_on = false;
    r.run(0.5, Rig::toggle());
    r.run(6);
    r.leave(); r.run(1);
    r.enter(2); r.run(0.2);
    r.game.s.game_radio_on = true;
    r.run(1);
    CHECK(r.app->config().active && !r.game.s.game_radio_on);
    // Persistencia.
    r.app->shutdown();
    r.open();
    CHECK(r.app->config().active);
    // Una radio que no obedece no genera una orden por fotograma.
    r.game.stubborn = true; r.game.s.game_radio_on = true; r.game.radio_calls = 0;
    r.enter(3);
    r.run(4);
    CHECK(r.game.radio_calls >= 2 && r.game.radio_calls <= 12);
}

static void test_app_exit() {
    Rig r("app2");
    auto& e = r.app->engine();
    r.enter(1);
    r.run(0.5, Rig::toggle());
    pull(e, 24000);
    r.leave(4);
    r.run(0.2);
    CHECK(r.game.last_need);
    auto v = pull(e, 48000);
    CHECK(e.playing() && e.audible_level() > 0.05f && e.audible_level() < 0.5f && v.max_step < 0.06f);
    v = pull(e, 24000);
    CHECK(v.rms_r > v.rms_l * 1.3f); // el coche está a la derecha
    const float closed = e.audible_level();
    r.game.s.cabin.door[0] = 1;
    r.run(0.1); pull(e, 48000);
    CHECK(e.audible_level() > closed * 1.3f);
    r.leave(200); r.run(1); pull(e, 48000);
    CHECK(e.audible_level() < 0.001f);
    r.run(4);
    CHECK(!e.playing()); // lejos: deja de decodificar
    r.leave(4); r.run(0.2);
    CHECK(e.playing());
    r.game.s.source_ok = false; // destruido
    r.run(4);
    CHECK(!e.playing());
    r.app->config_for_tests().exit_mode = ExitMode::Follow; r.run(0.2);
    CHECK(e.playing());
    r.game.s.blocked = true; r.run(4);
    CHECK(!e.playing());
    r.game.s.blocked = false;
    r.app->config_for_tests().exit_mode = ExitMode::Pause; r.run(4);
    CHECK(!e.playing());
    r.game.s.ready = false; r.run(1);
    CHECK(!e.playing());
}

static void test_app_menu() {
    Rig r("app3");
    r.enter(1);
    r.run(0.1, Rig::menu());
    auto v = r.app->view();
    CHECK(v.menu && v.rows.size() == 6 && v.tabs.size() == 3 && r.game.holds > 0);
    r.key(Nav::Accept);
    CHECK(r.app->config().active);
    r.select(2);
    r.key(Nav::Left);
    CHECK(std::fabs(r.app->config().volume - 0.75f) < 1e-4f);
    for (int i = 0; i < 30; ++i) r.key(Nav::Right);
    CHECK(r.app->config().volume == 1);
    const auto serial = r.app->engine().status().serial;
    r.select(1);
    r.key(Nav::Right);
    CHECK(wait_for([&] { return r.app->engine().status().serial != serial; }));
    r.key(Nav::Accept);
    CHECK(!r.app->engine().playing());
    r.run(2);
    CHECK(wait_for([&] { Config c; Config::load(r.dir / "vice-audio.ini", c); return c.volume == 1 && c.active; }));
    r.key(Nav::Back);
    CHECK(!r.app->view().menu);
}

static void test_app_spotify() {
    Rig r("app4");
    r.ms.available = r.ms.running = true; r.ms.track = {"Tema", "Grupo"}; r.ms.position = 1; r.ms.duration = 100;
    r.enter(1);
    r.run(0.1, Rig::toggle());
    CHECK(r.log.empty() && !r.media_on); // con música local Spotify ni se consulta
    r.run(0.1, Rig::menu());
    r.select(3);
    r.key(Nav::Accept);
    r.run(0.2);
    CHECK(r.media_on && r.ms.playing && !r.app->engine().playing());
    CHECK(r.app->view().title == "Tema");
    r.select(1);
    r.key(Nav::Right);
    CHECK(r.log.back() == MediaCommand::Next);
    r.key(Nav::Accept); r.run(1);
    CHECK(!r.ms.playing);
    r.key(Nav::Accept); r.run(0.2);
    CHECK(r.ms.playing);
    const size_t n = r.log.size();
    r.ms.playing = false; // pausado desde Spotify: se respeta
    r.run(2);
    CHECK(r.log.size() == n);
    r.ms.playing = true; r.run(0.2);
    r.leave(); r.run(0.5);
    CHECK(!r.ms.playing);
    r.enter(1); r.run(0.5);
    CHECK(r.ms.playing);
    r.ms = {}; r.run(0.5);
    CHECK(r.app->view().title.find("Abre Spotify") == 0);
    // Sin controles del sistema la fuente se queda en local.
    Rig q("app5", false);
    q.enter(1);
    q.run(0.1, Rig::menu());
    q.select(3);
    q.key(Nav::Accept);
    CHECK(q.app->config().source == Source::Local);
}

static void test_app_wheel() {
    Rig r("app6");
    r.enter(1);
    r.game.s.wheel = Wheel::NotTuned; r.game.s.game_radio_on = true;
    r.run(1);
    r.game.s.wheel = Wheel::Tuned; r.run(0.5);
    CHECK(r.app->config().active && r.app->engine().playing() && r.game.radio_calls == 0);
    r.game.s.wheel = Wheel::NotTuned; r.run(0.5);
    CHECK(!r.app->config().active && r.game.s.game_radio_on);
}

// Archivos dañados por el mismo decodificador que usa el mod. En 0.1.0 el primer caso tumbaba el proceso.
static void test_damaged(const fs::path& fixtures) {
    auto d = tmp_dir("danados");
    auto decode = [&](const std::string& data, const char* ext) {
        const auto f = d / (std::string("x.") + ext);
        std::ofstream(f, std::ios::binary) << data;
        ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 2, kRate);
        ma_decoder dec;
        if (ma_decoder_init_file(f.string().c_str(), &c, &dec) != MA_SUCCESS) return false;
        static float b[8192];
        ma_uint64 got = 0, total = 0;
        while (total < kRate * 3 && ma_decoder_read_pcm_frames(&dec, b, 4096, &got) == MA_SUCCESS && got) total += got;
        ma_decoder_uninit(&dec);
        return true;
    };
    std::mt19937 rng(11);
    for (const char* ext : {"ogg", "flac", "mp3"}) {
        std::ifstream in(fixtures / (std::string("tone.") + ext), std::ios::binary);
        const std::string ok((std::istreambuf_iterator<char>(in)), {});
        CHECK(decode(ok, ext));
        if (std::string(ext) == "ogg") {
            const size_t at = ok.find("\x03vorbis") + 7; // longitud del fabricante y, tras él, número de comentarios
            for (const char* v : {"\xFF\xFF\xFF\x7F", "\xFF\xFF\xFF\xFF", "\0\0\0\x10"}) {
                std::string s = ok;
                s.replace(at, 4, v, 4); decode(s, ext);
                s = ok;
                s.replace(at + 4 + uint8_t(ok[at]), 4, v, 4); decode(s, ext);
            }
        }
        for (int i = 0; i < 250; ++i) {
            std::string s = ok;
            for (int k = 1 + int(rng() % 10); k > 0; --k) s[rng() % std::min<size_t>(s.size(), rng() % 3 ? 5000 : s.size())] = char(rng());
            if (rng() % 5 == 0) s.resize(1 + rng() % s.size());
            decode(s, ext);
        }
    }
    CHECK(true); // llegar aquí es la prueba; con ASan también se detectan accesos fuera de rango y fugas
}

static void test_lists() {
    auto d = tmp_dir("lists");
    fs::create_directories(d / "Rock/Vivo");
    auto out = tmp_dir("lists-fuera");
    write_wav(d / "a.wav", 0.5, 220); write_wav(d / "Rock/b.wav", 0.5, 220); write_wav(d / "Rock/Vivo/c.wav", 0.5, 220);
    write_wav(out / path_from_utf8("ñ.wav"), 0.5, 220);
    std::ofstream(d / "Mix.m3u8", std::ios::binary) << "\xEF\xBB\xBF#EXTM3U\r\n#EXTINF:1,x\r\nRock\\b.wav\r\nhttp://ejemplo/x.mp3\r\n\\\\servidor\\x\\y.mp3\r\n//servidor/x/z.mp3\r\nno-existe.mp3\r\nnota.txt\r\n"
        << path_to_utf8(out / path_from_utf8("ñ.wav")) << "\r\n";
    std::ofstream(d / "Vieja.m3u", std::ios::binary) << "a.wav\ncanci\xF3n.mp3";
    std::ofstream(d / "Rock.m3u8", std::ios::binary) << "a.wav\n";
    std::atomic<bool> no{false};
    auto lib = load_library(d, no);
    CHECK(lib.lists.size() == 5);
    CHECK(lib.lists[0].items.size() == 3 && lib.lists[1].name == "Rock" && lib.lists[1].items.size() == 2 && !lib.lists[1].editable);
    CHECK(lib.lists[2].name == "Mix" && lib.lists[2].items.size() == 2 && lib.lists[2].editable);
    CHECK(lib.lists[3].name == "Rock (lista)" && lib.lists[4].name == "Vieja" && !lib.lists[4].editable && lib.lists[4].items.size() == 1);
    CHECK(lib.tracks.size() == 4 && lib.tracks[3].info.title == "ñ");
    CHECK(read_m3u(d / "Mix.m3u8", d).size() == 3); // ni web ni red
    // Añadir y quitar respetan el resto del archivo.
    CHECK(m3u_add(d / "Mix.m3u8", lib.tracks[lib.lists[0].items[0]]));
    CHECK(read_m3u(d / "Mix.m3u8", d).size() == 4);
    CHECK(m3u_remove(d / "Mix.m3u8", d / "Rock/b.wav") && !m3u_remove(d / "Mix.m3u8", d / "Rock/b.wav"));
    std::ifstream in(d / "Mix.m3u8", std::ios::binary);
    const std::string s((std::istreambuf_iterator<char>(in)), {});
    CHECK(s.find("http://ejemplo") != std::string::npos && s.find("servidor") != std::string::npos && s.find("b.wav") == std::string::npos && s.find("#EXTINF:1,x") == std::string::npos);
    // Una lista gigantesca no se trunca al editarla.
    { std::ofstream g(d / "Gorda.m3u8", std::ios::binary); g << std::string(5 << 20, '#'); }
    CHECK(!m3u_add(d / "Gorda.m3u8", lib.tracks[0]) && fs::file_size(d / "Gorda.m3u8") == (5u << 20));
    fs::remove(d / "Gorda.m3u8");

    Engine e(false);
    e.set_library(d, "Rock");
    CHECK(wait_for([&] { return e.status().has_track; }));
    CHECK(e.status().list == "Rock" && e.status().count == 2);
    e.create_list();
    CHECK(wait_for([&] { return e.lists()->size() == 6; }));
    CHECK(fs::exists(d / "Lista 1.m3u8") && e.lists()->back().has_current && e.lists()->back().count == 1);
    const auto serial = e.status().serial;
    e.select_list("Lista 1");
    CHECK(wait_for([&] { return e.status().list == "Lista 1"; }) && e.status().serial == serial); // la canción sigue sonando
    e.edit_list("Lista 1", true);
    CHECK(wait_for([&] { return e.status().note == "Ya estaba en Lista 1"; }));
    e.edit_list("Rock", true);
    CHECK(wait_for([&] { return e.status().note.find(".m3u8") != std::string::npos; }));
    e.select_list("Vieja");
    CHECK(wait_for([&] { return e.status().track.title == "a"; }));
    e.edit_list("Lista 1", true);
    CHECK(wait_for([&] { return e.lists()->back().count == 2; }));
    e.edit_list("Lista 1", false);
    CHECK(wait_for([&] { return e.lists()->back().count == 1; }) && read_m3u(d / "Lista 1.m3u8", d).size() == 1);
    e.set_library(d, "ya no existe");
    CHECK(wait_for([&] { return e.status().list == "Toda la música" && !e.status().scanning; }));
}

static void test_recovery() {
    Breaker b;
    double t = 0;
    CHECK(!b.fail(t) && !b.fail(t) && !b.fail(t) && b.fail(t) && b.open(t + 9) && !b.open(t + 11));
    for (int i = 0; i < 50; ++i) CHECK(!b.fail(t += 11)); // errores sueltos no cuentan
    for (int k = 0; k < 3; ++k) for (int i = 0; i < 4; ++i) b.fail(t);
    CHECK(b.dead() && b.open(1e9));
    auto f = tmp_dir("guard") / "arranque.tmp";
    CHECK(!StartGuard(f).safe_mode());
    CHECK(!StartGuard(f).safe_mode());
    CHECK(StartGuard(f).safe_mode());  // dos cierres inesperados
    CHECK(!StartGuard(f).safe_mode()); // y una nueva oportunidad normal
    StartGuard(f).stable();
    CHECK(!fs::exists(f));
    std::ofstream(f) << "basura";
    CHECK(!StartGuard(f).safe_mode());
#ifndef _WIN32 // Windows no deja mover un archivo abierto
    // La música vuelve sola si la unidad desaparece y regresa.
    auto d = tmp_dir("unidad");
    write_wav(d / "a.wav", 0.4, 220);
    Engine e(false);
    e.set_crossfade_ms(0);
    e.set_library(d); e.set_volume(1); e.set_target({1, 20000, 0, 1});
    CHECK(wait_for([&] { return e.status().has_track; }));
    fs::rename(d / "a.wav", d / "a.off");
    e.set_playing(true);
    pull(e, 21600);
    CHECK(wait_for([&] { return !e.status().has_track && !e.status().error.empty(); }));
    fs::rename(d / "a.off", d / "a.wav");
    CHECK(wait_for([&] { return e.status().has_track; }, 8000));
#endif
    CHECK(spotify_match("Spotify.exe") == 2 && spotify_match("SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify") == 2);
    CHECK(spotify_match("open.spotify.com-1234") == 1 && spotify_match("Chrome") == 0);
}

static void test_app_carrier() {
    Rig r("app7");
    r.enter(1);
    auto tune = [&](uint32_t st) { r.game.s.station = st; r.game.s.game_radio_on = st != 0; };
    tune(0xAA); r.run(5);
    CHECK(!r.app->config().active);
    r.run(0.1, Rig::menu());
    r.tab(2); r.select(3); r.key(Nav::Right);
    CHECK(r.app->config().wheel_carrier == 0xAA);
    r.key(Nav::Back);
    r.run(3);
    CHECK(!r.app->config().active && r.game.radio_calls == 0); // elegirla no la enciende
    tune(0xBB); r.run(1);
    tune(0xAA); r.run(0.2);
    tune(0xCC); r.run(1);
    CHECK(!r.app->config().active); // pasar por encima no cuenta
    tune(0xAA); r.run(1.5);
    CHECK(r.app->config().active && !r.game.s.game_radio_on && r.app->engine().playing());
    r.run(6);
    tune(0xAA); r.run(2); // volver a elegirla: sigue siendo Vice Audio
    CHECK(r.app->config().active && !r.game.s.game_radio_on);
    r.run(6);
    tune(0xBB); r.run(1); // otra emisora: manda el jugador
    CHECK(!r.app->config().active && r.game.s.game_radio_on);
    tune(0xAA); r.run(1.5);
    r.run(0.1, Rig::toggle()); // apagarla devuelve la original sin reactivarse
    r.game.s.station = 0xAA; r.run(3);
    CHECK(!r.app->config().active && r.game.s.game_radio_on);
    r.app->shutdown(); r.open();
    CHECK(r.app->config().wheel_carrier == 0xAA);
}

static void test_app_missions() {
    Rig r("app8");
    auto& e = r.app->engine();
    r.enter(1); r.game.s.game_radio_on = true;
    r.run(0.5, Rig::toggle());
    CHECK(e.playing());
    r.game.s.mission = 1; r.run(5);
    CHECK(e.playing()); // Auto: una misión normal no la calla
    r.game.s.scripted_radio = true; r.game.s.game_radio_on = true; r.game.radio_calls = 0; r.run(4);
    CHECK(!e.playing() && r.game.radio_calls == 0 && r.app->config().active); // el guion manda y no se le discute
    r.game.s.scripted_radio = false; r.run(4);
    CHECK(e.playing() && !r.game.s.game_radio_on); // vuelve sola
    r.app->config_for_tests().missions = MissionMode::Always; r.run(4);
    CHECK(!e.playing() && r.game.s.game_radio_on);
    r.game.s.mission = 0; r.run(4);
    CHECK(e.playing() && !r.game.s.game_radio_on);
    r.app->config_for_tests().missions = MissionMode::Never; r.game.s.scripted_radio = true; r.run(1);
    CHECK(e.playing());
    r.game.s.scripted_radio = false;
    // Apartarse ante errores: silencio y radio original.
    r.app->stand_down();
    CHECK(!e.playing());
    r.app->idle_tick(r.now += 0.3); // apartado, solo devuelve la radio
    CHECK(r.game.s.game_radio_on && !e.playing());
    r.run(1);
    CHECK(e.playing() && !r.game.s.game_radio_on); // vuelve sin creer que la encendió el jugador
    // Spotify: una cinemática la pausa; un fundido breve no.
    Rig q("app9");
    q.ms.available = true; q.app->config_for_tests().source = Source::Spotify;
    q.enter(1); q.run(0.5, Rig::toggle());
    CHECK(q.ms.playing);
    q.game.s.blocked = true; q.run(0.5); CHECK(q.ms.playing);
    q.run(1); CHECK(!q.ms.playing);
    q.game.s.blocked = false; q.run(0.7); CHECK(q.ms.playing);
    q.ms.can_next = false; q.run(0.1); const size_t n = q.log.size();
    Input next; next.next = true; q.run(0.1, next);
    CHECK(q.log.size() == n);
}

static void test_app_pages() {
    Rig r("app10");
    std::ofstream(r.dir / "music/Mia.m3u8") << "b.wav\n";
    r.app->shutdown(); r.open();
    r.enter(1); r.run(0.5, Rig::toggle());
    r.run(0.1, Rig::menu());
    r.key(Nav::TabNext);
    auto v = r.app->view();
    CHECK(v.tab == 1 && v.rows.size() == 4 && v.rows[0].mark && v.rows[1].label == "Mia" && v.rows[1].arrows);
    r.select(1); r.key(Nav::Accept);
    CHECK(wait_for([&] { auto s = r.app->engine().status(); return s.list == "Mia" && s.track.title == "b"; }));
    r.run(2); CHECK(r.app->view().rows[1].mark && r.app->config().playlist == "Mia");
    r.app->config_for_tests().ui_auto_hide = 6;
    r.key(Nav::Down); r.run(5); CHECK(r.app->view().menu);
    r.key(Nav::Up); r.run(5); CHECK(r.app->view().menu); // cada pulsación renueva el plazo
    r.run(2); CHECK(!r.app->view().menu);
    r.app->shutdown(); r.open();
    CHECK(r.app->engine().status().list == "Mia");
    r.app->config_for_tests().ui_window = false; r.game.holds = 0;
    r.run(1, Rig::menu());
    CHECK(!r.app->menu_open() && r.game.holds == 0); // sin ventana no se retienen los controles
    // Todas las filas de todas las páginas responden a todo sin romperse.
    r.app->config_for_tests().ui_window = true; r.app->config_for_tests().ui_auto_hide = 0;
    std::mt19937 rng(5);
    for (int i = 0; i < 3000; ++i) { if (!r.app->menu_open()) r.run(0.05, Rig::menu()); r.key(Nav(1 + rng() % 8)); }
    r.app->shutdown();
    CHECK(Config::load(r.dir / "vice-audio.ini", r.app->config_for_tests()));
}

// ---- 0.2.1 ----------------------------------------------------------------------------------------

static void test_pilot() {
    using O = MediaPilot::Order;
    MediaStatus on, off, gone; // sonando, en pausa, sin sesión
    on.available = off.available = true; on.playing = true;
    double t = 0;
    { // música que ya sonaba antes de encender la emisora: ni en reposo ni a pie se toca
        MediaPilot p;
        CHECK(p.step(on, t) == O::None && p.idle());
        p.set_goal(MediaGoal::Hold, t);
        CHECK(p.step(on, t) == O::None);
    }
    { // carga: pausa, confirma y reanuda
        MediaPilot p;
        p.set_goal(MediaGoal::Play, t);
        CHECK(p.step(off, t) == O::Play && p.step(on, t += 0.3) == O::None);
        p.set_goal(MediaGoal::Hold, t += 5);
        CHECK(p.step(on, t) == O::Pause && p.step(off, t += 0.3) == O::None && p.step(off, t += 1.1) == O::None && !p.user_paused());
        p.set_goal(MediaGoal::Play, t += 5);
        CHECK(p.step(off, t) == O::Play);
        // Una orden de reproducir que llega tarde, ya en otra carga, no se confunde con el usuario.
        p.set_goal(MediaGoal::Hold, t += 0.1);
        CHECK(p.step(on, t += 0.3) == O::Pause);
        // Apagar: pausa y después reposo.
        p.step(off, t += 0.3);
        p.set_goal(MediaGoal::Off, t);
        CHECK(!p.idle()); p.step(off, t += 0.3); p.step(off, t += 1.1); CHECK(p.idle());
    }
    { // pausa hecha en Spotify: sobrevive a cinemáticas; al darle a reproducir, vuelve a mandar
        MediaPilot p;
        p.set_goal(MediaGoal::Play, t); p.step(on, t);
        p.step(off, t += 5); CHECK(!p.user_paused());
        CHECK(p.step(off, t += 1.1) == O::None && p.user_paused());
        p.set_goal(MediaGoal::Hold, t += 5); CHECK(p.step(off, t) == O::None);
        p.set_goal(MediaGoal::Play, t += 5); CHECK(p.step(off, t) == O::None && p.step(off, t += 20) == O::None);
        p.step(on, t += 1); CHECK(!p.user_paused());
        p.step(on, t += 1);
        p.set_goal(MediaGoal::Hold, t += 5); CHECK(p.step(on, t) == O::Pause);
        // El usuario la pone a propósito durante la espera: no se pelea con él.
        p.step(off, t += 0.3); p.step(off, t += 1.1);
        CHECK(p.step(on, t += 1) == O::None && p.step(on, t += 1) == O::None);
    }
    { // pausa justo antes de una cinemática, sin tiempo para confirmarla
        MediaPilot p;
        p.set_goal(MediaGoal::Play, t); p.step(on, t);
        p.step(off, t += 3);
        p.set_goal(MediaGoal::Hold, t += 0.2); p.step(off, t);
        p.set_goal(MediaGoal::Play, t += 9);
        CHECK(p.user_paused() && p.step(off, t) == O::None);
    }
    { // pausa desde el menú y encender de nuevo
        MediaPilot p;
        p.set_goal(MediaGoal::Play, t); p.step(on, t);
        p.user_play(false, t); CHECK(p.step(on, t) == O::Pause);
        p.set_goal(MediaGoal::Hold, t += 0.1); CHECK(p.step(on, t) == O::Pause); // aún sonaba
        p.step(off, t += 0.3); p.step(off, t += 1.1);
        p.set_goal(MediaGoal::Play, t); CHECK(p.step(off, t) == O::None);
        p.user_play(true, t); CHECK(p.step(off, t) == O::Play);
        p.user_play(false, t); p.step(off, t += 2);
        p.set_goal(MediaGoal::Off, t); p.set_goal(MediaGoal::Play, t += 1);
        CHECK(!p.user_paused() && p.step(off, t) == O::Play);
    }
    { // Spotify se cierra (con su pausa previa) y vuelve
        MediaPilot p;
        p.set_goal(MediaGoal::Play, t); p.step(on, t);
        p.step(off, t += 1); p.step(off, t += 1.1); CHECK(p.user_paused());
        p.step(gone, t += 0.5); CHECK(!p.user_paused());
        CHECK(p.step(off, t += 60) == O::Play);
        p.step(on, t += 0.5);
        p.set_goal(MediaGoal::Hold, t += 1); CHECK(p.step(on, t) == O::Pause);
        p.step(gone, t += 1);
        CHECK(p.step(on, t += 5) == O::Pause); // reabierto y sonando en plena carga
        // Pausado por el usuario desde el menú: cerrar y abrir no lo reanuda.
        p.set_goal(MediaGoal::Play, t += 5); p.step(on, t); p.user_play(false, t); p.step(on, t);
        p.step(off, t += 1); p.step(gone, t += 1); CHECK(p.step(off, t += 9) == O::None);
    }
    { // cambio de canción: ni es una pausa ni provoca órdenes
        MediaPilot p; MediaStatus chg = off; chg.settled = false;
        p.set_goal(MediaGoal::Play, t); p.step(on, t);
        for (int i = 0; i < 10; ++i) CHECK(p.step(chg, t += 0.5) == O::None);
        CHECK(!p.user_paused());
        p.skipped(t); p.step(off, t += 0.5); p.step(off, t += 1.2); CHECK(!p.user_paused());
    }
    { // una aplicación que no obedece: reintentos acotados
        MediaPilot p; int n = 0;
        p.set_goal(MediaGoal::Play, t);
        for (int i = 0; i < 600; ++i) n += p.step(off, t += 0.1) != O::None;
        CHECK(n == 4);
        p.step(on, t); n = 0;
        p.set_goal(MediaGoal::Hold, t);
        for (int i = 0; i < 600; ++i) n += p.step(on, t += 0.1) != O::None;
        CHECK(n == 4);
        p.set_goal(MediaGoal::Off, t);
        for (int i = 0; i < 600; ++i) p.step(on, t += 0.1);
        CHECK(p.idle());
    }
}

// Reproductor de mentira con hilos de verdad.
struct Player {
    std::mutex m;
    bool open = true, playing = false, broken = false;
    int reads = 0, made = 0, dead = 0, delay_ms = 0;
    std::atomic<bool> hang{false};
    std::vector<MediaCommand> log;
    template <class F> auto with(F f) { std::lock_guard l(m); return f(*this); }
    bool sounds() { return with([](Player& p) { return p.playing; }); }
};
struct PlayerBackend : MediaBackend {
    std::shared_ptr<Player> p;
    explicit PlayerBackend(std::shared_ptr<Player> x) : p(std::move(x)) { std::lock_guard l(p->m); if (p->broken) throw 1; ++p->made; }
    ~PlayerBackend() override { std::lock_guard l(p->m); ++p->dead; }
    MediaStatus read() override {
        while (p->hang) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        std::lock_guard l(p->m);
        ++p->reads;
        if (p->broken) throw 1;
        MediaStatus r;
        r.available = r.running = p->open;
        r.playing = p->open && p->playing;
        return r;
    }
    bool command(MediaCommand c) override {
        int d; { std::lock_guard l(p->m); d = p->delay_ms; }
        std::this_thread::sleep_for(std::chrono::milliseconds(d));
        std::lock_guard l(p->m);
        if (p->broken) throw 1;
        p->log.push_back(c);
        if (c != MediaCommand::Pause) p->playing = true; else p->playing = false;
        return true;
    }
};
static std::unique_ptr<MediaWorker> worker(const std::shared_ptr<Player>& p) {
    return std::make_unique<MediaWorker>([p](const std::atomic<bool>&) { return std::make_unique<PlayerBackend>(p); });
}
// Mantiene el latido mientras espera, como haría el juego.
static bool beat(MediaWorker& w, MediaGoal g, const std::function<bool()>& f, int ms = 4000) {
    for (int i = 0; i < ms / 10; ++i) {
        w.set_goal(g, false);
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

static void test_media_worker() {
    auto p = std::make_shared<Player>();
    {
        auto w = worker(p);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        CHECK(p->with([](Player& x) { return x.reads == 0 && x.made == 0; })); // en reposo no consulta nada
        CHECK(beat(*w, MediaGoal::Play, [&] { return p->sounds(); }));
        CHECK(beat(*w, MediaGoal::Hold, [&] { return !p->sounds(); }, 600));  // la pausa no espera al siguiente sondeo
        CHECK(beat(*w, MediaGoal::Play, [&] { return p->sounds(); }, 2500));
        MediaStatus st;
        CHECK(beat(*w, MediaGoal::Play, [&] { w->status(st); return st.playing; }));
        // El juego deja de latir (pantalla de carga): se pausa sola y vuelve con él.
        CHECK(wait_for([&] { return !p->sounds(); }, 4000));
        CHECK(beat(*w, MediaGoal::Play, [&] { return p->sounds(); }));
        // Doble pulsación rápida: cuenta la última, sin depender de lecturas antiguas.
        CHECK(beat(*w, MediaGoal::Play, [&] { w->status(st); return st.playing; }));
        w->user_play(false); w->status(st); CHECK(st.user_paused && !st.playing);
        w->user_play(true); w->status(st); CHECK(!st.user_paused && st.playing);
        beat(*w, MediaGoal::Play, [] { return false; }, 900);
        CHECK(p->sounds());
        // Orden lenta y objetivo que cambia a la vez: el último gana y nada viejo llega después.
        p->with([](Player& x) { x.delay_ms = 60; return 0; });
        std::mt19937 rng(1);
        for (int i = 0; i < 40; ++i) {
            w->set_goal(rng() % 2 ? MediaGoal::Play : MediaGoal::Hold, rng() % 2);
            if (rng() % 5 == 0) w->skip(true);
            std::this_thread::sleep_for(std::chrono::milliseconds(rng() % 30));
        }
        beat(*w, MediaGoal::Hold, [] { return false; }, 1800);
        CHECK(!p->sounds());
        const size_t n = p->with([](Player& x) { x.delay_ms = 0; return x.log.size(); });
        beat(*w, MediaGoal::Hold, [] { return false; }, 1200);
        CHECK(p->with([&](Player& x) { return x.log.size() == n; }));
        // Cierre y reapertura.
        CHECK(beat(*w, MediaGoal::Play, [&] { return p->sounds(); }));
        beat(*w, MediaGoal::Play, [] { return false; }, 400);
        p->with([](Player& x) { x.playing = false; return 0; });
        beat(*w, MediaGoal::Play, [] { return false; }, 200);
        p->with([](Player& x) { x.open = false; return 0; });
        CHECK(beat(*w, MediaGoal::Play, [&] { w->status(st); return !st.available; }));
        p->with([](Player& x) { x.open = true; return 0; });
        CHECK(beat(*w, MediaGoal::Play, [&] { return p->sounds(); }));
        // Apagar: pausa y vuelve al reposo total.
        CHECK(beat(*w, MediaGoal::Off, [&] { return !p->sounds() && p->with([](Player& x) { return x.made == x.dead; }); }, 5000));
        const int reads = p->with([](Player& x) { return x.reads; });
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        CHECK(p->with([&](Player& x) { return x.reads == reads; }));
        // Descargar el mod calla lo que él puso...
        MediaStatus s2;
        CHECK(beat(*w, MediaGoal::Play, [&] { w->status(s2); return s2.playing; }));
        w.reset();
        CHECK(!p->sounds());
        // ... pero no la música que ya sonaba sin él.
        p->with([](Player& x) { x.playing = true; return 0; });
        w = worker(p);
        CHECK(beat(*w, MediaGoal::Hold, [&] { w->status(s2); return s2.playing; }));
        w.reset();
        CHECK(p->sounds());
    }
}

static void test_media_errors() {
    auto p = std::make_shared<Player>();
    MediaStatus st;
    {
        auto w = worker(p);
        CHECK(beat(*w, MediaGoal::Play, [&] { w->status(st); return st.playing; }));
        // Un fallo aislado no se nota.
        p->with([](Player& x) { x.broken = true; return 0; });
        beat(*w, MediaGoal::Play, [&] { w->status(st); return false; }, 100);
        CHECK(st.available && !st.fault);
        // Avería continuada: se dice, y se reintenta cada vez más despacio.
        CHECK(beat(*w, MediaGoal::Play, [&] { w->status(st); return st.fault; }));
        CHECK(!st.available);
        p->with([](Player& x) { x.broken = false; return 0; });
        CHECK(beat(*w, MediaGoal::Play, [&] { w->status(st); return st.playing && !st.fault; }, 6000));
    }
    CHECK(p->made == p->dead); // ninguna conexión sin liberar
    Backoff b;
    b.fail(); b.fail(); CHECK(!b.persistent() && b.delay() < 1);
    b.fail(); CHECK(b.persistent() && b.delay() == 1);
    for (int i = 0; i < 99; ++i) b.fail();
    CHECK(b.delay() == 30);
    b.ok(); CHECK(!b.persistent());
    // Un servicio colgado no retiene el cierre.
    auto h = std::make_shared<Player>();
    std::shared_ptr<MediaWorker> w = worker(h);
    beat(*w, MediaGoal::Play, [&] { return h->sounds(); });
    h->hang = true;
    beat(*w, MediaGoal::Play, [] { return false; }, 900);
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(!run_bounded([w = std::move(w)]() mutable { w.reset(); }, std::chrono::milliseconds(300)));
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(1500));
    h->hang = false;
    CHECK(wait_for([&] { return h->with([](Player& x) { return x.made == x.dead; }); })); // y termina limpio después
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(run_bounded([] { throw 1; }, std::chrono::milliseconds(2000)));
}

static void test_breaker_runs() {
    Breaker b;
    double t = 0;
    for (int i = 0; i < 7; ++i) { CHECK(!b.fail(t += 0.9)); b.ok(); } // alternos: aún no
    CHECK(b.fail(t += 0.9));                                          // ocho en 10 s sí
    t += 60;
    for (int i = 0; i < 100; ++i) { CHECK(!b.fail(t += 2)); b.ok(); } // uno cada dos segundos, nunca
    for (int k = 0; k < 6; ++k) { // averías separadas por mucho tiempo sano no apagan el mod para siempre
        t += 1000;
        CHECK(!b.fail(t) && !b.fail(t) && !b.fail(t) && b.fail(t) && !b.dead());
    }
}

static void test_app_spotify_pauses() {
    Rig r("app11");
    r.ms.available = true; r.ms.track = {"Tema", "Grupo"};
    r.app->config_for_tests().source = Source::Spotify;
    r.enter(1); r.run(0.5, Rig::toggle());
    CHECK(r.ms.playing);
    // Estado no disponible: carga, viaje rápido, cambio de personaje.
    r.game.s.ready = false; r.run(0.4); CHECK(r.ms.playing);
    r.run(0.6); CHECK(!r.ms.playing);
    r.game.s.ready = true; r.run(0.2); CHECK(!r.ms.playing); // aún inestable
    r.run(0.6); CHECK(r.ms.playing);
    // Parpadeos encadenados de un viaje: no va a tirones.
    r.game.s.blocked = true; r.run(1); const size_t n = r.log.size();
    for (int i = 0; i < 6; ++i) { r.game.s.blocked = i % 2; r.game.s.ready = i % 3; r.run(0.3); }
    CHECK(r.log.size() == n && !r.ms.playing);
    r.game.s.blocked = false; r.game.s.ready = true; r.run(1); CHECK(r.ms.playing);
    // Pausada a mano en Spotify: ni la carga ni bajar y subir la reanudan.
    r.ms.playing = false; r.run(1.5);
    r.game.s.ready = false; r.run(2); r.game.s.ready = true; r.run(2);
    r.leave(); r.run(1); r.enter(1); r.run(2);
    CHECK(!r.ms.playing);
    r.ms.playing = true; r.run(0.5);
    r.game.s.ready = false; r.run(2); CHECK(!r.ms.playing);
    r.game.s.ready = true; r.run(2); CHECK(r.ms.playing);
    // Pausada en el menú, y una carga en medio.
    r.run(0.1, Rig::menu()); r.select(1); r.key(Nav::Accept); r.run(0.5);
    CHECK(!r.ms.playing);
    r.game.s.ready = false; r.run(2); r.game.s.ready = true; r.run(2);
    CHECK(!r.ms.playing);
    // Errores repetidos: se pausa y se reanuda al recuperarse.
    r.run(0.1, Rig::menu()); r.select(1); r.key(Nav::Accept); r.run(0.5);
    CHECK(r.ms.playing);
    r.app->stand_down();
    CHECK(!r.ms.playing);
    for (int i = 0; i < 30; ++i) r.app->idle_tick(r.now += 0.25);
    CHECK(!r.ms.playing);
    r.run(1); CHECK(r.ms.playing);
    // Sin sesión y de vuelta.
    r.ms.available = r.ms.playing = false; r.run(2);
    r.ms.available = true; r.run(0.5); CHECK(r.ms.playing);
    // Apagado definitivo: se pausa, y el ajuste no se pierde.
    r.app->stand_down(true); CHECK(!r.ms.playing && !r.app->config().active);
    r.app->background([] {});
    r.app->shutdown(); r.open();
    CHECK(r.app->config().active && r.app->config().source == Source::Spotify);
}

static void test_app_conflict() {
    CHECK(radio_mod_of("C:\\LMB\\bin\\plugins\\Spotify_Radio.asi") == "spotify_radio.asi");
    CHECK(radio_mod_of("C:\\LMB\\bin\\plugins\\.vise-hot\\gta6-custom-radio.3.1234.asi") == "gta6-custom-radio.asi");
    CHECK(radio_mod_of("D:/x/mods/viceradio.asi") == "viceradio.asi");
    for (const char* no : {"C:\\Windows\\spotify_radio.asi", "C:\\b\\plugins\\spotify_radio\\backup\\20261223\\plugins\\old\\spotify_radio.asi", "C:\\b\\plugins\\spotify_radio.dll",
             "C:\\b\\plugins\\spotify_radio.asi.off", "C:\\b\\plugins\\my_spotify_radio.asi", "C:\\b\\plugins\\ViceAudio.asi", "C:\\b\\plugins\\.vise-hot\\gta6-fm.asi",
             "C:\\b\\plugins\\gta6-fm.1.2.asi", "spotify_radio.asi", "", "\\"})
        CHECK(radio_mod_of(no).empty());
    ConflictTracker c;
    CHECK(!c.update("") && !c.update("x.asi") && c.suspect() && !c.update("")); // visto una sola vez: nada
    CHECK(!c.suspect() && !c.update("x.asi") && c.update("x.asi") && c.confirmed() == "x.asi" && !c.suspect());
    CHECK(!c.update("x.asi") && !c.update("") && c.update("") && c.confirmed().empty());

    Rig r("app12");
    r.enter(1); r.game.s.game_radio_on = true; r.game.s.station = 0xAA;
    r.run(0.5, Rig::toggle());
    CHECK(!r.game.s.game_radio_on);
    r.game.accept_notice = true;
    r.app->set_conflict("otro.asi"); r.run(0.5);
    CHECK(!r.app->config().active && !r.app->engine().playing() && r.game.s.game_radio_on);
    CHECK(r.game.last_notice.find("otro.asi") != std::string::npos);
    // Ningún camino la reactiva, y cada intento lo explica.
    r.game.radio_calls = 0;
    r.run(5); r.game.last_notice.clear();
    r.run(1, Rig::toggle());
    CHECK(!r.app->config().active && r.game.last_notice.find("otro.asi") != std::string::npos);
    r.run(0.1, Rig::menu()); r.select(0); r.key(Nav::Accept);
    CHECK(!r.app->config().active && r.app->view().rows[0].value == "Bloqueada" && r.app->view().hint.find("otro.asi") != std::string::npos);
    r.select(1); r.key(Nav::Accept); r.key(Nav::Back);
    r.app->config_for_tests().wheel_carrier = 0xAA;
    r.run(6); r.game.s.station = 0xBB; r.run(1); r.game.s.station = 0xAA; r.run(2);
    r.game.s.wheel = Wheel::NotTuned; r.run(0.2); r.game.s.wheel = Wheel::Tuned; r.run(1);
    CHECK(!r.app->config().active && r.game.radio_calls == 0); // y no toca la radio que lleva el otro
    r.game.s.wheel = Wheel::Unavailable;
    // Sin aviso nativo se usa la ventana.
    r.game.accept_notice = false; r.run(5); r.run(0.2, Rig::toggle());
    CHECK(r.app->view().toast && r.app->view().artist.find("otro.asi") != std::string::npos);
    // El conflicto no borra que el jugador la tenía encendida: la próxima vez, sin el otro mod, arranca.
    r.app->shutdown(); r.open();
    CHECK(r.app->config().active);
    // Sospecha sin confirmar: espera sin sonar ni apagar la radio.
    r.game.s.game_radio_on = true; r.game.radio_calls = 0;
    r.app->set_suspect(true); r.run(2);
    pull(r.app->engine(), 48000);
    CHECK(r.app->engine().audible_level() < 0.001f && r.game.radio_calls == 0);
    r.app->set_suspect(false); r.run(3);
    CHECK(r.app->engine().playing() && !r.game.s.game_radio_on);
    // Al desaparecer el conflicto se puede volver a encender.
    r.app->set_conflict("otro.asi"); r.run(1); r.app->set_conflict(""); r.run(1);
    CHECK(!r.app->config().active);
    r.run(1, Rig::toggle()); CHECK(r.app->config().active);
}

static void test_app_restore() {
    Rig r("app13");
    auto& g = r.game;
    auto on = [&] { return g.s.game_radio_on; };
    // El jugador la tenía apagada: así se queda.
    r.enter(1); r.run(1, Rig::toggle()); r.run(1, Rig::toggle());
    CHECK(g.radio_calls == 0);
    // Apagar a pie: se devuelve al volver a un coche, una vez.
    g.s.game_radio_on = true; r.run(5); r.run(1, Rig::toggle()); CHECK(!on());
    r.leave(); r.run(1); r.run(1, Rig::toggle()); CHECK(!on());
    r.enter(2); r.run(0.5); CHECK(!on()); // primero se deja que lo haga el juego
    r.run(1); CHECK(on());
    g.s.game_radio_on = false; r.run(5); CHECK(!on()); // la apaga el jugador después: se respeta
    // Si al subir ya la enciende el juego, no se toca.
    g.s.game_radio_on = true; r.run(1, Rig::toggle()); r.leave(); r.run(1); r.run(1, Rig::toggle());
    g.radio_calls = 0; g.s.game_radio_on = true; r.enter(3); r.run(3); CHECK(g.radio_calls == 0 && on());
    // Cambiar de coche con Vice Audio encendida no hace olvidar la deuda.
    r.run(1, Rig::toggle()); CHECK(!on());
    r.leave(); r.run(1); r.enter(4); r.run(2); r.run(1, Rig::toggle()); CHECK(on());
    // Durante una carga o cinemática espera.
    r.run(1, Rig::toggle()); r.run(0.05, Rig::toggle()); // apagada y, en el mismo instante, devuelta
    CHECK(on());
    r.run(1, Rig::toggle()); g.s.blocked = true; r.run(0.05, Rig::toggle()); r.run(2); CHECK(!on());
    g.s.blocked = false; r.run(2); CHECK(on());
    // Un juego que no obedece: intentos contados.
    r.run(1, Rig::toggle()); g.stubborn = true; g.radio_calls = 0; r.run(30, Rig::toggle());
    CHECK(g.radio_calls == 4); g.stubborn = false;
    // Misión que controla la radio: no se toca mientras mande; apagada durante ella, se devuelve después.
    r.run(1, Rig::toggle()); g.s.game_radio_on = true; r.run(5); r.run(5, Rig::toggle()); r.run(1, Rig::toggle()); CHECK(!on());
    g.s.scripted_radio = true; g.radio_calls = 0; r.run(3); r.run(3, Rig::toggle()); CHECK(g.radio_calls == 0 && !r.app->config().active);
    g.s.scripted_radio = false; r.run(3); CHECK(on());
    // Encender durante la espera cancela la devolución, sin perderla.
    r.run(1, Rig::toggle()); r.leave(); r.run(1); r.run(0.2, Rig::toggle()); r.run(0.2, Rig::toggle());
    g.radio_calls = 0; r.enter(5); r.run(3); CHECK(!on() && r.app->engine().playing());
    // Descarga: la siguiente instancia recibe la deuda.
    bool owed = false;
    r.app->shutdown();
    CHECK(!on());
    r.opt.radio_owed = true; r.opt.on_radio_owed = [&](bool b) { owed = b; };
    r.open(); owed = true;
    r.run(1); CHECK(!on() && r.app->engine().playing()); // sigue encendida: sin huecos
    r.run(1, Rig::toggle()); CHECK(on() && !owed);
    r.run(1, Rig::toggle()); CHECK(owed);
    r.app->shutdown();
    r.opt.safe = true; r.open(); // modo seguro: apagada, devuelve la original y recuerda el ajuste
    CHECK(!r.app->config().active); r.run(2);
    CHECK(on() && !owed && !r.app->engine().playing());
    r.app->config_for_tests().volume = 0.5f; r.run(0.1, Rig::menu()); r.select(2); r.key(Nav::Left); r.run(3);
    r.app->shutdown(); r.opt = {false, false, false, {}}; r.open();
    CHECK(r.app->config().active);
    // El modo seguro, sin Spotify, tampoco cambia la fuente guardada.
    r.app->config_for_tests().source = Source::Spotify; r.run(0.1, Rig::menu()); r.select(4); r.key(Nav::Accept); r.run(3);
    r.app->shutdown(); r.opt.safe = true; r.open(false);
    CHECK(r.app->config().source == Source::Local);
    r.run(0.1, Rig::menu()); r.select(4); r.key(Nav::Accept); r.run(3);
    r.app->shutdown(); r.opt.safe = false; r.open();
    CHECK(r.app->config().source == Source::Spotify && r.app->config().active);
}

int main(int argc, char** argv) {
    const fs::path fx = argc > 1 ? fs::path(argv[1]) : fs::path(__FILE__).parent_path() / "fixtures";
    const std::pair<const char*, std::function<void()>> all[] = {
        {"configuración", test_config}, {"texto", test_text}, {"etiquetas", test_tags}, {"lista", test_playlist},
        {"acústica", test_acoustics}, {"filtro", test_filter}, {"motor", test_engine}, {"formatos", [&] { test_formats(fx); }},
        {"app: radio", test_app_radio}, {"app: salir del coche", test_app_exit}, {"app: menú", test_app_menu},
        {"app: Spotify", test_app_spotify}, {"app: rueda", test_app_wheel},
        {"archivos dañados", [&] { test_damaged(fx); }}, {"listas", test_lists}, {"recuperación", test_recovery}, {"app: emisora de la rueda", test_app_carrier},
        {"app: misiones y conflictos", test_app_missions}, {"app: páginas", test_app_pages},
        {"spotify: decisiones", test_pilot}, {"spotify: hilos", test_media_worker}, {"spotify: averías", test_media_errors},
        {"cortacircuitos", test_breaker_runs}, {"app: spotify y cargas", test_app_spotify_pauses},
        {"app: conflicto", test_app_conflict}, {"app: devolver la radio", test_app_restore}};
    for (auto& [n, f] : all) {
        const int before = failures;
        const auto t0 = std::chrono::steady_clock::now();
        f();
        std::printf("%s %s (%.1f s)\n", failures == before ? "[ok]   " : "[FALLO]", n, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        std::fflush(stdout);
    }
    std::printf("%d comprobaciones, %d fallos\n", checks, failures);
    return failures ? 1 : 0;
}
