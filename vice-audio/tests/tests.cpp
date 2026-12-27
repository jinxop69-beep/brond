#include "core/app.h"
#include "core/conflict.h"
#include "core/context.h"
#include "core/cover.h"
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

static std::string g_part; // cada proceso, su carpeta
static fs::path tmp_dir(const char* name) {
    auto p = fs::temp_directory_path() / ("vice-audio-tests" + g_part) / name;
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
    bool keeps_dial = false;
    bool accept_notice = false, stubborn = false, last_need = false;
    std::string last_notice;
    Demand need;
    bool icon = false, claimed = false, typing = false;
    GameState poll(double, const Handle&, const Demand& d) override {
        need = d; last_need = d.source;
        GameState o = s;
        if (!o.dial) o.dial = s.wheel == Wheel::Tuned ? 0x777 : keeps_dial || s.game_radio_on ? s.station : 0; // apagada, unas versiones la callan y otras no
        if (!s.in_vehicle && !d.foot) { o.game_radio_on = false; o.station = o.dial = 0; o.activity = false; } // lo que no se pide, no se sabe
        if (!d.ears) o.worn = -1;
        if (!d.cabin && s.in_vehicle) o.cabin = {};
        if (!d.talk) o.talking = false;
        if (!d.call) o.calling = false;
        if (!d.combat) o.combat = false;
        if (!d.engine) o.engine_off = false;
        s.app_launch = false;
        s.native.pressed = {};
        return o;
    }
    std::vector<uint32_t> list;
    const std::vector<uint32_t>& stations() const override { return list; }
    void phone_icon(bool on) override { icon = on; }
    void phone_native(bool on) override { native = on; }
    void phone_words(const PhoneWords& w) override { words = w; }
    bool native = false; PhoneWords words;
    void phone_claim(bool on) override { claimed = on; }
    void set_game_radio(bool on) override { ++radio_calls; if (!stubborn) s.game_radio_on = on; }
    bool notice(std::string_view, std::string_view b) override { ++notices; last_notice = b; return accept_notice; }
    void hold_menu_controls(bool pad, bool all) override { ++holds; pad_held = pad; typing = all; }
    bool pad_held = false;
    int gestures = 0;
    void hold_gesture_controls() override { ++gestures; }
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
    void ask(MediaCommand c, double v) override { log.push_back(c); asked = v; }
    void hold_when_idle(bool on) override { idle_hold = on; }
    double asked = -1; bool idle_hold = true;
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
    Playlist p(1);
    CHECK(p.current() == kNone && !p.next() && p.upcoming(5, true).empty());
    p.prev();
    p.set({10, 11, 12, 13, 14});
    CHECK(p.current() == 10 && (p.prev(), p.current()) == 14 && p.next() && p.current() == 10);
    CHECK(p.upcoming(3, false) == std::vector<size_t>({11, 12, 13}) && p.upcoming(9, true).size() == 4);
    p.next();
    p.set_shuffle(true);
    CHECK(p.current() == 11);
    size_t last = 11;
    std::vector<int> times(5);
    for (int i = 0; i < 40; ++i) { p.next(); CHECK(p.current() != last); last = p.current(); ++times[last - 10]; }
    for (int n : times) CHECK(n >= 7 && n <= 9); // cada vuelta pasa una vez por todas
    p.set_shuffle(false);
    CHECK(p.current() == last && p.jump(12) && p.current() == 12 && !p.jump(99));
    // Sin repetición, la última es la última.
    CHECK(p.next(false) && p.next(false) && p.current() == 14 && !p.next(false) && p.current() == 14 && p.upcoming(5, false).empty());
    // La lista cambia mientras suena: se sigue desde la misma canción, o por donde iba si la han quitado.
    p.jump(12); p.set({9, 10, 12, 13}, 12); CHECK(p.current() == 12 && p.next() && p.current() == 13);
    p.jump(12); p.set({9, 10, 13}, 12); CHECK(p.next() && p.current() == 13);
    p.set({}, 13); CHECK(p.current() == kNone && !p.next());
}

static void test_acoustics() {
    Config c;
    Listener l; // mira a +y; derecha = +x
    Cabin closed, open;
    open.door[0] = 1; open.window[0] = open.window[1] = 1;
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
        Cabin k; for (auto& d : k.door) d = any(); k.roof = any(); k.window[rng() % 4] = any(); k.speed = any();
        Listener q; q.pos = {any(), any(), any()}; q.yaw = any();
        auto t = exterior(c, k, q, {any(), any(), any()}, {any(), any(), any()});
        sane &= t.gain >= 0 && t.gain <= 1 && t.cutoff_hz >= 60 && t.cutoff_hz <= 20000 && t.pan >= -1 && t.pan <= 1 && t.width >= 0 && t.width <= 1;
    }
    CHECK(sane);
}

static void test_filter() {
    auto level = [](double hz, float fc, float bass = 1) {
        SpatialProcessor p;
        p.set_target({1, fc, 0, 1, 0.06f, bass});
        std::vector<float> b(kRate * 2);
        for (uint32_t i = 0; i < kRate; ++i) b[i * 2] = b[i * 2 + 1] = float(0.5 * std::sin(2 * kPi * hz * i / kRate));
        p.process(b.data(), kRate, 1);
        double e = 0;
        for (uint32_t i = kRate / 2; i < kRate; ++i) e += b[i * 2] * b[i * 2];
        return std::sqrt(e / (kRate / 2)) / (0.5 / std::sqrt(2));
    };
    CHECK(std::fabs(level(1000, 20000) - 1) < 0.01);
    CHECK(level(100, 480) > 0.95 && level(4800, 480) < 0.02);
    CHECK(std::fabs(level(40, 20000) - 1) < 0.01 && level(40, 20000, 0.5f) < 0.6 && level(2000, 20000, 0.5f) > 0.97); // solo graves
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
    App::Options opt{false, false, 0, {}};
    bool wheel_spotify = false; // sin esto, elegirla en la rueda pone Spotify
    bool per_car = false; // casi todas las pruebas quieren Vice Audio en cualquier coche
    void open(bool media = true) {
        app = std::make_unique<App>(dir, game, media ? std::make_unique<FakeMedia>(ms, log, media_on) : nullptr, opt);
        app->config_for_tests().per_car = per_car;
        app->config_for_tests().wheel_spotify = wheel_spotify;
        wait_for([&] { return app->engine().status().has_track; });
    }
    void run(double seconds, Input in = {}) {
        for (double t = 0; t < seconds; t += 0.05) { app->tick(now += 0.05, in); in = {}; }
    }
    void key(Nav n) { Input i; i.nav = n; run(0.05, i); }
    Row row() { const View v = app->view(); const int i = v.selected - v.first; return i >= 0 && i < int(v.rows.size()) ? v.rows[size_t(i)] : Row{}; }
    Row row(const std::string& label) { for (auto& x : app->view().rows) if (x.label == label) return x; return {}; }
    bool select(const std::string& label) { // recorre la pantalla entera, también las filas dobles
        for (int i = 0; i < 80; ++i) {
            if (row().label == label) return true;
            if (row().half) { key(Nav::Right); if (row().label == label) return true; key(Nav::Left); }
            key(Nav::Down);
        }
        std::printf("  no está: %s\n", label.c_str());
        ++failures;
        return false;
    }
    void pick(const std::string& label) { if (select(label)) key(Nav::Accept); }
    void tab(int n) { while (app->view().tab != n) key(Nav::TabNext); }
    void focus(Icon i) { // botón del reproductor
        for (int f = 0; f < 4; ++f) key(Nav::Up);
        for (int f = 0; f < 4; ++f, key(Nav::Down)) {
            View v = app->view();
            if (v.focus != 1 && v.focus != 2) continue;
            for (int k = 0; k < 6; ++k) key(Nav::Left);
            for (int k = 0; k < 6; ++k, key(Nav::Right)) { v = app->view(); const auto& b = v.focus == 2 ? v.actions : v.transport; if (b[size_t(v.column)].icon == i) return; }
        }
        std::printf("  no hay botón %d\n", int(i));
        ++failures;
    }
    void press(Icon i) { focus(i); key(Nav::Accept); }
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
    r.run(0.1); pull(e, 48000); CHECK(e.audible_level() < closed * 1.3f); // sin saltos
    r.run(2); pull(e, 48000);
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
    CHECK(v.open && !v.docked && v.tabs.size() == 5 && v.heading == "Vice Music" && r.game.holds > 0 && !r.game.claimed);
    r.pick("Emisora");
    CHECK(r.app->config().active);
    r.tab(4); r.select("Volumen");
    r.key(Nav::Left);
    CHECK(std::fabs(r.app->config().volume - 0.75f) < 1e-4f);
    for (int i = 0; i < 30; ++i) r.key(Nav::Right);
    CHECK(r.app->config().volume == 1);
    r.tab(3);
    CHECK(r.app->view().layout == View::Layout::Player && r.app->view().transport[size_t(r.app->view().column)].icon == Icon::Pause); // se abre sobre reproducir
    const auto serial = r.app->engine().status().serial;
    r.press(Icon::Next);
    CHECK(wait_for([&] { return r.app->engine().status().serial != serial; }));
    r.press(Icon::Pause);
    CHECK(!r.app->engine().playing());
    r.run(2);
    CHECK(wait_for([&] { Config c; Config::load(r.dir / "vice-audio.ini", c); return c.volume == 1 && c.active; }));
    r.key(Nav::Back);
    CHECK(!r.app->view().open);
}

static void test_app_spotify() {
    Rig r("app4");
    r.ms.available = r.ms.running = true; r.ms.track = {"Tema", "Grupo"}; r.ms.position = 1; r.ms.duration = 100;
    r.enter(1);
    r.run(0.1, Rig::toggle());
    CHECK(r.log.empty() && !r.media_on); // con música local Spotify ni se consulta
    r.run(0.1, Rig::menu());
    r.pick("Fuente");
    r.run(0.2);
    CHECK(r.media_on && r.ms.playing && !r.app->engine().playing());
    CHECK(r.app->view().title == "Tema");
    r.tab(3);
    { // solo los botones que Spotify acepta ahora
        const View v = r.app->view();
        CHECK(v.transport.size() == 3 && v.actions.size() == 1 && !v.can_seek && v.volume < 0);
    }
    r.press(Icon::Next);
    CHECK(r.log.back() == MediaCommand::Next);
    r.press(Icon::Pause); r.run(1);
    CHECK(!r.ms.playing);
    r.press(Icon::Play); r.run(0.2);
    CHECK(r.ms.playing);
    r.ms.can_shuffle = r.ms.can_repeat = r.ms.can_seek = true; r.run(0.2);
    CHECK(r.app->view().transport.size() == 5 && r.app->view().can_seek);
    r.press(Icon::Shuffle); CHECK(r.log.back() == MediaCommand::Shuffle);
    r.press(Icon::Repeat); CHECK(r.log.back() == MediaCommand::Repeat);
    for (int i = 0; i < 4; ++i) r.key(Nav::Up);
    r.key(Nav::Right); CHECK(r.log.back() == MediaCommand::Seek);
    r.ms.can_prev = false; r.run(0.2); CHECK(r.app->view().transport.size() == 4);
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
    q.pick("Fuente");
    CHECK(q.app->config().source == Source::Local);
}

static void test_app_wheel() {
    Rig r("app6");
    r.enter(1);
    r.game.s.wheel = Wheel::NotTuned; r.game.s.game_radio_on = true;
    r.run(1);
    r.game.s.wheel = Wheel::Tuned; r.run(0.7);
    CHECK(r.app->config().active && r.app->engine().playing() && r.game.radio_calls == 0);
    r.game.s.wheel = Wheel::NotTuned; r.run(0.7);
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
    std::ofstream(d / "Mix.m3u8", std::ios::binary) << "\xEF\xBB\xBF#EXTM3U\r\n# canción\tcon tabulador\r\n#EXTINF:1,x\r\nRock\\b.wav\r\nhttp://ejemplo/x.mp3\r\n\\\\servidor\\x\\y.mp3\r\n//servidor/x/z.mp3\r\nno-existe.mp3\r\nnota.txt\r\n"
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
    CHECK(s.find("http://ejemplo") != std::string::npos && s.find("servidor") != std::string::npos && s.find("b.wav") == std::string::npos && s.find("#EXTINF:1,x") == std::string::npos && s.find("# canción\tcon tabulador") != std::string::npos);
    // Una lista gigantesca no se trunca al editarla.
    { std::ofstream g(d / "Gorda.m3u8", std::ios::binary); g << std::string(5 << 20, '#'); }
    CHECK(!m3u_add(d / "Gorda.m3u8", lib.tracks[0]) && fs::file_size(d / "Gorda.m3u8") == (5u << 20));
    fs::remove(d / "Gorda.m3u8");

    Engine e(false);
    e.set_library(d, "Rock");
    CHECK(wait_for([&] { return e.status().has_track; }));
    CHECK(e.status().list == "Rock" && e.status().count == 2);
    auto items = [&](const char* n) { const auto l = e.library(); const auto* v = l->resolve(n); return v ? int(v->size()) : -1; };
    auto said = [&](const char* t) { return wait_for([&] { return e.status().note.find(t) != std::string::npos; }); };
    e.create_list({}, d / "a.wav");
    CHECK(wait_for([&] { return items("Lista 1") == 1; }) && fs::exists(d / "Lista 1.m3u8"));
    e.play("Lista 1");
    CHECK(wait_for([&] { return e.status().list == "Lista 1" && e.status().track.title == "a"; }));
    const auto serial = e.status().serial;
    e.edit_list("Lista 1", d / "a.wav", true); CHECK(said("Ya estaba en Lista 1"));
    e.edit_list("Rock", d / "a.wav", true); CHECK(said(".m3u8"));
    e.edit_list("Lista 1", d / "Rock/b.wav", true); e.edit_list("Lista 1", d / "Rock/Vivo/c.wav", true);
    CHECK(wait_for([&] { return items("Lista 1") == 3; }));
    e.move_in_list("Lista 1", d / "Rock/Vivo/c.wav", -1);
    CHECK(wait_for([&] { auto v = read_m3u(d / "Lista 1.m3u8", d); return v.size() == 3 && v[1].filename() == "c.wav"; }));
    e.move_in_list("Lista 1", d / "a.wav", -1); // ya es la primera
    e.edit_list("Lista 1", d / "a.wav", false);
    CHECK(wait_for([&] { return items("Lista 1") == 2; }) && e.status().serial == serial); // lo que suena no se corta
    e.rename_list("Lista 1", "  Conducción: noche  ");
    CHECK(wait_for([&] { return items("Conducción noche") == 2; }) && fs::exists(d / path_from_utf8("Conducción noche.m3u8")) && !fs::exists(d / "Lista 1.m3u8"));
    CHECK(wait_for([&] { return e.status().list == "Conducción noche"; }) && e.status().serial == serial);
    e.rename_list("Conducción noche", "Mix"); CHECK(said("Ya existe"));
    e.rename_list("Conducción noche", "???"); CHECK(said("no vale"));
    e.create_list("Mix"); CHECK(said("Ya existe Mix"));
    e.delete_list("Vieja"); CHECK(said(".m3u8"));
    e.delete_list("Conducción noche");
    CHECK(wait_for([&] { return items("Conducción noche") == -1; }) && fs::exists(d / path_from_utf8("Conducción noche.m3u8.bak")));
    CHECK(wait_for([&] { return e.status().list == "Toda la música"; }) && e.status().serial == serial);
    // Favoritos: una lista más, que se crea la primera vez.
    CHECK(!e.library()->favorites());
    e.toggle_favorite(d / "a.wav"); CHECK(wait_for([&] { return items("Favoritos") == 1; }) && e.library()->favorite[e.library()->find(d / "a.wav")]);
    e.toggle_favorite(d / "a.wav"); CHECK(wait_for([&] { return items("Favoritos") == 0; }) && fs::exists(d / "Favoritos.m3u8"));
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
    r.tab(4); r.select("Emisora en la rueda"); r.key(Nav::Right);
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

// La rueda manda: elegirla pone Spotify, elegir otra lo pausa y volver a elegirla lo reanuda, sin abrir el menú.
// hold: el juego conserva la emisora con la radio apagada. deaf: el juego siempre dice que la radio está apagada.
static void wheel_story(bool own, bool hold, bool deaf, bool foot) {
    Rig r("wheel");
    r.wheel_spotify = true; r.ms.available = true; r.app->shutdown(); r.open();
    auto& c = r.app->config_for_tests();
    if (!own) c.wheel_carrier = 0x8AA15692;
    r.game.keeps_dial = hold;
    const uint32_t mine = own ? 0x777 : 0x8AA15692;
    if (foot) r.game.s.worn = own ? 0 : 1; else r.enter(1);
    const auto tune = [&](uint32_t h) {
        r.game.s.wheel = !own ? Wheel::Unavailable : h == mine ? Wheel::Tuned : Wheel::NotTuned;
        r.game.s.station = h; r.game.s.dial = deaf ? h : 0; r.game.s.game_radio_on = h && !deaf;
    };
    const auto plays = [&] { return c.active && c.source == Source::Spotify && r.ms.playing; };
    c.phones_radio = false;
    tune(0xAA); r.run(6);
    CHECK(!c.active && !r.ms.playing);
    tune(mine); r.run(1.2); CHECK(plays());
    CHECK(own ? r.game.radio_calls == 0 : deaf || !r.game.s.game_radio_on); // la propia no emite nada: no hay radio que apagar
    tune(0xBB); r.run(1); // enseguida, sin esperar a nada
    CHECK(!c.active && !r.ms.playing && (deaf || r.game.s.game_radio_on));
    tune(mine); r.run(1.2); CHECK(plays());
    r.run(8); CHECK(plays());
    tune(0xCC); r.run(1); CHECK(!plays() && !c.active);
    tune(mine); r.run(1.2); CHECK(plays());
    { Input i; i.play = true; r.run(1, i); } CHECK(!r.ms.playing && c.active); // la pausa con la tecla...
    tune(0xAA); r.run(1); tune(mine); r.run(1.2); CHECK(plays()); // ...no impide que elegirla la ponga
    for (uint32_t h : {0xA1u, 0xA2u, 0xA3u}) { tune(h); r.run(0.2); }
    tune(mine); r.run(1); CHECK(plays()); // dar la vuelta a la rueda no la corta
    if (own && !deaf) { r.game.s.game_radio_on = false; r.run(3); CHECK(!plays()); r.game.s.game_radio_on = true; r.run(1); CHECK(plays()); } // apagar y encender
    r.app->shutdown(); std::ifstream f(r.dir / "rueda.txt");
    const std::string log((std::istreambuf_iterator<char>(f)), {});
    CHECK(log.find("elegida en la rueda") != std::string::npos && log.find("se para Vice Music") != std::string::npos && log.find("objetivo=sonar") != std::string::npos);
    CHECK(log.find("Tono") == std::string::npos);
}

static void test_app_wheel_choice() {
    for (bool own : {true, false}) for (bool hold : {false, true}) for (bool deaf : {false, true}) for (bool foot : {false, true}) {
        const int before = failures;
        wheel_story(own, hold, deaf, foot);
        if (failures != before) std::printf("  ^ propia=%d conserva=%d sorda=%d a pie=%d\n", own, hold, deaf, foot);
    }
    { // encendida y en pausa desde antes: elegir la emisora la pone igual (hasta 0.6.3 no hacía nada)
        Rig r("wheel2"); r.wheel_spotify = true; r.ms.available = true; r.app->shutdown(); r.open();
        auto& c = r.app->config_for_tests(); c.wheel_carrier = 0x8AA15692; r.enter(1);
        r.run(0.5, Rig::toggle()); r.run(6); CHECK(c.active && c.source == Source::Local);
        r.game.s.station = 0x8AA15692; r.game.s.game_radio_on = true; r.run(1.5);
        CHECK(c.active && c.source == Source::Spotify && r.ms.playing && !r.game.s.game_radio_on);
    }
    { // elegida a los dos segundos de subir: antes se perdía para siempre
        Rig r("wheel3"); r.wheel_spotify = true; r.ms.available = true; r.app->shutdown(); r.open();
        auto& c = r.app->config_for_tests(); c.wheel_carrier = 0x8AA15692;
        r.enter(1); r.game.s.game_radio_on = true; r.game.s.station = 0xAA; r.run(1.5);
        r.game.s.station = 0x8AA15692; r.run(1.2); CHECK(c.active && r.ms.playing);
        r.app->shutdown();
    }
    { // un coche que ya traía puesta la original no la enciende; el que trae la propia, sí, y sin quitar una pausa
        Rig r("wheel4"); r.wheel_spotify = true; r.ms.available = true; r.per_car = true; r.app->shutdown(); r.open();
        auto& c = r.app->config_for_tests(); c.wheel_carrier = 0x8AA15692;
        r.enter(1); r.game.s.game_radio_on = true; r.game.s.station = 0x8AA15692; r.run(8); CHECK(!c.active);
        r.leave(); r.game.s.game_radio_on = false; r.game.s.wheel = Wheel::NotTuned; r.run(3);
        r.enter(2); r.game.s.wheel = Wheel::Tuned; r.game.s.station = 0x777; r.game.s.game_radio_on = true; r.run(1); r.game.s.wheel = Wheel::NotTuned; r.game.s.station = 0xAA; r.run(1);
        r.game.s.wheel = Wheel::Tuned; r.game.s.station = 0x777; r.run(1); CHECK(c.active && r.ms.playing);
        r.leave(3); r.game.s.wheel = Wheel::NotTuned; r.game.s.game_radio_on = false; r.run(3); CHECK(c.active); // sigue en el coche
        r.enter(2); r.game.s.wheel = Wheel::Tuned; r.game.s.game_radio_on = true; r.run(2); CHECK(c.active && r.ms.playing && r.game.radio_calls == 0);
        { Input i; i.play = true; r.run(1, i); } CHECK(!r.ms.playing);
        r.leave(3); r.game.s.wheel = Wheel::NotTuned; r.game.s.game_radio_on = false; r.run(3);
        r.enter(2); r.game.s.wheel = Wheel::Tuned; r.game.s.game_radio_on = true; r.run(3); CHECK(c.active && !r.ms.playing);
    }
}

// Lo que falló dentro del juego: con Vice Audio encendida no hay ninguna original sonando y la fila no hacía nada.
static void test_app_carrier_list() {
    Rig r("app7b");
    r.app->config_for_tests().own_station = Config::OwnStation::Off;
    r.enter(1); r.run(0.5, Rig::toggle()); r.run(6);
    CHECK(r.app->config().active && !r.game.s.game_radio_on && !r.game.need.stations);
    r.run(0.1, Rig::menu()); r.run(0.1); CHECK(r.game.need.stations);
    r.tab(4); r.select("Emisora en la rueda");
    auto& c = r.app->config();
    r.key(Nav::Right); CHECK(c.wheel_carrier == 0 && r.row().value == "Ninguna"); // sin lista ni emisora, lo dice
    r.game.list = {0xA1, 0xA2, 0x8AA15692};
    r.key(Nav::Right); CHECK(c.wheel_carrier == 0xA1 && r.row().value == "1 de 3");
    r.key(Nav::Right); CHECK(c.wheel_carrier == 0xA2);
    r.key(Nav::Right); CHECK(c.wheel_carrier == 0x8AA15692 && r.row().value == "WKTT");
    r.key(Nav::Right); CHECK(c.wheel_carrier == 0);
    r.key(Nav::Left); CHECK(c.wheel_carrier == 0x8AA15692);
    r.key(Nav::Left); CHECK(c.wheel_carrier == 0xA2 && r.row().value == "2 de 3");
    r.key(Nav::Accept); CHECK(c.wheel_carrier == 0);
    r.key(Nav::Accept); CHECK(c.wheel_carrier == 0xA1);
    r.key(Nav::Right); r.key(Nav::Back); r.run(1);
    CHECK(c.active && !r.game.s.game_radio_on);
    r.run(0.1, Rig::toggle()); r.run(6); // apagada; ahora, desde la rueda
    r.game.s.game_radio_on = true; r.game.s.station = 0xA1; r.run(6); CHECK(!c.active);
    r.game.s.station = 0xA2; r.run(1.5);
    CHECK(c.active && !r.game.s.game_radio_on);
    // Otra añadida por otro mod no está en la lista, pero se puede elegir después de oírla.
    r.run(6); r.game.s.station = 0xEE; r.game.s.game_radio_on = true; r.run(1); CHECK(!c.active);
    r.run(0.1, Rig::menu()); r.tab(4); r.select("Emisora en la rueda");
    r.key(Nav::Accept); r.key(Nav::Accept); CHECK(c.wheel_carrier == 0xEE && r.row().value == "Elegida");
}

// La radio original encendida a pie, con auriculares, pone Vice Audio; encenderla otra vez devuelve la original.
static void test_app_headphone_radio() {
    Rig r("app7c");
    auto radio = [&](uint32_t st) { r.game.s.game_radio_on = st != 0; if (st) r.game.s.station = st; };
    auto& c = r.app->config();
    r.game.s.worn = 1; radio(0xA1); r.run(6);
    CHECK(!c.active && r.game.radio_calls == 0); // ya estaba encendida: no es una pulsación
    radio(0); r.run(2); radio(0xA1); r.run(1);
    CHECK(c.active && !r.game.s.game_radio_on && r.app->engine().playing());
    r.run(6); radio(0xA1); r.run(4);
    CHECK(!c.active && r.game.s.game_radio_on); // otra vez: la original, y se queda
    radio(0); r.run(2); radio(0xB2); r.run(4);
    CHECK(!c.active && r.game.s.game_radio_on); // ha elegido otra emisora en la rueda: se respeta
    radio(0); r.run(0.2); radio(0xB2); r.run(4); CHECK(!c.active); // silencio al cambiar de emisora
    radio(0); r.run(2); radio(0xB2); r.run(1); CHECK(c.active);
    r.run(6, Rig::toggle()); CHECK(!c.active); // apagar con la tecla no la vuelve a encender
    radio(0); r.run(2); r.enter(1); radio(0xB2); r.run(8); CHECK(!c.active); // la del coche es la del coche
    r.leave(); r.run(8); CHECK(!c.active); // sigue sonando al bajar
    radio(0); r.run(2); r.game.s.blocked = true; r.run(3); r.game.s.blocked = false; radio(0xB2); r.run(4); CHECK(!c.active); // la repone el juego tras una cinemática
    r.game.s.worn = 0; r.run(4); radio(0); r.run(2); radio(0xB2); r.run(5); CHECK(!c.active); // sin auriculares
    r.game.s.worn = -1; radio(0); r.run(4); radio(0xB2); r.run(3); CHECK(c.active); // vestuario ilegible: la propia radio es el indicio
    r.run(0.1, Rig::toggle()); r.run(6); r.game.s.worn = 1;
    r.app->config_for_tests().phones_radio = false; radio(0); r.run(2); radio(0xB2); r.run(4); CHECK(!c.active);
    CHECK(!Config::parse(c.serialize()).phones_radio && Config{}.phones_radio);
}

// Del coche a los auriculares y vuelta: la misma canción, sin pausas ni saltos.
static void test_app_handover() {
    {
        Rig r("app7d");
        r.app->config_for_tests().source = Source::Spotify;
        r.ms.available = true; r.ms.playing = true; r.game.s.worn = 1;
        r.enter(1); r.run(0.5, Rig::toggle()); r.run(3); r.log.clear();
        r.leave(); r.run(5); r.enter(2); r.run(5); r.leave(); r.run(5);
        CHECK(r.log.empty() && r.ms.playing); // ni una orden a Spotify
        r.game.s.worn = 0; r.game.s.source_pos = {500, 0, 0}; r.run(6); CHECK(!r.ms.playing);
        r.game.s.worn = 1; r.run(2); CHECK(r.ms.playing); // al ponérselos sigue, esté donde esté el coche
        for (auto o : r.log) CHECK(o == MediaCommand::Play || o == MediaCommand::Pause); // nunca salta
    }
    Rig r("app7e");
    r.game.s.worn = 1; r.enter(1); r.run(0.5, Rig::toggle());
    auto& e = r.app->engine();
    pull(e, 24000);
    const double at = e.status().position; const auto track = e.status().serial;
    r.leave(); r.run(1);
    CHECK(e.playing() && e.status().serial == track && std::fabs(e.status().position - at) < 0.2);
}

// Spotify de verdad tarda en obedecer: la orden se cumple y se ve más tarde.
static void test_pilot_lag() {
    for (double lag : {0.1, 0.4, 0.8, 1.5}) for (double away = 0.1; away < 4; away += 0.1) {
        MediaPilot p;
        bool playing = false;
        std::vector<std::pair<double, bool>> due;
        double t = 0;
        auto run = [&](MediaGoal g, double sec) {
            for (double end = t + sec; t < end; t += 0.05) {
                for (auto& [at, v] : due) if (at >= 0 && t >= at) { playing = v; at = -1; }
                p.set_goal(g, t);
                MediaStatus s; s.available = true; s.playing = playing;
                if (const auto o = p.step(s, t); o != MediaPilot::Order::None) due.push_back({t + lag, o == MediaPilot::Order::Play});
            }
        };
        run(MediaGoal::Play, 6);
        run(MediaGoal::Hold, away); // se aleja y vuelve
        run(MediaGoal::Play, 10);
        CHECK(playing && !p.user_paused());
        // Y la pausa de verdad sigue siendo del usuario, también tras alejarse y volver.
        playing = false; run(MediaGoal::Play, 3); CHECK(p.user_paused());
        run(MediaGoal::Hold, away); run(MediaGoal::Play, 10); CHECK(!playing && p.user_paused());
    }
    // Pausa por el juego cumplida justo al volver; el jugador pausa 1 o 2 segundos después: es suya.
    for (double soon : {1.0, 1.5, 2.0, 3.0}) {
        MediaPilot p;
        MediaStatus s; s.available = true;
        double t = 0;
        const auto step = [&](MediaGoal g, bool playing) { t += 0.25; p.set_goal(g, t); s.playing = playing; return p.step(s, t); };
        step(MediaGoal::Play, false); step(MediaGoal::Play, true);
        CHECK(step(MediaGoal::Hold, true) == MediaPilot::Order::Pause);
        CHECK(step(MediaGoal::Play, false) == MediaPilot::Order::Play); // ya había callado
        for (double q = 0; q < soon; q += 0.25) step(MediaGoal::Play, true);
        int orders = 0;
        for (int i = 0; i < 40; ++i) orders += step(MediaGoal::Play, false) != MediaPilot::Order::None;
        CHECK(p.user_paused() && orders == 0);
    }
}

// Volver al coche recupera la música aunque el juego encienda su radio tarde, al arrancar el motor.
static void test_app_return() {
    for (double late : {0.5, 3.0, 6.0, 12.0}) for (bool sp : {false, true}) {
        Rig r("app7g");
        auto& c = r.app->config_for_tests();
        if (sp) { c.source = Source::Spotify; r.ms.available = true; }
        const auto sounds = [&] { return sp ? r.ms.playing : r.app->engine().playing(); };
        r.game.s.worn = 0;
        r.enter(1); r.run(0.5, Rig::toggle()); r.run(6); CHECK(sounds());
        r.leave(5); r.run(3);
        r.game.s.source_pos = {500, 0, 0}; r.run(6); CHECK(!sounds() && c.active); // pausa por distancia
        r.enter(1); r.run(late);
        r.game.s.game_radio_on = true; r.game.s.station = 0xA1; r.run(3); // la enciende el juego
        CHECK(c.active && sounds() && !r.game.s.game_radio_on);
        r.run(20); r.game.s.game_radio_on = true; r.game.s.station = 0xB2; r.run(3); // esta vez, el jugador
        CHECK(!c.active && r.game.s.game_radio_on && c.source == (sp ? Source::Spotify : Source::Local));
    }
    // Parado con el motor apagado mucho rato: al arrancar vuelve la radio del juego, no el jugador.
    Rig r("app7h");
    r.enter(1); r.run(0.5, Rig::toggle()); r.run(30);
    r.game.s.engine_off = true; r.run(60); r.game.s.engine_off = false; r.run(1);
    r.game.s.game_radio_on = true; r.game.s.station = 0xA1; r.run(3);
    CHECK(r.app->config().active && !r.game.s.game_radio_on);
    // Pausa del jugador: bajar, alejarse y volver no la quita.
    Input p; p.play = true; r.run(1, p); CHECK(!r.app->sounding_for_tests() && r.app->pause_reason() == "En pausa");
    r.leave(500); r.run(6); r.enter(1); r.run(6); CHECK(!r.app->sounding_for_tests());
    r.run(1, p); CHECK(r.app->sounding_for_tests() && r.app->pause_reason().empty());
    r.leave(500); r.run(6); CHECK(r.app->pause_reason() == "En pausa: estás lejos del coche");
    r.enter(1); r.run(2); r.game.s.scripted_radio = true; r.run(6); CHECK(r.app->pause_reason() == "En pausa: la misión usa la radio");
}

// Cada coche, lo suyo; los desconocidos y las misiones, su música original.
static void test_app_cars() {
    for (bool sp : {false, true}) {
        Rig r("app7m");
        auto& c = r.app->config_for_tests();
        auto& g = r.game.s;
        c.per_car = true;
        if (sp) { c.source = Source::Spotify; r.ms.available = true; }
        const Source mine = c.source;
        const auto sounds = [&] { // la local calla antes de detenerse: cuenta lo que se oye
            if (sp) return r.ms.playing;
            pull(r.app->engine(), 96000);
            return r.app->engine().playing() && r.app->engine().audible_level() > 0.01f;
        };
        const auto both = [&](double sec) { for (double t = 0; t < sec; t += 0.05) { r.run(0.05); if (t > 1.5 && g.in_vehicle && g.game_radio_on && sounds()) return true; } return false; };
        const auto enter = [&](uint64_t id, uint64_t model, int stolen, bool radio = true) { r.enter(id); g.vehicle_model = model; g.stolen = stolen; g.game_radio_on = radio; g.station = radio ? 0xA1 : 0; };
        g.character = 1; g.mission = 0; g.worn = 1;
        r.run(1, Rig::toggle()); r.run(1); CHECK(c.active && sounds());             // a pie, con auriculares
        enter(10, 500, 1); CHECK(!both(8));                                           // coche de un desconocido
        CHECK(!sounds() && g.game_radio_on && c.active && r.app->pause_reason() == "Suena la radio de este vehículo");
        g.stolen = 0; r.run(8); CHECK(c.cars.empty());                                // y no se apunta nada
        r.leave(2); r.run(3); CHECK(sounds()); g.worn = 0; r.run(5); CHECK(!sounds() && !r.game.need.source); // aquel coche no suena a lo nuestro
        enter(20, 600, 0); r.run(3); CHECK(!sounds());                               // el suyo, la primera vez
        r.run(0.1, Rig::toggle()); r.run(8); CHECK(sounds() && !g.game_radio_on && c.active);
        CHECK(c.cars.size() == 1 && c.cars[0].who == 1 && c.cars[0].model == 600 && c.cars[0].choice == (sp ? CarChoice::Spotify : CarChoice::Local));
        r.leave(500); r.run(5); CHECK(!sounds());
        enter(30, 500, 0); CHECK(!both(6)); CHECK(!sounds() && g.game_radio_on);     // otro ajeno
        r.leave(500); r.run(3); enter(20, 600, 0); CHECK(!both(6)); CHECK(sounds() && !g.game_radio_on); // vuelve al suyo
        // Sintonizar una original en otro coche lo deja así, y no cambia el suyo.
        r.leave(500); r.run(2); enter(40, 700, 0); r.run(6); r.run(0.1, Rig::toggle()); r.run(6); CHECK(sounds());
        g.game_radio_on = true; g.station = 0xC3; r.run(2); CHECK(!c.active && g.game_radio_on);
        r.leave(500); r.run(3); CHECK(!sounds()); enter(20, 600, 0); r.run(6); CHECK(sounds() && c.active && c.source == mine);
        r.leave(500); r.run(2); enter(40, 700, 0); r.run(6); CHECK(!sounds() && g.game_radio_on);
        // El otro personaje no hereda lo de este.
        r.leave(500); r.run(2); g.character = 2; r.run(1); enter(20, 600, 0); r.run(6); CHECK(!sounds() && g.game_radio_on);
        r.leave(500); r.run(2); g.character = 1; r.run(1); enter(20, 600, 0); r.run(6); CHECK(sounds());
        // La pausa del jugador se respeta al volver.
        Input p; p.play = true; r.run(1, p); CHECK(!sounds()); r.leave(500); r.run(3); enter(20, 600, 0); r.run(6); CHECK(!sounds()); r.run(1, p); CHECK(sounds());
        // Misión: música del guion, sin devolver la radio ni pisarla; al acabar, sigue.
        g.mission = 1; r.run(1); CHECK(sounds() && r.game.need.score); g.score = true; r.run(3); CHECK(!sounds() && !g.game_radio_on && r.app->pause_reason() == "En pausa: música de la misión");
        g.score = false; r.run(4); CHECK(sounds());
        r.leave(500); r.run(2); enter(50, 600, 0); r.run(6); CHECK(!sounds() && g.game_radio_on); // en una misión no basta con que se parezca
        r.leave(500); r.run(2); g.mission = 0;
        // Otra partida: se reconoce el modelo, si no es robado.
        r.app->shutdown(); r.per_car = true; r.open();
        auto& d = r.app->config_for_tests();
        CHECK(d.cars.size() == 2 && d.per_car);
        enter(99, 600, 1); r.run(6); CHECK(!sounds()); r.leave(500); r.run(2);
        enter(98, 600, -1); r.run(6); CHECK(!sounds()); r.leave(500); r.run(2);      // sin saber si es robado, original
        enter(97, 600, 0); r.run(1); CHECK(sounds()); g.stolen = 1; g.game_radio_on = false; r.run(5); CHECK(!sounds() && g.game_radio_on); // solo se parecía
        r.leave(500); r.run(2); enter(96, 600, 0); r.run(6); CHECK(sounds());
        // Modo de siempre.
        d.per_car = false; r.leave(500); r.run(2); enter(95, 123, 1); r.run(6); CHECK(sounds() && !g.game_radio_on);
    }
    // Al azar: pasado el margen de los primeros segundos, nunca las dos músicas a la vez.
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        Rig r("app7n");
        auto& c = r.app->config_for_tests();
        auto& g = r.game.s;
        c.per_car = true; c.source = Source::Spotify; r.ms.available = true;
        g.character = 1; g.mission = 0;
        std::mt19937 rng(seed);
        int clash = 0, played = 0, original = 0;
        for (int i = 0; i < 250 && !clash; ++i) {
            Input in;
            switch (rng() % 10) {
            case 0: case 1: case 2: if (!g.in_vehicle) { const uint64_t id = 1 + rng() % 5; r.enter(id); g.vehicle_model = 500 + id % 3; g.stolen = int(id % 3) - 1; g.game_radio_on = rng() % 4; g.station = g.game_radio_on ? 0xA1 : 0; } break;
            case 3: case 4: r.leave(rng() % 2 ? 2.0f : 500.0f); if (!g.worn) g.game_radio_on = false; break;
            case 5: g.worn = int(rng() % 2); if (!g.worn && !g.in_vehicle) g.game_radio_on = false; break;
            case 6: in.toggle = true; break;
            case 7: if (rng() % 2) in.play = true; else g.character = 3 - g.character; break;
            case 8: g.mission = int(rng() % 2); g.score = g.mission && rng() % 2; g.scripted_radio = g.mission && rng() % 3 == 0; break;
            default: if (g.in_vehicle) { g.game_radio_on = true; g.station = 0xB0 + rng() % 3; }
            }
            r.run(7, in);
            clash += g.in_vehicle && g.game_radio_on && r.ms.playing;
            clash += g.score && r.ms.playing;
            played += g.in_vehicle && r.ms.playing;
            original += g.in_vehicle && g.game_radio_on;
        }
        CHECK(!clash && played > 0 && original > 0);
        CHECK(c.cars.size() <= 6);
    }
    // Lo guardado, también con basura.
    Config a; a.per_car = false; a.cars = {{0xAB, 0x123456789ABCDEF0ull, CarChoice::Spotify}, {1, 2, CarChoice::Original}};
    const Config b = Config::parse(a.serialize());
    CHECK(!b.per_car && b.cars.size() == 2 && b.cars[0].model == a.cars[0].model && b.cars[0].who == 0xAB && b.cars[0].choice == CarChoice::Spotify && b.cars[1].choice == CarChoice::Original);
    std::string junk = "[vehicles]\n0x1 = spotify\n0x1-0x2x = local\n0x0-0x5 = local\n0x1-0x3 = nada\n = local\n";
    for (int i = 1; i < 300; ++i) junk += "0x1-0x" + std::to_string(i) + " = local\n";
    CHECK(Config::parse(junk).cars.size() == kCarNotes);
}

static void test_occlusion() {
    Config cfg;
    const auto in = [&](const Cabin& c) { return interior(cfg, c); };
    Cabin closed, one, all, roof, bike;
    one.window[0] = 1; all.window = {1, 1, 1, 1}; roof.roof = 1; bike.open_body = true;
    CHECK(in(closed).gain == 1 && in(closed).bass == 1 && in(one).gain < 1 && in(all).gain < in(one).gain && in(roof).gain < in(all).gain && in(bike).gain <= in(roof).gain);
    { Cabin back; back.window[2] = 1; CHECK(in(back).gain < 1 && in(back).gain > in(one).gain); Cabin boot, door; boot.door[5] = 1; door.door[0] = 1; CHECK(in(boot).gain < 1 && in(door).gain < in(boot).gain && cabin_openness_inside(back) < cabin_openness_inside(one)); } // delante se nota más que atrás
    // La velocidad solo importa con algo abierto, y no antes de unos 30 km/h.
    for (Cabin c : {closed, one, all, roof, bike}) {
        const auto still = in(c); c.speed = 7; CHECK(in(c).gain == still.gain);
        float last = still.gain;
        for (float v : {15.f, 25.f, 35.f, 90.f}) { c.speed = v; const auto t = in(c); CHECK(t.gain <= last && t.gain >= 0.55f && t.bass >= 0.3f); last = t.gain; }
        CHECK((last < still.gain) == (cabin_openness(c) > 0));
    }
    all.speed = NAN; CHECK(in(all).gain > 0.5f); all.speed = 0;
    cfg.cabin_sound = false; CHECK(in(all).gain == 1); cfg.cabin_sound = true;
    CHECK(headphones().gain == 1); // con auriculares, el coche no influye
    // Progresivo: bajar las cuatro de golpe no da saltos.
    CabinSmoother m; const Handle car{1, 1}; double t = 0;
    for (int i = 0; i < 30; ++i) m.step(closed, car, t += 1 / 60.0);
    float last = 1, step = 0;
    for (int i = 0; i < 240; ++i) { const float g = in(m.step(all, car, t += 1 / 60.0)).gain; step = std::max(step, last - g); CHECK(g <= last); last = g; if (i == 5) CHECK(g > 0.93f); }
    CHECK(step < 0.012f && last == in(all).gain);
    Cabin out = m.step(closed, {2, 2}, t += 0.01); CHECK(out.window[0] == 0); // otro coche: sin arrastrar el anterior
    m.step(all, {2, 2}, t += 0.01); out = m.step(all, {2, 2}, t += 5); CHECK(out.window[0] == 1); // tras una carga, directo
    // En la aplicación, dentro y al bajar.
    Rig r("app7l");
    r.enter(1); r.run(0.5, Rig::toggle()); r.run(2); r.game.s.cabin.window = {1, 1, 1, 1}; r.run(0.05); CHECK(r.game.need.cabin);
    r.run(3); CHECK(r.app->engine().playing());
}

static void test_app_output();
static void test_controls() {
    Rig r("app7i");
    r.run(0.2); CHECK(r.game.holds == 0);
    r.run(0.1, Rig::menu()); r.run(0.05); CHECK(r.game.holds > 0 && r.game.pad_held && !r.game.typing);
    auto kb = [&](Nav n = Nav::None) { Input i; i.nav = n; i.keyboard = true; r.run(0.05, i); };
    kb(); CHECK(!r.game.pad_held && !r.game.typing); // con teclado, correr, saltar y frenar siguen
    kb(Nav::TabNext); kb(); CHECK(!r.app->typing() && !r.game.typing);
    kb(Nav::Accept); CHECK(r.app->typing() && r.game.typing); // Intro: ahora sí
    r.run(9); CHECK(!r.app->typing()); kb(); CHECK(!r.game.typing); // sin escribir, vuelve a andar
    kb(Nav::TabPrev); r.run(0.1, Rig::menu()); CHECK(!r.app->menu_open());
    int n = r.game.holds; r.run(1); CHECK(r.game.holds == n); // cerrada: ni un control retenido
    Input i; i.releasing = true; r.run(0.05, i); CHECK(r.game.holds == n + 1 && r.game.pad_held); // B aún pulsado
    r.run(1); CHECK(r.game.holds == n + 1);
}

static void test_pad_quick() {
    TapHold t;
    CHECK(t.step(true, true, 1) == TapHold::None && t.step(false, true, 1.3) == TapHold::None && t.step(false, false, 1.4) == TapHold::Tap && t.step(false, false, 1.5) == TapHold::None);
    CHECK(t.step(true, true, 2) == TapHold::None && t.step(false, true, 2.5) == TapHold::Hold && t.step(false, true, 9) == TapHold::None && t.step(false, false, 9.1) == TapHold::None);
    t.step(true, true, 10); t.cancel(); CHECK(t.step(false, false, 10.1) == TapHold::None);
    Rig r("app7f");
    Input q; q.quick = q.gesture = true;
    auto& c = r.app->config();
    r.game.s.worn = 1;
    r.run(1, q); CHECK(c.active && r.app->engine().playing() && !r.app->menu_open() && r.game.gestures == 1);
    Input p; p.play = true; r.run(1, p); CHECK(!r.app->sounding_for_tests());
    r.run(1, q); CHECK(c.active && r.app->sounding_for_tests()); // en pausa: sigue
    r.run(1, q); CHECK(!c.active);
    Config k; k.pad_quick = false; CHECK(!Config::parse(k.serialize()).pad_quick && Config{}.pad_quick);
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
    q.game.s.blocked = false; q.run(0.8); CHECK(q.ms.playing);
    q.ms.can_next = false; q.run(0.1); const size_t n = q.log.size();
    Input next; next.next = true; q.run(0.1, next);
    CHECK(q.log.size() == n);
}

static void fuzz_ui(Rig& r, uint32_t seed, int steps, bool phone) {
    std::mt19937 rng(seed);
    for (int i = 0; i < steps; ++i) {
        if (phone) r.game.s.phone_open = rng() % 50;
        if (!r.app->menu_open()) r.run(0.05, Rig::menu());
        Input in;
        in.nav = Nav(1 + rng() % 10);
        if (rng() % 6 == 0) in.typed = "abz19 \b"[rng() % 7];
        r.run(0.05, in);
        const View v = r.app->view();
        if (v.open && v.layout != View::Layout::Player && !v.rows.empty()) {
            const int k = v.selected - v.first;
            if (k < 0 || k >= int(v.rows.size()) || v.first + int(v.rows.size()) > v.total || v.rows[size_t(k)].title) { CHECK(!"fila fuera de sitio"); break; }
        }
    }
}

static void test_app_pages() {
    Rig r("app10");
    std::ofstream(r.dir / "music/Mia.m3u8") << "b.wav\n";
    r.app->shutdown(); r.open();
    r.enter(1); r.run(0.5, Rig::toggle());
    r.run(0.1, Rig::menu());
    r.tab(2); r.pick("Playlists");
    CHECK(r.app->view().heading == "Playlists" && r.app->view().can_back && r.app->view().total == 2);
    r.pick("Mia"); r.pick("Reproducir");
    CHECK(wait_for([&] { auto s = r.app->engine().status(); return s.list == "Mia" && s.track.title == "b"; }));
    r.run(0.2); CHECK(r.row("b").mark && r.app->config().playlist == "Mia");
    r.key(Nav::Back); CHECK(r.app->view().heading == "Playlists" && r.row().label == "Mia" && r.row().mark); // recuerda dónde estaba
    r.app->config_for_tests().ui_auto_hide = 6;
    r.key(Nav::Down); r.run(5); CHECK(r.app->view().open);
    r.key(Nav::Up); r.run(5); CHECK(r.app->view().open); // cada pulsación renueva el plazo
    r.run(2); CHECK(!r.app->view().open);
    r.app->shutdown(); r.open();
    CHECK(r.app->engine().status().list == "Mia");
    r.app->config_for_tests().ui_window = false; r.game.holds = 0;
    r.run(1, Rig::menu());
    CHECK(!r.app->menu_open() && r.game.holds == 0); // sin ventana no se retienen los controles
    // Todas las filas de todas las páginas responden a todo sin romperse.
    r.app->config_for_tests().ui_window = true; r.app->config_for_tests().ui_auto_hide = 0;
    fuzz_ui(r, 5, 4000, false);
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
    double value = -1;
    bool extras = false;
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
        r.can_shuffle = r.can_repeat = r.can_seek = p->extras;
        return r;
    }
    bool command(MediaCommand c, double v) override {
        int d; { std::lock_guard l(p->m); d = p->delay_ms; }
        std::this_thread::sleep_for(std::chrono::milliseconds(d));
        std::lock_guard l(p->m);
        if (p->broken) throw 1;
        p->log.push_back(c);
        if (c >= MediaCommand::Shuffle) { p->value = v; return true; }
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
        // Tampoco se ve la lectura anterior a la orden, justo después de cumplirla.
        for (bool on : {false, true}) {
            CHECK(beat(*w, MediaGoal::Play, [&] { w->status(st); return st.playing != on && p->sounds() != on; }));
            w->user_play(on);
            bool lie = false;
            beat(*w, MediaGoal::Play, [&] { w->status(st); lie |= st.playing != on; return false; }, 400);
            CHECK(!lie && p->sounds() == on);
        }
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
    r.run(0.1, Rig::menu()); r.tab(3); r.press(r.ms.playing ? Icon::Pause : Icon::Play); r.run(0.5);
    CHECK(!r.ms.playing);
    r.game.s.ready = false; r.run(2); r.game.s.ready = true; r.run(2);
    CHECK(!r.ms.playing);
    // Errores repetidos: se pausa y se reanuda al recuperarse.
    r.run(0.1, Rig::menu()); r.tab(3); r.press(r.ms.playing ? Icon::Pause : Icon::Play); r.run(0.5);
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
    CHECK(radio_mod_of("C:\\LMB\\mods\\zTheBigRadVIo.dll") == "zthebigradvio.dll" && radio_mod_of("C:\\LMB\\mods\\zSpotifyRadioTrial.dll") == "zspotifyradiotrial.dll");
    CHECK(radio_mod_of("C:\\LMB\\bin\\vise\\plugins\\TheBigRadVIoVise.asi") == "thebigradviovise.asi" && radio_mod_of("C:/a/plugins/.vise-hot/SpotifyRadioVise.2.77.asi") == "spotifyradiovise.asi");
    for (const char* no : {"C:\\Windows\\spotify_radio.asi", "C:\\b\\plugins\\spotify_radio\\backup\\20261223\\plugins\\old\\spotify_radio.asi", "C:\\b\\plugins\\spotify_radio.dll",
             "C:\\b\\plugins\\spotify_radio.asi.off", "C:\\b\\plugins\\my_spotify_radio.asi", "C:\\b\\plugins\\ViceAudio.asi", "C:\\b\\plugins\\.vise-hot\\gta6-fm.asi",
             "C:\\b\\plugins\\gta6-fm.1.2.asi", "C:\\b\\mods\\TheBigRadVIoAudio.exe", "C:\\b\\zTheBigRadVIo.dll", "spotify_radio.asi", "", "\\"})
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
    r.run(0.1, Rig::menu()); r.pick("Emisora");
    CHECK(!r.app->config().active && r.row().value == "Bloqueada" && r.app->view().hint.find("otro.asi") != std::string::npos);
    r.tab(3); r.press(Icon::Play); r.key(Nav::Back);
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
    r.opt.radio_owed = 1; r.opt.on_radio_owed = [&](int b) { owed = b; };
    r.open(); owed = true;
    r.run(1); CHECK(!on() && r.app->engine().playing()); // sigue encendida: sin huecos
    r.run(1, Rig::toggle()); CHECK(on() && !owed);
    r.run(1, Rig::toggle()); CHECK(owed);
    r.app->shutdown();
    r.opt.safe = true; r.open(); // modo seguro: apagada, devuelve la original y recuerda el ajuste
    CHECK(!r.app->config().active); r.run(2);
    CHECK(on() && !owed && !r.app->engine().playing());
    r.app->config_for_tests().volume = 0.5f; r.run(0.1, Rig::menu()); r.tab(4); r.select("Volumen"); r.key(Nav::Left); r.run(3);
    r.app->shutdown(); r.opt = {false, false, 0, {}}; r.open();
    CHECK(r.app->config().active);
    // El modo seguro, sin Spotify, tampoco cambia la fuente guardada.
    r.app->config_for_tests().source = Source::Spotify; r.run(0.1, Rig::menu()); r.tab(4); r.pick("Audio espacial"); r.run(3);
    r.app->shutdown(); r.opt.safe = true; r.open(false);
    CHECK(r.app->config().source == Source::Local);
    r.run(0.1, Rig::menu()); r.tab(4); r.pick("Audio espacial"); r.run(3);
    r.app->shutdown(); r.opt.safe = false; r.open();
    CHECK(r.app->config().source == Source::Spotify && r.app->config().active);
}

// ---- 0.3.0 ----------------------------------------------------------------------------------------

static void test_config_030() {
    const auto f = tmp_dir("config030") / "vice-audio.ini";
    Config a, b;
    CHECK(a.output == Output::Auto && a.rule(Moment::Swim) == Rule::Mute && a.phone_app && !a.pad_shortcuts && !a.key_ears); // lo experimental, apagado
    for (Output m : {Output::Ears, Output::Car, Output::Phone, Output::Auto}) {
        a.output = m; a.rule(Moment::Swim) = Rule::Duck; a.phone_app = false; a.key_ears = parse_key("F7");
        std::ofstream(f, std::ios::binary) << a.serialize();
        CHECK(Config::load(f, b) && b.output == m && b.rule(Moment::Swim) == Rule::Duck && !b.phone_app && b.key_ears == a.key_ears && a.key_ears);
    }
    std::ofstream(f, std::ios::binary) << "[radio]\nheadphones = quizas\n"; // de 0.2.1 o editado a mano
    Config c;
    CHECK(Config::load(f, c) && c.output == Output::Auto && c.rule(Moment::Swim) == Rule::Mute && c.phone_app);
    CHECK(Config::parse("[radio]\nswim_pause = no\n").rule(Moment::Swim) == Rule::Keep); // ajuste de 0.3.0
    // 0.6.3: conversaciones y llamadas pasan a "baja" una vez, salvo que el jugador hubiera tocado alguna.
    const auto rules = [](const char* s) { const Config x = Config::parse(std::string("[situations]\n") + s); return std::string{char('0' + int(x.rule(Moment::Talk))), char('0' + int(x.rule(Moment::Call))), x.duck_new ? 'n' : '-'}; };
    CHECK(rules("conversations = keep\ncalls = keep\n") == "11n");
    CHECK(rules("conversations = duck\ncalls = keep\n") == "10-" && rules("conversations = mute\ncalls = mute\n") == "22-" && rules("conversations = keep\ncalls = mute\n") == "02-");
    CHECK(rules("") == "11-" && rules("defaults = 2\nconversations = keep\ncalls = keep\n") == "00-" && rules("conversations = keep\ncalls = keep\ndefaults = 2\n") == "00-");
    { Config x; x.rule(Moment::Talk) = x.rule(Moment::Call) = Rule::Keep; x.ui_popups = false; const Config y = Config::parse(x.serialize()); CHECK(y.rule(Moment::Talk) == Rule::Keep && y.rule(Moment::Call) == Rule::Keep && !y.duck_new && !y.ui_popups); } // elegido en 0.6.3: se queda
}

static void test_ears() {
    GameState s;
    s.ready = true;
    double t = 0;
    auto run = [&](EarsTracker& e, double sec, EarsMode m = EarsMode::Auto, bool act = false) { for (double k = 0; k < sec; k += 0.1) e.step(s, m, act, t += 0.1); return e.on(); };
    { // vestuario: ponérselos es inmediato; quitárselos, tras confirmarlo
        EarsTracker e;
        CHECK(!run(e, 1));
        s.worn = 1; CHECK(run(e, 0.1) && !e.guessed());
        s.worn = 0; CHECK(run(e, 1)); s.worn = 1; CHECK(run(e, 1)); // un cambio de ropa no corta
        s.worn = 0; CHECK(!run(e, 2));
        s.worn = 1; run(e, 0.1); s.worn = 0; CHECK(run(e, 3, EarsMode::Auto, true) && !run(e, 2, EarsMode::Auto, true)); // en el gimnasio, más paciencia
        s.worn = 1; run(e, 0.1); s.worn = -1; CHECK(run(e, 60)); // deja de saberse: se conserva lo último
        s.character = 1; CHECK(run(e, 0.1)); s.character = 2; CHECK(!run(e, 0.1)); // otro personaje: no hereda
    }
    s = {}; s.ready = true;
    { // sin vestuario, el indicio es la radio del juego sonando a pie
        EarsTracker e;
        s.game_radio_on = true; CHECK(!run(e, 0.5)); s.game_radio_on = false; run(e, 0.2); // la del coche, apagándose
        s.game_radio_on = true; CHECK(run(e, 1.5) && e.guessed());
        s.game_radio_on = false; CHECK(run(e, 60)); // la ha callado Vice Audio
        s.in_vehicle = true; s.game_radio_on = true; CHECK(!run(e, 5));
        s.in_vehicle = false; s.game_radio_on = false; CHECK(!run(e, 5));
    }
    s = {}; s.ready = true;
    { // regresión de 0.3.0: un indicio antiguo no puede con el vestuario, que dice que no los lleva
        EarsTracker e;
        s.game_radio_on = true; CHECK(run(e, 1.5) && e.guessed());
        s.worn = 0; CHECK(!run(e, 0.1) && !e.guessed());
        CHECK(!run(e, 30)); // la radio sigue sonando y sigue sin contar
        s.worn = -1; s.game_radio_on = false; CHECK(!run(e, 5)); // y no resucita al perder el dato
        s.game_radio_on = true; CHECK(run(e, 1.5));
        s.worn = 1; CHECK(run(e, 0.1) && !e.guessed());
        s.worn = 0; s.game_radio_on = false; CHECK(!run(e, 2));
    }
    { // los puestos tampoco duran para siempre sin noticias
        EarsTracker e;
        s = {}; s.ready = true; s.worn = 1; run(e, 1);
        s.worn = -1; CHECK(run(e, 170) && !run(e, 20));
    }
    { // Jason y Lucía, cada uno lo suyo
        EarsTracker e;
        s = {}; s.ready = true; s.character = 1; s.worn = 1; CHECK(run(e, 1));
        s.character = 2; s.worn = 0; CHECK(!run(e, 1));
        s.character = 1; s.worn = -1; CHECK(run(e, 1)); // Jason los llevaba y aún no hay lectura
        s.character = 2; CHECK(!run(e, 1));
        s.game_radio_on = true; CHECK(run(e, 1.5) && e.guessed());
        s.character = 1; s.worn = 0; CHECK(!run(e, 2)); // el indicio de Lucía no es de Jason
        s.character = 2; s.worn = -1; s.game_radio_on = false; CHECK(!run(e, 1)); // y no se conserva
        s.character = 3; CHECK(!run(e, 1)); s.character = 1; CHECK(!run(e, 1));
    }
    { // combinaciones al azar: con el vestuario leído, manda siempre pasada la tolerancia
        std::mt19937 rng(4);
        EarsTracker e;
        for (int i = 0; i < 4000; ++i) {
            s.worn = int(rng() % 3) - 1; s.game_radio_on = rng() % 2; s.in_vehicle = rng() % 4 == 0; s.character = rng() % 4;
            const double len = double(rng() % 50) / 10;
            const bool on = run(e, len);
            if (s.worn == 1 && len > 0) CHECK(on && !e.guessed());
            if (s.worn == 0 && len > 1.7) CHECK(!on);
        }
    }
    s = {}; s.ready = true;
    EarsTracker e;
    CHECK(run(e, 0.1, EarsMode::On)); s.worn = 1; CHECK(!run(e, 0.1, EarsMode::Off) && run(e, 0.1));
}

static void test_context() {
    ContextMachine m;
    GameState s;
    s.ready = true;
    double t = 0;
    bool ears = false, away = false, mission = false;
    auto run = [&](double sec) { for (double k = 0; k < sec; k += 0.1) m.step(s, ears, away, mission, t += 0.1); return m.now(); };
    CHECK(run(0.1) == Context::OnFoot);
    ears = true; CHECK(run(0.1) == Context::Ears);
    s.activity = true; CHECK(run(0.5) == Context::Ears && run(1) == Context::Activity);
    s.activity = false; CHECK(run(1) == Context::Activity && run(1.5) == Context::Ears);
    s.swimming = true; CHECK(run(1) == Context::Ears && run(1) == Context::Swimming); // un chapuzón no corta
    s.swimming = false; CHECK(run(1) == Context::Swimming && run(1) == Context::Ears);
    s.in_vehicle = true; CHECK(run(0.1) == Context::Vehicle);
    mission = true; CHECK(run(0.1) == Context::Mission); mission = false; run(0.1);
    s.blocked = true; s.why = Block::Cutscene; CHECK(run(0.3) == Context::Vehicle); away = true; CHECK(run(0.1) == Context::Cutscene);
    s.why = Block::Switch; CHECK(run(0.1) == Context::Switching);
    s.blocked = false; s.why = Block::None; CHECK(run(0.2) == Context::Switching); // aún estabilizándose
    s.ready = false; CHECK(run(0.1) == Context::Loading);
    Config c;
    const MomentTracker quiet;
    for (int i = 0; i < 10; ++i) for (bool e : {false, true}) for (ExitMode x : {ExitMode::World, ExitMode::Pause, ExitMode::Follow}) {
        c.exit_mode = x;
        const Context k = Context(i); const Route r = mix_of(k, c, e, quiet, Route::Cabin).route;
        const bool still = k == Context::Loading || k == Context::Switching || k == Context::Cutscene || k == Context::Mission || k == Context::Paused;
        if (still) CHECK(r == Route::Silent); // de fábrica
        if (k == Context::Vehicle) CHECK(r == Route::Cabin);
        if (k == Context::Ears || k == Context::Activity) CHECK(r == Route::Ears); // no depende de "Al salir del coche"
        if (k == Context::OnFoot && !e) CHECK((r == Route::World) == (x == ExitMode::World) && (r == Route::Ears) == (x == ExitMode::Follow));
        CHECK(*context_name(k));
    }
    // Cada situación obedece solo a su ajuste.
    const Moment moments[] = {Moment::Swim, Moment::Talk, Moment::Call, Moment::Combat, Moment::Loading, Moment::Switch, Moment::Cutscene};
    for (Moment k : moments) for (Rule rule : {Rule::Keep, Rule::Duck, Rule::Mute}) {
        for (Moment o : moments) c.rule(o) = Rule::Mute;
        c.rule(k) = rule;
        GameState g; g.ready = true;
        g.talking = k == Moment::Talk; g.calling = k == Moment::Call; g.combat = k == Moment::Combat;
        MomentTracker mt;
        for (double u = 0; u < 2; u += 0.1) mt.step(g, k == Moment::Swim, u);
        const Context at = k == Moment::Loading ? Context::Loading : k == Moment::Switch ? Context::Switching : k == Moment::Cutscene ? Context::Cutscene : k == Moment::Swim ? Context::Swimming : Context::Ears;
        const Mix x = mix_of(at, c, true, mt, Route::Ears);
        CHECK(x.route == (rule == Rule::Mute ? Route::Silent : Route::Ears) && x.level == (rule == Rule::Duck ? c.duck_level : 1));
    }
    // Una consulta del juego que se queda en "sí" no deja la música baja para siempre.
    GameState g; g.talking = true; c = {};
    MomentTracker mt;
    double u = 0;
    for (; u < 230; u += 0.1) mt.step(g, false, u);
    CHECK(mt.on(Moment::Talk));
    for (; u < 250; u += 0.1) mt.step(g, false, u);
    CHECK(!mt.on(Moment::Talk));
    g.talking = false; mt.step(g, false, u); g.talking = true; for (double k = u + 1; k < u + 2; k += 0.1) mt.step(g, false, k);
    CHECK(mt.on(Moment::Talk)); // la siguiente conversación sí cuenta
    g = {}; g.mission = 1; c.missions = MissionMode::Duck; mt.step(g, false, 1e4);
    CHECK(mix_of(Context::Vehicle, c, false, mt, Route::Cabin) == Mix({Route::Cabin, c.duck_level}));
}

static void test_app_ears() {
    Rig r("app13");
    auto& e = r.app->engine();
    r.game.s.worn = 1; r.game.s.character = 1;
    r.enter(1); r.run(0.5, Rig::toggle());
    CHECK(e.playing());
    pull(e, 24000);
    const uint32_t serial = e.status().serial;
    r.leave(4); r.run(1); // del coche a los oídos: misma canción, seguida y en estéreo centrado
    CHECK(e.playing() && e.status().serial == serial && r.app->context() == Context::Ears && !r.game.last_need);
    auto v = pull(e, 24000); CHECK(v.max_step < 0.06f);
    v = pull(e, 24000); CHECK(std::fabs(v.rms_l - v.rms_r) < 0.01f && e.audible_level() > 0.7f);
    r.game.s.activity = true; r.run(3); CHECK(e.playing() && r.app->context() == Context::Activity);
    r.game.s.worn = 0; r.run(2); CHECK(e.playing()); r.game.s.worn = 1; r.run(1); // una animación los quita un momento
    r.game.s.activity = false; r.run(3);
    r.game.s.swimming = true; r.run(6); CHECK(!e.playing() && r.app->context() == Context::Swimming);
    r.game.s.swimming = false; r.run(2); CHECK(e.playing());
    r.app->config_for_tests().exit_mode = ExitMode::Pause;
    r.game.s.worn = 0; r.run(6); CHECK(!e.playing() && r.app->config().active); // sin auriculares, silencio; la emisora sigue elegida
    r.game.s.worn = 1; r.run(1); CHECK(e.playing());
    // Cambio de personaje: el otro no los lleva; al volver, sigue.
    r.game.s.blocked = true; r.game.s.why = Block::Switch; r.run(6); CHECK(!e.playing() && r.app->context() == Context::Switching);
    r.game.s.character = 2; r.game.s.worn = 0; r.game.s.blocked = false; r.game.s.why = Block::None; r.run(6); CHECK(!e.playing());
    r.game.s.character = 1; r.game.s.worn = 1; r.run(2); CHECK(e.playing());
    // Atajo manual.
    Input ears; ears.ears = true;
    r.run(6, ears); CHECK(r.app->config().output == Output::Car && !e.playing());
    r.run(1, ears); CHECK(r.app->config().output == Output::Ears && e.playing() && !r.game.need.ears); // a mano no se consulta el vestuario
    // Los hilos lo dicen si el juego deja de llamar.
    std::this_thread::sleep_for(std::chrono::milliseconds(1600));
    CHECK(r.app->context() == Context::Paused);
}

static void test_app_ears_radio() {
    Rig r("app14");
    r.game.s.worn = 1;
    auto tune = [&](uint32_t st) { r.game.s.station = st; r.game.s.game_radio_on = st != 0; };
    r.run(0.5, Rig::toggle());
    CHECK(r.app->engine().playing() && r.game.radio_calls == 0);
    r.run(6);
    tune(0xBB); r.run(1); // elige otra en la rueda a pie: manda el jugador
    CHECK(!r.app->config().active && r.game.s.game_radio_on && !r.app->engine().playing());
    r.run(0.5, Rig::toggle()); CHECK(!r.game.s.game_radio_on);
    r.run(6); r.run(0.5, Rig::toggle()); CHECK(r.game.s.game_radio_on); // y se le devuelve
    // Con emisora de la rueda, sintonizarla a pie enciende la nuestra.
    r.app->config_for_tests().wheel_carrier = 0xAA;
    r.run(6); tune(0xAA); r.run(2);
    CHECK(r.app->config().active && !r.game.s.game_radio_on && r.app->engine().playing());
    // La radio del coche y la de los auriculares se devuelven cada una en su sitio.
    r.enter(1); r.run(0.2); tune(0xCC); r.run(1); CHECK(!r.game.s.game_radio_on);
    r.run(6); r.game.radio_calls = 0;
    r.run(1, Rig::toggle()); CHECK(r.game.s.game_radio_on && r.game.radio_calls == 1);
    r.app->config_for_tests().wheel_carrier = 0;
    r.game.s.game_radio_on = false; r.leave(); r.run(2.5); CHECK(r.game.radio_calls == 2 && r.game.s.game_radio_on);
    r.run(10); CHECK(r.game.radio_calls == 2); // sin insistir
    // Sin auriculares, la radio de a pie no se toca.
    Rig q("app15");
    q.game.s.worn = 0; q.run(0.5, Rig::toggle()); q.run(6);
    CHECK(q.game.radio_calls == 0 && q.app->config().active);
}

static void test_app_ears_spotify() {
    Rig r("app16");
    r.ms.available = true; r.app->config_for_tests().source = Source::Spotify;
    r.game.s.worn = 1; r.enter(1); r.run(1, Rig::toggle());
    CHECK(r.ms.playing);
    const size_t n = r.log.size();
    for (int i = 0; i < 20; ++i) { r.leave(); r.run(0.6); r.enter(1); r.run(0.6); }
    CHECK(r.log.size() == n && r.ms.playing); // coche y auriculares, 20 veces: ni una orden
    r.leave(); r.game.s.worn = 0; r.run(3); CHECK(!r.ms.playing && r.log.size() == n + 1);
    r.game.s.worn = 1; r.run(1); CHECK(r.ms.playing && r.log.size() == n + 2);
    // Pausada a mano: ni quitárselos y ponérselos ni nadar la reanudan.
    r.ms.playing = false; r.run(1.5);
    r.game.s.worn = 0; r.run(3); r.game.s.worn = 1; r.run(3);
    r.game.s.swimming = true; r.run(3); r.game.s.swimming = false; r.run(3);
    CHECK(!r.ms.playing && r.log.size() == n + 2);
}

static void test_app_music() {
    Rig r("app17");
    std::ofstream(r.dir / "music/cover.png", std::ios::binary) << std::string("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x20\0\0\0\x20", 24) << std::string(40, 'x');
    auto open_phone = [&](bool on) { r.game.s.phone_open = on; const float q[4] = {0.775f, 0.445f, 0.175f, 0.485f}; std::copy(q, q + 4, r.game.s.phone_rect); };
    r.game.s.worn = 1; r.run(0.5, Rig::toggle());
    CHECK(!r.app->engine().status().cover); // cerrada, no se leen imágenes
    open_phone(true); r.run(0.1, Rig::menu());
    auto v = r.app->view();
    CHECK(v.open && v.docked && !v.toast && r.game.claimed && r.app->menu_open() && v.rect[2] == 0.175f);
    CHECK(wait_for([&] { r.run(0.05); return r.app->view().cover != nullptr; }));
    r.tab(3); CHECK(r.app->view().sub.find("Con auriculares") == 0);
    const auto serial = r.app->engine().status().serial;
    r.press(Icon::Next); CHECK(wait_for([&] { return r.app->engine().status().serial != serial; }));
    r.press(Icon::Pause); r.run(0.2); CHECK(!r.app->engine().playing());
    r.press(Icon::Play); r.run(0.2); CHECK(r.app->engine().playing());
    r.press(Icon::Shuffle); CHECK(!r.app->config().shuffle);
    r.press(Icon::Repeat); CHECK(r.app->config().repeat == Repeat::One);
    r.press(Icon::RepeatOne); CHECK(r.app->config().repeat == Repeat::Off);
    r.press(Icon::Repeat); CHECK(r.app->config().repeat == Repeat::List);
    r.press(Icon::Heart); CHECK(wait_for([&] { r.run(0.1); return fs::exists(r.dir / "music/Favoritos.m3u8") && r.app->engine().library()->favorites(); }));
    r.run(0.2); r.focus(Icon::HeartFull); r.key(Nav::Accept);
    r.tab(4); r.select("Volumen"); r.key(Nav::Left); CHECK(std::fabs(r.app->config().volume - 0.75f) < 1e-4f);
    r.pick("Fuente"); r.run(0.2); CHECK(r.app->config().source == Source::Spotify);
    r.tab(3); CHECK(r.app->view().sub.find("Spotify cerrado") != std::string::npos && r.app->view().actions.size() == 1);
    r.ms.available = true; r.ms.track = {"Tema", "Grupo", "Disco"}; r.run(0.2);
    CHECK(r.app->view().album == "Disco" && r.app->view().sub.find("Spotify conectado") != std::string::npos);
    r.tab(4); r.pick("Fuente");
    r.select("Salida"); r.key(Nav::Right); CHECK(r.app->config().output == Output::Ears);
    r.pick("Según la situación"); r.select("Conversaciones"); CHECK(r.row().value == "Baja"); r.key(Nav::Right); CHECK(r.app->config().rule(Moment::Talk) == Rule::Mute);
    r.key(Nav::Back); CHECK(r.app->view().heading == "Ajustes");
    r.key(Nav::Back); CHECK(!r.app->view().open && !r.game.claimed && !r.app->menu_open());
    CHECK(wait_for([&] { return !r.app->engine().status().cover; }));
    r.run(0.1, Rig::menu()); r.run(0.1, Rig::menu()); CHECK(!r.app->menu_open()); // la misma tecla abre y cierra
    // Guardar el móvil, una cinemática o una carga la cierran.
    r.run(0.1, Rig::menu()); open_phone(false); r.run(0.1); CHECK(!r.app->menu_open() && !r.game.claimed);
    for (bool phone : {true, false}) for (bool GameState::*f : {&GameState::blocked, &GameState::ready}) {
        open_phone(phone); r.run(0.1, Rig::menu()); CHECK(r.app->menu_open());
        r.game.s.*f = !(r.game.s.*f); r.run(0.1); CHECK(!r.app->menu_open() && !r.game.claimed);
        r.run(0.1, Rig::menu()); CHECK(!r.app->menu_open()); // ni se abre encima
        r.game.s.*f = !(r.game.s.*f); r.run(0.1);
    }
    // Icono: encendido de fábrica, con vuelta atrás en Ajustes.
    CHECK(r.game.icon);
    open_phone(true); r.game.s.app_launch = true; r.run(0.1); CHECK(r.app->view().docked && r.game.claimed);
    r.key(Nav::Back); open_phone(false);
    r.run(0.1, Rig::menu()); r.tab(4); r.select("Icono en el móvil"); r.key(Nav::Right); CHECK(!r.game.icon && !r.app->config().phone_app); r.key(Nav::Right); CHECK(r.game.icon && r.app->config().phone_app); r.game.s.phone_ui = false; r.run(0.2); CHECK(r.row().value == "No disponible"); r.key(Nav::Right); CHECK(r.app->config().phone_app); r.game.s.phone_ui = true; r.run(0.2);
    r.run(0.1, Rig::menu());
    fuzz_ui(r, 9, 4000, true);
}

// Reproductor de texto en el propio móvil: qué dice cada fila y qué hace.
static void test_native_player() {
    Rig r("nativo");
    r.game.s.worn = 1; r.run(0.5, Rig::toggle());
    CHECK(!r.game.native && !Config{}.phone_native); // apagado de fábrica
    r.run(0.1, Rig::menu()); r.tab(4); r.select("Móvil nativo (prueba)"); r.key(Nav::Right); r.run(0.1);
    CHECK(r.app->config().phone_native && r.game.native); r.run(0.1, Rig::menu());
    auto& n = r.game.s.native;
    const auto press = [&](int row) { n.pressed[size_t(row)] = 1; r.run(0.1); };
    n.rows = 3; n.up = n.live = r.game.s.phone_open = true; r.run(0.3);
    auto& w = r.game.words.row;
    CHECK(w[0] == "Siguiente canción" && w[1] == "Cambiar opción" && w[2].find("Suena: ") == 0);
    press(2); CHECK(!r.app->engine().playing()); r.run(0.3); CHECK(w[2].find("Pausa: ") == 0);
    press(2); CHECK(r.app->engine().playing());
    const auto serial = r.app->engine().status().serial;
    press(0); CHECK(wait_for([&] { return r.app->engine().status().serial != serial; }));
    press(1); CHECK(w[2] == "Canción anterior");
    press(1); CHECK(w[2] == "Subir volumen (80 %)"); press(2); CHECK(w[2] == "Subir volumen (85 %)");
    press(1); press(2); press(2); CHECK(w[2] == "Bajar volumen (75 %)");
    press(1); CHECK(w[2] == "Fuente: tu música"); press(2); CHECK(w[2] == "Fuente: Spotify" && r.app->config().source == Source::Spotify);
    r.ms.available = r.ms.playing = r.ms.can_next = true; r.ms.can_prev = false; r.ms.track = {"~r~Te<b>ma", "Grupo", "Disco"};
    press(1); CHECK(w[2].find("Salida: ") == 0); press(2); CHECK(r.app->config().output != Output::Auto);
    press(1); CHECK(w[2] == "Abrir el menú completo"); press(2); CHECK(r.app->view().docked && r.app->menu_open());
    r.key(Nav::Back); r.key(Nav::Back); if (r.app->menu_open()) r.run(0.1, Rig::menu());
    press(1); r.run(0.3); CHECK(w[2] == "Suena: -r-Te(b)ma · Grupo");
    press(1); CHECK(w[2].find("Fuente") == 0); // sin volumen de Windows ni canción anterior, esas opciones no salen
    r.log.clear(); press(0); CHECK(!r.log.empty() && r.log.back() == MediaCommand::Next);
    // La tercera fila no responde: la segunda abre el menú completo en vez de elegir a ciegas.
    n.live = false; press(1); CHECK(r.app->menu_open()); r.run(0.1, Rig::menu());
    // Dos filas.
    n.rows = 2; r.run(0.1); CHECK(w[0] == "Reproducir o pausar" && w[1] == "Siguiente canción" && w[2].empty());
    r.log.clear(); press(1); CHECK(!r.log.empty() && r.log.back() == MediaCommand::Next);
    // Bloqueado, no obedece; otro mod con la interfaz, errores o apagarlo: se devuelve.
    r.log.clear(); r.game.s.blocked = true; press(1); CHECK(r.log.empty()); r.game.s.blocked = false;
    r.app->stand_down(false); CHECK(!r.game.native); r.run(0.1); CHECK(r.game.native);
    r.app->config_for_tests().phone_app = false; r.run(0.1); CHECK(!r.game.native);
    Config c; c.phone_native = true; CHECK(Config::parse(c.serialize()).phone_native);
}

// ---- 0.4.0 ----------------------------------------------------------------------------------------

// MP3 vacío pero con etiquetas; para la biblioteca basta.
static void write_tagged(const fs::path& p, const std::string& title, const std::string& artist, const std::string& album, int number) {
    auto frame = [](const char* id, const std::string& t) { const uint32_t n = uint32_t(t.size() + 1); return std::string(id, 4) + char(n >> 24) + char(n >> 16) + char(n >> 8) + char(n) + std::string(2, '\0') + '\x03' + t; };
    const std::string b = frame("TIT2", title) + frame("TPE1", artist) + frame("TALB", album) + frame("TRCK", std::to_string(number) + "/12");
    const size_t n = b.size();
    std::ofstream(p, std::ios::binary) << std::string("ID3\4\0\0", 6) << char(n >> 21 & 127) << char(n >> 14 & 127) << char(n >> 7 & 127) << char(n & 127) << b;
}

static void test_library() {
    CHECK(fold("OCÉANO Ñandú Łódź Straße") == fold("oceano nandu lodz strase") || fold("OCÉANO Ñandú") == "oceano nandu");
    CHECK(safe_file_name(" a/b:c*?. ") == "abc" || !safe_file_name(" a/b:c*?. ").empty());
    for (const char* bad : {"", "...", "???", "   "}) CHECK(safe_file_name(bad).empty());
    for (const char* bad : {"CON", "nul", "com1"}) CHECK(lower_ascii(safe_file_name(bad)) != lower_ascii(bad)); // nombres reservados de Windows
    auto d = tmp_dir("biblioteca");
    fs::create_directories(d / "Neón"); fs::create_directories(d / "Otro");
    write_tagged(d / "Neón/z.mp3", "Océano de neón", "Beyoncé", "Éxitos", 1);
    write_tagged(d / "Neón/a.mp3", "Autopista", "beyoncé", "Éxitos", 2);
    write_tagged(d / "Neón/b.mp3", "Nocturna", "Otra", "Éxitos", 10);
    write_tagged(d / "Otro/c.mp3", "Costa", "Tercera", "Éxitos", 1); // mismo nombre, otro disco
    std::ofstream(d / "Playa.m3u8") << "Otro/c.mp3\n";
    std::atomic<bool> no{false};
    auto lib = std::make_shared<Library>(load_library(d, no));
    CHECK(lib->tracks.size() == 4 && lib->artists.size() == 3 && lib->albums.size() == 2);
    CHECK(lib->tracks[lib->lists[0].items[0]].info.title == "Autopista" && lib->tracks[lib->lists[0].items[3]].info.title == "Océano de neón"); // por título, sin que pesen los acentos
    const Group* neon = nullptr;
    for (auto& g : lib->albums) if (g.items.size() == 3) neon = &g;
    CHECK(neon && neon->detail == "Varios artistas" && lib->tracks[neon->items[0]].info.number == 1 && lib->tracks[neon->items[2]].info.number == 10);
    CHECK(neon && lib->resolve(neon->key) == &neon->items && lib->title_of(neon->key) == "Éxitos" && !lib->resolve("album:nada"));
    auto song = [&](const char* q, size_t i = 0) { const Hits h = search_library(lib, q); return i < h.songs.size() ? lib->tracks[h.songs[i]].info.title : std::string("-"); };
    CHECK(song("oceano") == "Océano de neón" && song("NEÓN beyonce") == "Océano de neón" && song("zzz") == "-" && song("  ") == "-");
    CHECK(search_library(lib, "beyonce").artists.size() == 1 && search_library(lib, "beyonce").songs.size() == 2 && search_library(lib, "exitos").albums.size() == 2);
    CHECK(search_library(lib, "pla").lists.size() == 1 && search_library(lib, "o", 2).songs.size() == 2);
    CHECK(song("o") == "Océano de neón"); // primero lo que empieza así
    CHECK(lib->find(d / "Otro/c.mp3") != kNone && lib->find(d / "x") == kNone);
    // Volver a buscar solo lee lo que ha cambiado.
    write_tagged(d / "Otro/c.mp3", "Costa brava", "Tercera", "Éxitos", 1);
    fs::last_write_time(d / "Otro/c.mp3", fs::file_time_type::clock::now() + std::chrono::seconds(5));
    lib->tracks[lib->find(d / "Neón/z.mp3")].info.title = "memoria";
    auto again = load_library(d, no, lib.get());
    CHECK(again.epoch == lib->epoch + 1 && again.tracks[again.find(d / "Neón/z.mp3")].info.title == "memoria" && again.tracks[again.find(d / "Otro/c.mp3")].info.title == "Costa brava");
    // Historial y sesión.
    std::vector<Played> h{{d / path_from_utf8("ñ.wav"), 1700000000}, {d / "b.wav", 5}};
    CHECK(write_history(d / "h.txt", h)); const auto h2 = read_history(d / "h.txt");
    CHECK(h2.size() == 2 && h2[0].path == h[0].path && h2[0].when == h[0].when);
    CHECK(write_session(d / "s.txt", {h[0].path, 61.7, {h[1].path}})); const Session se = read_session(d / "s.txt");
    CHECK(se.song == h[0].path && se.position == 61 && se.queue.size() == 1);
    std::mt19937 rng(2);
    for (int i = 0; i < 300; ++i) { // archivos estropeados
        std::string t = "cancion\tx\nsegundo\t99999999999999\ncola\ty\n17\tz\n";
        for (int k = 0; k < 6; ++k) t[rng() % t.size()] = char(rng());
        std::ofstream(d / "roto.txt", std::ios::binary) << t;
        const Session q = read_session(d / "roto.txt"); read_history(d / "roto.txt");
        CHECK(q.position >= 0 && q.position <= 360000);
    }
    CHECK(read_history(d / "no").empty() && read_session(d / "no").song.empty());
}

static void test_engine_040() {
    auto d = tmp_dir("motor040"), st = tmp_dir("motor040-datos");
    const double hz[] = {220, 330, 440, 550};
    for (int i = 0; i < 4; ++i) write_wav(d / (std::string(1, char('a' + i)) + ".wav"), 1.2, hz[i]);
    write_wav(d / "larga.wav", 60, 200);
    auto title = [](Engine& e) { return e.status().track.title; };
    {
        Engine e(false);
        e.set_crossfade_ms(0); e.set_volume(1); e.set_target({1, 20000, 0, 1});
        e.set_library(d, {}, st);
        CHECK(wait_for([&] { return title(e) == "a"; }));
        e.set_playing(true);
        // Cola: primero lo que ha puesto el jugador; después, la lista por donde iba.
        e.enqueue(d / "d.wav", false); e.enqueue(d / "c.wav", true); e.enqueue(d / "no está.wav", true);
        CHECK(wait_for([&] { return e.upcoming()->queue.size() == 2; }));
        CHECK(e.upcoming()->lib->tracks[e.upcoming()->queue[0]].info.title == "c");
        std::string seen;
        for (uint32_t last = 0, i = 0; i < 900 && seen.size() < 4; ++i) { pull(e, 960); const auto s = e.status(); if (s.serial != last) { last = s.serial; seen += s.track.title; } }
        std::printf("  orden con cola: %s\n", seen.c_str());
        CHECK(seen == "acdb");
        // Quitar o tocar una de la cola aunque ya haya avanzado: siempre la canción que se eligió, y sin cambiar de lista.
        e.create_list("Dos", d / "a.wav"); CHECK(wait_for([&] { return e.library()->list("Dos"); }));
        e.edit_list("Dos", d / "larga.wav", true); CHECK(wait_for([&] { return e.library()->list("Dos")->items.size() == 2; }));
        e.play("Dos", d / "larga.wav"); CHECK(wait_for([&] { return title(e) == "larga"; }));
        for (const char* f : {"b.wav", "c.wav", "d.wav"}) e.enqueue(d / f, false);
        e.unqueue(1, d / "b.wav"); e.unqueue(0, d / "a.wav"); CHECK(wait_for([&] { const auto u = e.upcoming(); return u->queue.size() == 2 && u->lib->tracks[u->queue[0]].info.title == "c"; })); // [b, c] también mide dos, de camino
        e.play_queued(5, d / "d.wav"); CHECK(wait_for([&] { return title(e) == "d" && e.upcoming()->queue.size() == 1; }) && e.status().list == "Dos");
        e.clear_queue();
        // Saltar a un punto: ni chasquidos ni otra canción.
        e.play({}, d / "larga.wav"); CHECK(wait_for([&] { return title(e) == "larga"; }));
        pull(e, 48000);
        const auto serial = e.status().serial;
        e.seek(40); CHECK(wait_for([&] { return e.status().position > 39; }));
        const auto v = pull(e, 48000);
        std::printf("  tras saltar: segundo %.1f, paso máx=%.4f, pico %.3f, vacíos=%llu\n", e.status().position, v.max_step, v.peak, (unsigned long long)e.underruns());
        CHECK(e.status().serial == serial);
        CHECK(e.status().position < 45 && v.max_step < 0.06f && v.peak > 0.4f);
        float cut = 0;
        for (int i = 0; i < 8; ++i) { i % 2 ? e.next() : e.play({}, d / "larga.wav"); cut = std::max(cut, pull(e, 24000).max_step); } // sin fundido, tampoco chasquea
        CHECK(cut < 0.08f);
        e.play({}, d / "larga.wav"); CHECK(wait_for([&] { return title(e) == "larga"; })); pull(e, 4800);
        e.seek(1e9); e.seek(NAN); e.seek(-5); CHECK(wait_for([&] { return e.status().position < 5; }));
        for (int i = 0; i < 60; ++i) e.seek(double(i % 50)); // arrastrar la barra: solo cuenta la última
        CHECK(wait_for([&] { const double p = e.status().position; return p >= 9 && p < 12; }));
        // Se cuenta como escuchada a los 20 segundos.
        CHECK(e.history()->size() >= 3 && e.history()->front().path.filename() != "larga.wav");
        for (int i = 0; i < 25; ++i) pull(e, 48000);
        CHECK(wait_for([&] { return e.history()->front().path.filename() == "larga.wav"; }));
        e.enqueue(d / "b.wav", false); CHECK(wait_for([&] { return e.upcoming()->queue.size() == 1; }));
    }
    { // al volver: misma canción, por donde iba, con su cola
        Engine e(false);
        e.set_library(d, {}, st);
        CHECK(wait_for([&] { return title(e) == "larga"; }));
        const double p = e.status().position;
        std::printf("  reanuda en el segundo %.1f\n", p);
        CHECK(p > 20 && p < 50 && e.upcoming()->queue.size() == 1 && e.history()->size() >= 4);
        e.clear_queue(); e.clear_history(); CHECK(wait_for([&] { return e.history()->empty() && e.upcoming()->queue.empty(); }));
    }
    { // un equipo que no da abasto: las órdenes se atienden aunque la reserva nunca llegue a llenarse
        Engine e(false);
        e.set_library(d, {}, {}); e.set_volume(1); e.set_target({1, 20000, 0, 1});
        e.set_repeat(Repeat::One); CHECK(wait_for([&] { return e.status().has_track; }));
        e.set_playing(true);
        std::atomic<bool> stop{false};
        std::thread thirsty([&] { std::vector<float> b(960); while (!stop) e.render(b.data(), 480); });
        int late = 0;
        for (int i = 0; i < 20; ++i) { const char* t = i % 2 ? "c" : "d"; e.play({}, d / (std::string(t) + ".wav")); late += !wait_for([&] { return title(e) == t; }, 500); }
        stop = true; thirsty.join();
        std::printf("  órdenes sin atender con la reserva vacía: %d de 20\n", late);
        CHECK(late == 0);
    }
    fs::remove(d / "larga.wav");
    { // la canción guardada ya no existe
        Engine e(false);
        e.set_library(d, {}, st); e.set_crossfade_ms(100); e.set_volume(1); e.set_target({1, 20000, 0, 1});
        CHECK(wait_for([&] { return title(e) == "a"; }));
        // Repetir una canción, y sin repetición la lista acaba.
        e.set_repeat(Repeat::One); e.set_playing(true);
        const auto s0 = e.status().serial;
        for (int i = 0; i < 30; ++i) pull(e, 9600);
        std::printf("  repetir una: %s, %u veces, vacíos=%llu\n", title(e).c_str(), e.status().serial - s0, (unsigned long long)e.underruns());
        CHECK(title(e) == "a" && e.status().serial >= s0 + 2);
        e.set_repeat(Repeat::Off); e.play({}, d / "c.wav");
        CHECK(wait_for([&] { return title(e) == "c"; }));
        for (int i = 0; i < 100 && !e.status().ended; ++i) pull(e, 4800);
        CHECK(e.status().ended && title(e) == "d");
        pull(e, 24000); CHECK(pull(e, 4800).peak == 0);
        const auto sd = e.status().serial;
        std::this_thread::sleep_for(std::chrono::milliseconds(100)); CHECK(e.status().serial == sd); // y se queda en silencio
        e.replay(); CHECK(wait_for([&] { return title(e) == "a" && !e.status().ended; }));
        // Menú de pausa: sin latido, el nivel elegido.
        e.set_idle_level(0.3f); e.set_repeat(Repeat::List); e.heartbeat(); pull(e, 24000);
        std::this_thread::sleep_for(std::chrono::milliseconds(1600));
        pull(e, 24000); const float low = pull(e, 24000).rms_l;
        CHECK(low > 0.05f && low < 0.16f);
        e.set_idle_level(0); pull(e, 9600); CHECK(pull(e, 4800).peak == 0);
    }
    // Todo a la vez desde varios hilos: sin carreras (TSan), sin bloqueos y cerrando a media faena.
    for (int round = 0; round < 3; ++round) {
        Engine e(false);
        e.set_library(d, {}, st); e.set_volume(1); e.set_target({1, 20000, 0, 1}); e.set_playing(true);
        std::atomic<bool> stop{false};
        std::thread audio([&] { std::vector<float> b(960); while (!stop) { e.render(b.data(), 480); std::this_thread::sleep_for(std::chrono::microseconds(300)); } });
        std::thread ui([&] { EngineStatus s; while (!stop) { e.status(s); auto l = e.library(); auto h = e.hits(); for (size_t i : h->songs) (void)h->lib->tracks[i].info.title.size(); auto u = e.upcoming(); for (size_t i : u->next) (void)u->lib->tracks.at(i).info.title.size(); e.art(d / "a.wav"); e.history(); std::this_thread::sleep_for(std::chrono::microseconds(500)); } });
        std::mt19937 rng(uint32_t(round) + 1);
        const char* names[] = {"a.wav", "b.wav", "c.wav", "d.wav", "x.wav"};
        for (int i = 0; i < 350; ++i) {
            const fs::path f = d / names[rng() % 5];
            switch (rng() % 16) {
            case 0: e.next(); break; case 1: e.prev(); break; case 2: e.seek(double(rng() % 3)); break;
            case 3: e.play({}, f); break; case 4: e.enqueue(f, rng() % 2); break; case 5: e.toggle_favorite(f); break;
            case 6: e.set_shuffle(rng() % 2); break; case 7: e.set_repeat(Repeat(rng() % 3)); break; case 8: e.search("a"); break;
            case 9: e.want_art(f); break; case 10: e.set_library(d, {}, st); break; case 11: e.want_cover(rng() % 2); break;
            case 12: rng() % 2 ? e.unqueue(rng() % 3, d / "a.wav") : e.play_queued(rng() % 3, d / "b.wav"); break; case 13: e.play("Favoritos"); break; case 14: e.set_playing(rng() % 4); break;
            default: e.move_in_list("Favoritos", f, rng() % 2 ? 1 : -1);
            }
            if (rng() % 3 == 0) std::this_thread::sleep_for(std::chrono::microseconds(rng() % 2000));
        }
        if (round) { e.set_playing(true); e.set_repeat(Repeat::List); e.play({}, d / "b.wav"); CHECK(wait_for([&] { return e.status().track.title == "b" || e.status().serial > 0; })); }
        stop = true; audio.join(); ui.join();
        const auto t0 = std::chrono::steady_clock::now();
        e.stop();
        CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(3));
    }
}

static void test_app_moments() {
    Rig r("app20");
    auto& e = r.app->engine();
    auto level = [&] { r.run(0.05); pull(e, 96000); return e.audible_level(); };
    r.game.s.worn = 1; r.run(0.5, Rig::toggle()); r.run(2);
    const float full = level();
    auto& c = r.app->config_for_tests();
    CHECK(full > 0.7f && r.game.need.talk && r.game.need.call && !r.game.need.combat && r.game.need.cabin); // de fábrica: conversaciones y llamadas sí, combate no
    r.game.s.talking = true; r.run(0.5);
    CHECK(std::fabs(level() / full - 0.3f) < 0.03f && e.playing());
    r.game.s.talking = false; r.run(0.5); CHECK(level() < full * 0.4f); // entre dos frases no sube
    r.run(1.5); CHECK(level() > full * 0.95f);
    c.rule(Moment::Talk) = Rule::Keep; r.game.s.talking = true; r.run(2); CHECK(!r.game.need.talk && level() > full * 0.95f);
    r.game.s.talking = false;
    c.rule(Moment::Combat) = Rule::Mute; r.game.s.combat = true; r.run(5); CHECK(!e.playing() && r.app->config().active);
    r.game.s.combat = false; r.run(2); CHECK(!e.playing()); r.run(4); CHECK(e.playing());
    { // de fábrica, la llamada la baja y al colgar vuelve sola, sin perder el volumen del usuario
        const float vol = c.volume;
        r.game.s.calling = true; r.run(2); CHECK(level() < full * 0.4f && e.playing());
        r.game.s.talking = true; r.run(1); c.rule(Moment::Talk) = Rule::Duck; r.run(1); CHECK(std::fabs(level() / full - 0.3f) < 0.03f); // las dos a la vez no la bajan el doble
        r.game.s.calling = false; r.run(3); CHECK(level() < full * 0.4f); // sigue la conversación
        r.game.s.talking = false; r.run(3); CHECK(level() > full * 0.95f && c.volume == vol && e.playing());
        r.game.s.calling = true; r.run(1); { Input i; i.play = true; r.run(0.1, i); } r.game.s.calling = false; r.run(3); CHECK(!e.playing()); // pausada durante la llamada: sigue pausada
        { Input i; i.play = true; r.run(1, i); } CHECK(e.playing());
        c.rule(Moment::Call) = Rule::Keep; r.game.s.calling = true; r.run(2); CHECK(!r.game.need.call && level() > full * 0.95f); r.game.s.calling = false; c.rule(Moment::Talk) = Rule::Keep; r.run(2);
    }
    c.rule(Moment::Swim) = Rule::Duck; r.game.s.swimming = true; r.run(3); CHECK(e.playing() && level() < full * 0.4f); r.game.s.swimming = false; r.run(3);
    // Carga y cambio de personaje, si el jugador quiere que siga.
    c.rule(Moment::Loading) = Rule::Keep; r.game.s.ready = false; r.run(6); CHECK(e.playing() && level() > full * 0.95f);
    r.game.s.ready = true; r.run(1); CHECK(e.playing());
    c.rule(Moment::Loading) = Rule::Mute; r.game.s.ready = false; r.run(6); CHECK(!e.playing()); r.game.s.ready = true; r.run(1); CHECK(e.playing());
    // Un parpadeo no se oye.
    pull(e, 48000);
    r.game.s.ready = false; r.run(0.3); CHECK(level() > full * 0.95f); r.game.s.ready = true; r.run(1);
    // Coche: con las ventanillas abiertas cambia el sonido, no la canción.
    const auto serial = e.status().serial;
    r.enter(1); r.run(1); const float shut = level();
    r.game.s.cabin.open_body = true; r.run(1);
    const float open = level();
    CHECK(open < shut * 0.95f && open > shut * 0.6f && r.game.need.cabin && e.playing());
    c.cabin_sound = false; r.run(0.2); CHECK(!r.game.need.cabin && level() > shut * 0.98f);
    (void)serial;
    // Un edificio de por medio.
    r.game.s.worn = 0; r.run(3); r.leave(5); r.run(3); const float street = level();
    r.game.s.walls = true; r.run(0.5); CHECK(level() < street * 0.6f && level() > 0.001f);
    // Menú de pausa.
    Rig q("app21");
    q.game.s.worn = 1; q.run(0.5, Rig::toggle());
    q.run(0.1, Rig::menu()); q.tab(4); q.pick("Según la situación"); q.select("Menú de pausa"); q.key(Nav::Right);
    CHECK(q.app->config().rule(Moment::Menu) == Rule::Keep);
    pull(q.app->engine(), 24000);
    std::this_thread::sleep_for(std::chrono::milliseconds(1600));
    pull(q.app->engine(), 24000); CHECK(pull(q.app->engine(), 9600).peak > 0.1f && !q.app->view().open); // suena, sin panel encima
}

static void test_app_library() {
    Rig r("app22");
    write_tagged(r.dir / "music/c.mp3", "Océano", "Beyoncé", "Éxitos", 1);
    r.app->shutdown(); r.open();
    r.game.s.worn = 1; r.run(0.1, Rig::menu());
    auto type = [&](const char* t) { for (; *t; ++t) { Input i; i.typed = *t; r.run(0.05, i); } };
    // Buscar con el mando y con el teclado.
    r.tab(1);
    CHECK(r.app->view().layout == View::Layout::Keys && r.app->view().key >= 0 && !r.app->typing() && !r.game.typing); // pasar por Buscar no convierte WASD en letras
    type("oceano"); r.run(0.1); CHECK(r.game.typing); // mientras se escribe, W no hace andar al personaje
    CHECK(r.app->view().text == "oceano" && wait_for([&] { r.run(0.05); return r.row("Océano").tint != 0; }));
    r.key(Nav::Accept); CHECK(r.app->view().key < 0); // Intro: a los resultados
    r.run(9); CHECK(!r.game.typing);
    r.select("Océano"); r.key(Nav::Options); CHECK(r.app->view().heading == "Océano" && !r.row("Ir al artista").label.empty() && !r.row("Ir al álbum").label.empty());
    r.pick("Añadir a la cola"); CHECK(wait_for([&] { return r.app->engine().upcoming()->queue.size() == 1; }));
    r.select("Océano"); r.key(Nav::Options); r.pick("Añadir a una playlist"); r.pick("Nueva playlist");
    CHECK(r.app->view().heading == "Nueva playlist" && r.app->view().layout == View::Layout::Keys);
    type("noche 1"); r.key(Nav::Accept);
    CHECK(wait_for([&] { return fs::exists(r.dir / "music/Noche 1.m3u8") && r.app->engine().library()->resolve("Noche 1") && r.app->engine().library()->resolve("Noche 1")->size() == 1; }));
    // Teclado en pantalla: h, o, l, a y borrar.
    while (r.app->view().can_back) r.key(Nav::Back);
    r.key(Nav::Up); for (int i = 0; i < 12 && r.app->view().key < 0; ++i) r.key(Nav::Up);
    CHECK(r.app->view().key >= 0);
    while (!r.app->view().text.empty()) r.key(Nav::Options);
    auto tap = [&](char c) {
        const int k = int(std::string(kKeys).find(c));
        for (int i = 0; i < 4; ++i) r.key(Nav::Up);
        while (r.app->view().key / 10 != k / 10) r.key(Nav::Down);
        while (r.app->view().key != k) r.key(Nav::Right);
        r.key(Nav::Accept);
    };
    for (char c : std::string("hola")) tap(c);
    CHECK(r.app->view().text == "hola");
    // Playlists: cambiar de nombre y eliminar, con confirmación.
    r.tab(2); r.pick("Playlists"); r.select("Noche 1"); r.key(Nav::Options); r.pick("Cambiar el nombre");
    CHECK(r.app->view().text == "Noche 1");
    for (int i = 0; i < 9; ++i) { Input in; in.typed = '\b'; if (!r.app->view().text.empty()) r.run(0.05, in); }
    type("dia"); r.key(Nav::Accept);
    CHECK(wait_for([&] { return fs::exists(r.dir / "music/Dia.m3u8") && r.app->engine().library()->resolve("Dia"); }));
    r.run(0.2); r.select("Dia"); r.key(Nav::Options); r.pick("Eliminar"); CHECK(r.row().label == "Cancelar"); // la opción segura, elegida
    r.key(Nav::Accept); r.pick("Eliminar"); r.pick("Sí, eliminarla");
    CHECK(wait_for([&] { return !fs::exists(r.dir / "music/Dia.m3u8") && fs::exists(r.dir / "music/Dia.m3u8.bak"); }));
    // Elegir una canción concreta enciende la emisora y la hace sonar, aunque la fuente fuera Spotify.
    r.app->config_for_tests().source = Source::Spotify;
    r.tab(2); while (r.app->view().can_back) r.key(Nav::Back);
    r.pick("Canciones"); r.select("b"); r.key(Nav::Accept);
    CHECK(r.app->config().active && r.app->config().source == Source::Local && wait_for([&] { return r.app->engine().status().track.title == "b"; }));
    r.run(0.3); CHECK(r.app->engine().playing() && r.row("b").mark);
    // Barra de progreso.
    r.tab(3); for (int i = 0; i < 4; ++i) r.key(Nav::Up);
    CHECK(r.app->view().focus == 0 && r.app->view().can_seek);
    r.key(Nav::Right); CHECK(r.app->view().position > 1.5); // se ve al momento
    r.press(Icon::Queue); CHECK(r.app->view().heading == "Cola"); r.key(Nav::Back);
    // Se cierra y se vuelve a abrir donde estaba; tras un rato, desde el inicio.
    r.run(0.1, Rig::menu()); r.run(5); r.run(0.1, Rig::menu()); CHECK(r.app->view().tab == 3);
    r.run(0.1, Rig::menu()); r.run(70); r.run(0.1, Rig::menu()); CHECK(r.app->view().tab == 0);
}

static void test_media_extras() {
    auto p = std::make_shared<Player>();
    auto w = worker(p);
    MediaStatus st;
    beat(*w, MediaGoal::Play, [&] { w->status(st); return st.playing; });
    w->ask(MediaCommand::Seek, 12); beat(*w, MediaGoal::Play, [] { return false; }, 700);
    CHECK(p->with([](Player& x) { return x.value; }) == -1); // la aplicación no lo ofrece: no se envía
    p->with([](Player& x) { x.extras = true; return 0; });
    CHECK(beat(*w, MediaGoal::Play, [&] { w->status(st); return st.can_seek; }));
    w->ask(MediaCommand::Seek, 12); CHECK(beat(*w, MediaGoal::Play, [&] { return p->with([](Player& x) { return x.value == 12 && x.log.back() == MediaCommand::Seek; }); }));
    w->ask(MediaCommand::Repeat, 1); CHECK(beat(*w, MediaGoal::Play, [&] { return p->with([](Player& x) { return x.log.back() == MediaCommand::Repeat; }); }));
    w->ask(MediaCommand::Seek, NAN); w->ask(MediaCommand::Play, 1); beat(*w, MediaGoal::Play, [] { return false; }, 300);
    CHECK(p->with([](Player& x) { return x.log.back() == MediaCommand::Repeat; }));
    // Menú de pausa con "Sigue": sin latido no se pausa.
    w->hold_when_idle(false); std::this_thread::sleep_for(std::chrono::milliseconds(2200)); CHECK(p->sounds());
    w->hold_when_idle(true); CHECK(wait_for([&] { return !p->sounds(); }, 3000));
}

static std::string be(uint32_t v, int n = 4) { std::string s; while (n--) s += char(v >> (8 * n)); return s; }
static void test_covers() {
    auto d = tmp_dir("caratulas");
    const std::string png = std::string("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16) + be(64) + be(48) + std::string(30, 'p');
    const std::string jpg = std::string("\xFF\xD8\xFF\xE0\0\x04zz\xFF\xC0\0\x11\x08", 13) + be(90, 2) + be(120, 2) + std::string(30, 'j');
    auto size = [](const std::string& s) { return cover_size(reinterpret_cast<const uint8_t*>(s.data()), s.size()); };
    CHECK(size(png).w == 64 && size(png).h == 48 && size(jpg).w == 120 && size(jpg).h == 90);
    CHECK(!size(std::string(16, 'x')).w && !size("").w && !size(png.substr(0, 20)).w && !size(jpg.substr(0, 12)).w);
    CHECK(!size(std::string("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16) + be(60000) + be(60000)).w); // bomba de descompresión
    CHECK(!make_cover(std::vector<uint8_t>(kMaxCover + 1, 0xFF)));
    auto put = [&](const char* n, const std::string& s) { std::ofstream(d / n, std::ios::binary) << s; return d / n; };
    auto is = [](const Cover& c, const std::string& s) { return c && std::string(c->begin(), c->end()) == s; };
    auto ss = [](uint32_t v) { std::string s; for (int i = 3; i >= 0; --i) s += char(v >> (7 * i) & 127); return s; };
    auto frame3 = [&](const std::string& id, const std::string& b) { return id + be(uint32_t(b.size())) + std::string(2, '\0') + b; };
    const std::string back = std::string("\0image/png\0\x04x\0", 14) + png, front = std::string("\x01image/jpeg\0\x03\xFF\xFE" "a\0\0\0", 19) + jpg;
    const std::string body = frame3("TIT2", std::string("\0Hola", 5)) + frame3("TALB", std::string("\0Disco", 6)) + frame3("APIC", back) + frame3("APIC", front);
    CHECK(is(read_cover(put("a.mp3", std::string("ID3\3\0\0", 6) + ss(uint32_t(body.size())) + body)), jpg)); // la portada gana a la contraportada
    CHECK(read_tags(d / "a.mp3").album == "Disco");
    const std::string pic = be(3) + be(9) + "image/png" + be(0) + be(64) + be(48) + be(24) + be(0) + be(uint32_t(png.size())) + png;
    CHECK(is(read_cover(put("a.flac", "fLaC" + std::string("\0\0\0\x04zzzz", 8) + "\x86" + be(uint32_t(pic.size()), 3) + pic)), png));
    CHECK(!read_cover(put("solo.wav", "RIFF")) && !read_cover(d / "no existe.mp3"));
    put("folder.jpg", jpg); CHECK(is(read_cover(d / "solo.wav"), jpg));
    fs::remove(d / "folder.jpg");
    // Archivos rotos: ni lecturas fuera de sitio ni excepciones.
    std::mt19937 rng(3);
    std::string src[2];
    for (int k = 0; k < 2; ++k) { std::ifstream in(d / (k ? "a.flac" : "a.mp3"), std::ios::binary); src[k].assign((std::istreambuf_iterator<char>(in)), {}); }
    for (int i = 0; i < 1500; ++i) {
        std::string s = src[i % 2];
        for (int k = 1 + int(rng() % 4); k > 0; --k) s[rng() % s.size()] = char(rng() % 3 ? rng() : 0xFF);
        if (rng() % 4 == 0) s.resize(rng() % s.size());
        if (auto c = read_cover(put(i % 2 ? "x.flac" : "x.mp3", s))) CHECK(cover_size(c->data(), c->size()).w);
    }
}

static void test_media_cover() {
    struct Art : PlayerBackend {
        using PlayerBackend::PlayerBackend;
        std::shared_ptr<std::atomic<int>> n;
        std::shared_ptr<std::atomic<int>> song;
        MediaStatus read() override { auto r = PlayerBackend::read(); r.track.title = std::to_string(*song); return r; }
        Cover cover() override {
            if (++*n == 1) throw 1; // la primera vez aún no está
            return std::make_shared<const std::vector<uint8_t>>(1, uint8_t(*song));
        }
    };
    auto p = std::make_shared<Player>();
    auto n = std::make_shared<std::atomic<int>>(0), song = std::make_shared<std::atomic<int>>(1);
    MediaWorker w([=](const std::atomic<bool>&) { auto a = std::make_unique<Art>(p); a->n = n; a->song = song; return a; });
    MediaStatus st;
    beat(w, MediaGoal::Play, [&] { w.status(st); return st.playing; });
    CHECK(*n == 0 && !st.cover); // con Vice Music cerrada no se pide
    w.want_cover(true);
    CHECK(beat(w, MediaGoal::Play, [&] { w.status(st); return st.cover != nullptr; }) && !st.fault);
    beat(w, MediaGoal::Play, [] { return false; }, 900); CHECK(*n == 2); // una sola por canción
    *song = 7;
    CHECK(beat(w, MediaGoal::Play, [&] { w.status(st); return st.cover && (*st.cover)[0] == 7; }) && *n == 3);
    w.want_cover(false);
    CHECK(beat(w, MediaGoal::Play, [&] { w.status(st); return !st.cover; }));
}

// ---- 0.5.0 ------------------------------------------------------------------------------------

struct FakeLevel : LevelControl {
    struct State { LevelGoal g; bool held = false, ready = true; int sets = 0, releases = 0, silent = 0; float idle = -1; };
    std::shared_ptr<State> s;
    explicit FakeLevel(std::shared_ptr<State> x) : s(std::move(x)) {}
    void set(const LevelGoal& g, bool z) override { s->g = g; s->held = true; ++s->sets; s->silent += z; }
    void release() override { s->held = false; ++s->releases; }
    bool ready() const override { return s->ready; }
    void idle_gain(float g) override { s->idle = g; }
};

static void test_level_math() {
    const Levels user{0.8f, 1, 0.9f};
    const auto near_ = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
    { const Levels l = apply(user, 1, 0); CHECK(near_(l.volume, 0.8f) && near_(l.left, 1) && near_(l.right, 0.9f)); } // sin tocar
    { const Levels l = apply(user, 0.5f, 1); CHECK(near_(l.volume, 0.4f) && near_(l.left, 0) && near_(l.right, 0.9f)); }
    { const Levels l = apply(user, 9, -3); CHECK(near_(l.volume, 0.8f) && near_(l.right, 0)); } // nunca por encima de lo del usuario
    for (float p : {-1.0f, 1.0f}) { const Levels l = apply(user, 1, p); CHECK(l.left >= 0 && l.right >= 0 && std::min(l.left, l.right) == 0); }
    AcousticTarget t; t.gain = 1; t.cutoff_hz = 20000; CHECK(near_(level_of(t).gain, 1));
    t.cutoff_hz = 400; CHECK(near_(level_of(t).gain, 0.57f)); // cerrado: no hay filtro, se compensa bajando
    { float last = 0; bool grows = true; for (float hz = 60; hz <= 20000; hz *= 1.1f) { AcousticTarget x; x.gain = 1; x.cutoff_hz = hz; const float g = level_of(x).gain; grows &= g >= last && g <= 1; last = g; } CHECK(grows && last == 1); }
    { AcousticTarget x; x.gain = 1; x.cutoff_hz = 170; CHECK(level_of(x).gain < 0.45f); x.cutoff_hz = NAN; CHECK(level_of(x).gain == 1); x.cutoff_hz = 20000; x.bass = 0; CHECK(level_of(x).gain < 0.95f && level_of(x).gain > 0.85f); }
    { AcousticTarget x; x.gain = 1; x.pan = 1; const Levels l = apply({1, 1, 1}, 1, level_of(x).pan); CHECK(l.left > 0.15f && l.left < 0.35f && l.right == 1); } // el otro canal no desaparece
    { // la misma escena, filtrada en local y bajada en Spotify: energía sin ponderar, así que solo se exige que ande cerca
        SpatialProcessor p; const float fc = 480; p.set_target({1, fc, 0, 1, 0.01f, 1});
        double in = 0, out = 0; uint32_t rnd = 1; float b0 = 0, b1 = 0, b2 = 0;
        std::vector<float> x(9600);
        for (int n = 0; n < 40; ++n) {
            for (size_t i = 0; i < x.size(); i += 2) { // ruido rosa aproximado
                rnd = rnd * 1664525 + 1013904223; const float w = float(int32_t(rnd)) / 2147483648.0f * 0.2f;
                b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.963f * b1 + w * 0.2965164f; b2 = 0.57f * b2 + w * 1.0526913f;
                x[i] = x[i + 1] = b0 + b1 + b2 + w * 0.1848f;
            }
            if (n > 5) for (float v : x) in += v * v;
            p.process(x.data(), x.size() / 2, 1);
            if (n > 5) for (float v : x) out += v * v;
        }
        AcousticTarget a; a.gain = 1; a.cutoff_hz = fc; const float real = float(std::sqrt(out / in)), ours = level_of(a).gain;
        std::printf("  480 Hz: local %.2f, Spotify %.2f\n", real, ours); CHECK(std::fabs(real - ours) < 0.2f);
    }
    t.pan = NAN; CHECK(level_of(t).pan == 0);

    LevelKeeper k;
    CHECK(!k.step("a", user, 1, 0) && k.note().empty()); // igual que estaba: ni se escribe ni se apunta
    auto w = k.step("a", user, 0.25f, 0); CHECK(w && near_(w->volume, 0.2f) && !k.note().empty()); k.written("a");
    CHECK(!k.step("a", *w, 0.25f, 0)); // ya está
    Levels moved = *w; moved.volume = 0.1f; // el usuario lo baja a la mitad desde Windows
    w = k.step("a", moved, 0.25f, 0); CHECK(!w);
    w = k.give_back("a", moved); CHECK(w && near_(w->volume, 0.4f) && near_(w->right, 0.9f) && !k.empty()); k.written("a"); CHECK(!k.empty() && !k.give_back("a", *w) && k.empty()); // hasta verlo en Windows, no se olvida
    CHECK(!k.give_back("a", moved)); // olvidada
    // Bajada del todo y subida por el usuario: se queda con lo suyo.
    w = k.step("b", user, 0, 0); CHECK(w && w->volume == 0); k.written("b");
    moved = *w; moved.volume = 0.5f; k.step("b", moved, 0, 0);
    w = k.give_back("b", {0, 1, 0.9f}); CHECK(w && near_(w->volume, 0.5f)); k.written("b"); CHECK(!k.give_back("b", *w));
    // Apunte de una sesión anterior.
    k.step("c", user, 0.1f, 0.5f);
    const std::string note = k.note();
    CHECK(note.find("Spotify") == std::string::npos);
    LevelKeeper n; n.recover(note); CHECK(!n.empty() && n.note() == note);
    w = n.give_back("c", {0.08f, 0.5f, 0.9f}); CHECK(w && near_(w->volume, 0.8f) && near_(w->left, 1));
    LevelKeeper h; h.recover(note); w = h.give_back("c", {0.95f, 1, 1}); CHECK(!w); // el usuario ya lo subió
    for (const char* bad : {"", "otra cosa\nc 1 1 1\n", "vice-audio-volumen 1\nc nan 1 1\n", "vice-audio-volumen 1\nc 7 1 1\n", "vice-audio-volumen 1\nc 0.5\n"}) { LevelKeeper x; x.recover(bad); CHECK(x.empty()); }
    LevelKeeper q; CHECK(!q.step("z", {NAN, 1, 1}, 0.5f, 0) && q.empty());
}

// Mezclador simulado, compartido con la prueba.
struct Mixer {
    std::mutex mu;
    Levels v{0.8f, 1, 1};
    bool open = true, broken = false;
    int fail = 0; // rechazar tantas escrituras
    bool ignore = false;   // decir que sí y no hacer nada
    bool only_volume = false; // cambiar el volumen y rechazar los canales
    std::vector<LevelSession> more; // otras sesiones de Spotify
    std::atomic<int> reads{0}, writes{0};
    std::atomic<float> lowest{1}, highest{0};
    std::atomic<bool> unnoted{false}; // se escribió algo distinto sin haberlo apuntado antes
    fs::path note;
    Levels now() { std::lock_guard l(mu); return v; }
};
struct MixerBackend : LevelBackend {
    std::shared_ptr<Mixer> m;
    explicit MixerBackend(std::shared_ptr<Mixer> x) : m(std::move(x)) {}
    std::vector<LevelSession> read(bool) override {
        std::lock_guard l(m->mu); ++m->reads;
        if (m->broken) throw 1;
        if (!m->open) return {};
        std::vector<LevelSession> r{{"s1", m->v}};
        r.insert(r.end(), m->more.begin(), m->more.end());
        return r;
    }
    void write(size_t i, const Levels& x) override {
        std::lock_guard l(m->mu); ++m->writes;
        if (m->broken) throw 1;
        if (m->fail > 0) { --m->fail; throw 1; }
        if (m->ignore) return;
        if (m->only_volume) { m->v.volume = x.volume; throw 1; }
        if (i) { m->more.at(i - 1).now = x; return; }
        if (!fs::exists(m->note)) m->unnoted = true;
        m->v = x; m->lowest = std::min(m->lowest.load(), x.volume); m->highest = std::max(m->highest.load(), x.volume);
    }
};

static void test_level_worker() {
    const auto d = tmp_dir("volumen");
    const fs::path note = d / "spotify-volumen.txt";
    auto m = std::make_shared<Mixer>(); m->note = note;
    const auto near_ = [&](float v) { return std::fabs(m->now().volume - v) < 0.01f; };
    const auto make = [&] { return std::make_unique<LevelWorker>([m] { return std::make_unique<MixerBackend>(m); }, note); };
    const auto hold = [](LevelWorker& w, LevelGoal g, const std::function<bool()>& f, int ms = 4000) {
        for (int i = 0; i < ms / 5; ++i) { w.set(g, false); if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        return false;
    };
    {
        auto w = make();
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        CHECK(m->reads == 0 && !w->ready()); // sin usar, ni una consulta
        CHECK(hold(*w, {0.25f, 0, 0.02f}, [&] { return near_(0.2f); }) && w->ready() && fs::exists(note) && !m->unnoted);
        hold(*w, {0.25f, 0, 0.02f}, [] { return false; }, 200);
        const int writes = m->writes;
        hold(*w, {0.25f, 0, 0.02f}, [] { return false; }, 300); CHECK(m->writes == writes); // quieto: nada que escribir
        CHECK(hold(*w, {0.25f, 1, 0.02f}, [&] { return m->now().left < 0.02f && m->now().right > 0.98f; }));
        { std::lock_guard l(m->mu); m->v.volume = 0.1f; } // el usuario mueve el mezclador
        CHECK(hold(*w, {0.25f, 0, 0.02f}, [&] { return m->now().left > 0.98f; })); // vuelve del todo a un lado
        w->release(); CHECK(wait_for([&] { return near_(0.4f) && !fs::exists(note); }));
        CHECK(wait_for([&] { return !w->ready(); }));
        // Desde el silencio, sin golpe.
        { std::lock_guard l(m->mu); m->v = {0.8f, 1, 1}; m->lowest = 1; }
        w->set({1, 0, 0.1f}, true); CHECK(wait_for([&] { return m->now().volume < 0.3f; }));
        CHECK(hold(*w, {1, 0, 0.1f}, [&] { return near_(0.8f); }) && m->highest <= 0.801f);
        CHECK(wait_for([&] { return !fs::exists(note); })); // todo como estaba: sin nada pendiente
        // El juego se para: se devuelve solo; al volver, sigue donde iba.
        CHECK(hold(*w, {0.25f, 0, 0.02f}, [&] { return near_(0.2f); }));
        CHECK(wait_for([&] { return near_(0.8f); }));
        w->idle_gain(0.5f);
        CHECK(hold(*w, {0.5f, 0, 0.02f}, [&] { return near_(0.4f); }));
        CHECK(wait_for([&] { return near_(0.2f); })); // regla "bajar"
        CHECK(hold(*w, {0.5f, 0, 0.02f}, [&] { return near_(0.4f); }));
        // Avería del servicio de audio y recuperación.
        { std::lock_guard l(m->mu); m->broken = true; }
        hold(*w, {0.1f, 0, 0.02f}, [] { return false; }, 300);
        { std::lock_guard l(m->mu); m->broken = false; }
        CHECK(hold(*w, {0.1f, 0, 0.02f}, [&] { return near_(0.08f); }, 8000));
        // Spotify se cierra y vuelve con el volumen que Windows recuerda.
        { std::lock_guard l(m->mu); m->open = false; }
        CHECK(hold(*w, {0.1f, 0, 0.02f}, [&] { return !w->ready(); }) && fs::exists(note));
        { std::lock_guard l(m->mu); m->open = true; }
        CHECK(hold(*w, {0.1f, 0, 0.02f}, [&] { return w->ready(); }));
    } // al cerrar se devuelve
    CHECK(near_(0.8f) && !fs::exists(note) && !m->unnoted);
    // Cierre de golpe: queda el apunte y la siguiente vez se devuelve sin pedir nada.
    fs::path keep = d / "copia";
    { auto w = make(); CHECK(hold(*w, {0.1f, 0.5f, 0.02f}, [&] { return near_(0.08f) && m->now().left < 0.6f; })); fs::copy_file(note, keep); }
    { std::lock_guard l(m->mu); m->v = {0.08f, 0.55f, 1}; } fs::copy_file(keep, note);
    { auto w = make(); CHECK(wait_for([&] { return near_(0.8f) && m->now().left == 1 && !fs::exists(note); })); }
    { std::lock_guard l(m->mu); m->v = {0.08f, 0.55f, 1}; } fs::copy_file(keep, note);
    { std::lock_guard l(m->mu); m->open = false; } MixerBackend b(m);
    CHECK(!restore_levels(b, note) && fs::exists(note)); // Spotify cerrado: sigue pendiente
    { std::lock_guard l(m->mu); m->open = true; }
    CHECK(restore_levels(b, note) && near_(0.8f) && !fs::exists(note) && restore_levels(b, note));
    // Encender y apagar deprisa desde otro hilo.
    { auto w = make(); for (int i = 0; i < 3000; ++i) { i % 7 ? w->set({float(i % 10) / 10, 0, 0.01f}, i % 3 == 0) : w->release(); } w->release(); CHECK(wait_for([&] { return near_(0.8f); })); }
    CHECK(near_(0.8f) && !m->unnoted);
}

// Windows rechaza algo justo cuando no debe: el volumen del usuario no se puede perder.
static void test_level_failures() {
    const auto d = tmp_dir("volumen-fallos");
    const fs::path note = d / "spotify-volumen.txt";
    auto m = std::make_shared<Mixer>(); m->note = note;
    const auto near_ = [&](float v) { return std::fabs(m->now().volume - v) < 0.01f; };
    const auto make = [&] { return std::make_unique<LevelWorker>([m] { return std::make_unique<MixerBackend>(m); }, note); };
    const auto hold = [](LevelWorker& w, LevelGoal g, const std::function<bool()>& f, int ms = 4000) {
        for (int i = 0; i < ms / 5; ++i) { w.set(g, false); if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        return false;
    };
    const auto fail = [&](int n) { std::lock_guard l(m->mu); m->fail = n; };
    const auto fresh = [&] { fs::remove_all(note); std::lock_guard l(m->mu); m->v = {0.8f, 1, 1}; m->more.clear(); m->fail = 0; };
    fresh();
    { // al devolverlo
        auto w = make();
        CHECK(hold(*w, {0.25f, 0, 0.02f}, [&] { return near_(0.2f); }));
        fail(1); w->release();
        CHECK(wait_for([&] { return near_(0.8f) && !fs::exists(note); }));
        CHECK(hold(*w, {0.25f, 0, 0.02f}, [&] { return near_(0.2f); }));
        fail(1); w->release(); wait_for([&] { std::lock_guard l(m->mu); return m->fail == 0; });
        CHECK(hold(*w, {0.5f, 0, 0.02f}, [&] { return near_(0.4f); })); // y si vuelve a sonar antes de repetirlo
        w->release(); CHECK(wait_for([&] { return near_(0.8f) && !fs::exists(note); }));
    }
    fresh();
    { // a mitad de un cambio: lo que quedó en Windows no lo ha puesto el usuario
        auto w = make();
        CHECK(hold(*w, {0.5f, 0, 0.02f}, [&] { return near_(0.4f); }));
        fail(1);
        CHECK(hold(*w, {0.3f, 0, 0.001f}, [&] { return near_(0.24f); }));
        w->release(); CHECK(wait_for([&] { return near_(0.8f) && !fs::exists(note); }));
    }
    fresh();
    { // al cerrar el juego
        auto w = make();
        CHECK(hold(*w, {0.25f, 0, 0.02f}, [&] { return near_(0.2f); }));
        fail(1); w.reset(); CHECK(near_(0.8f) && !fs::exists(note));
    }
    fresh();
    { // sin poder guardar el apunte no se toca nada
        fs::create_directories(note / "x");
        auto w = make();
        hold(*w, {0.25f, 0, 0.02f}, [] { return false; }, 1200);
        CHECK(near_(0.8f) && !w->ready());
        fs::remove_all(note);
        CHECK(hold(*w, {0.25f, 0, 0.02f}, [&] { return near_(0.2f); }, 8000) && fs::exists(note));
        w->release(); CHECK(wait_for([&] { return near_(0.8f) && !fs::exists(note); }));
    }
    fresh();
    { // una sesión averiada no impide devolver la otra
        { std::lock_guard l(m->mu); m->more = {{"s2", {0.6f, 1, 1}}}; }
        auto w = make();
        CHECK(hold(*w, {0.5f, 0, 0.02f}, [&] { std::lock_guard l(m->mu); return std::fabs(m->v.volume - 0.4f) < 0.01f && std::fabs(m->more[0].now.volume - 0.3f) < 0.01f; }));
        fail(1); w->release();
        CHECK(wait_for([&] { std::lock_guard l(m->mu); return m->more[0].now.volume > 0.59f; }, 150));
        CHECK(wait_for([&] { return near_(0.8f) && !fs::exists(note); }));
    }
    fresh();
    { // sesiones gemelas: si una desaparece, no queda un aviso pendiente para siempre
        { std::lock_guard l(m->mu); m->more = {{"s1-1", {0.8f, 1, 1}}}; }
        auto w = make();
        CHECK(hold(*w, {0.5f, 0, 0.02f}, [&] { std::lock_guard l(m->mu); return std::fabs(m->more[0].now.volume - 0.4f) < 0.01f; }));
        { std::lock_guard l(m->mu); m->more.clear(); }
        w->release(); CHECK(wait_for([&] { return near_(0.8f) && !fs::exists(note); }));
    }
}

// Fin de la atenuación con la sesión activa (gain=1, pan=0) y Windows rechazando la vuelta: el apunte tiene que seguir.
static std::string g_exe;
static constexpr int kRejectAll = 1 << 30;
static void cut_child(const fs::path& note) { // otro proceso: 80 %, atenuado al 20 %, vuelta rechazada y corte sin despedida
    auto m = std::make_shared<Mixer>(); m->note = note;
    LevelWorker w([m] { return std::make_unique<MixerBackend>(m); }, note);
    const auto hold = [&](LevelGoal g, const std::function<bool()>& f) { for (int i = 0; i < 800; ++i) { w.set(g, false); if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return false; };
    if (!hold({0.25f, 0, 0.02f}, [&] { return std::fabs(m->now().volume - 0.2f) < 0.01f; })) std::_Exit(3);
    int before;
    { std::lock_guard l(m->mu); m->fail = kRejectAll; before = m->writes; }
    if (!hold({1, 0, 0.02f}, [&] { return m->writes >= before + 2; })) std::_Exit(4);
    std::_Exit(std::fabs(m->now().volume - 0.2f) < 0.01f ? 7 : 5);
}
static void test_level_restore() {
    const auto near_ = [](float a, float b) { return std::fabs(a - b) < 0.002f; };
    const Levels user{0.8f, 1, 1}, low{0.2f, 1, 1};
    const auto note_ok = [](const LevelKeeper& k) { return k.touched() && k.note().find("0.8 1 1") != std::string::npos; };
    { // solo las cuentas
        LevelKeeper k;
        auto w = k.step("a", user, 0.25f, 0); CHECK(w && near_(w->volume, 0.2f)); k.written("a");
        CHECK(!k.step("a", low, 0.25f, 0));
        for (int i = 0; i < 3; ++i) { w = k.step("a", low, 1, 0); CHECK(w && near_(w->volume, 0.8f) && note_ok(k)); } // rechazada: no se llama a written()
        k.written("a"); CHECK(note_ok(k));                    // aceptada, pero aún sin ver
        w = k.step("a", low, 1, 0); CHECK(w && near_(w->volume, 0.8f) && note_ok(k)); // no era verdad
        LevelKeeper next; next.recover(k.note()); w = next.step("a", low, 1, 0); CHECK(w && near_(w->volume, 0.8f) && note_ok(next)); // lo mismo tras un cierre brusco
        next.written("a"); CHECK(!next.step("a", user, 1, 0) && next.note().empty());
        k.written("a"); CHECK(!k.step("a", user, 1, 0) && k.note().empty() && !k.touched());
    }
    { // solo vuelve el volumen, no el lado
        LevelKeeper k; k.step("a", user, 0.25f, 0.8f); k.written("a");
        const Levels part{0.8f, 0.3f, 1}; const auto w = k.step("a", part, 1, 0); CHECK(w && near_(w->left, 1) && note_ok(k));
        LevelKeeper g; g.step("a", user, 0.25f, 0.8f); g.written("a"); CHECK(g.give_back("a", part) && note_ok(g)); g.written("a"); CHECK(!g.empty() && g.give_back("a", part)); g.written("a"); CHECK(!g.give_back("a", user) && g.empty());
    }
    { // Windows redondea: no se escribe sin fin ni se queda pendiente
        LevelKeeper k; k.step("a", user, 0.25f, 0); k.written("a"); k.step("a", low, 1, 0); k.written("a");
        CHECK(!k.step("a", {0.7991f, 1, 1}, 1, 0) && k.note().empty());
        LevelKeeper g; g.step("a", user, 0.25f, 0); g.written("a"); g.give_back("a", low); g.written("a"); CHECK(!g.give_back("a", {0.7991f, 1, 1}) && g.empty());
    }
    { // el usuario mueve el mezclador justo después de una escritura aceptada: cuenta con la ganancia nueva
        LevelKeeper k; k.step("a", user, 0.5f, 0); k.written("a"); k.step("a", {0.4f, 1, 1}, 0.25f, 0); k.written("a");
        k.step("a", {0.1f, 1, 1}, 0.25f, 0); const auto w = k.give_back("a", {0.1f, 1, 1}); CHECK(w && near_(w->volume, 0.4f));
    }
    { // o lo arregla a mano porque la vuelta no llega: vale lo que ponga, sin multiplicarlo
        LevelKeeper k; k.step("a", user, 0.25f, 0); k.written("a"); k.step("a", low, 1, 0);
        CHECK(!k.step("a", {0.5f, 1, 1}, 1, 0) && k.note().empty() && !k.give_back("a", {0.5f, 1, 1}) && k.empty());
    }
    // Con el hilo y el archivo de verdad.
    const auto d = tmp_dir("volumen-vuelta");
    const fs::path note = d / "spotify-volumen.txt";
    auto m = std::make_shared<Mixer>(); m->note = note;
    const auto vol = [&](float v) { return std::fabs(m->now().volume - v) < 0.01f; };
    const auto make = [&] { return std::make_unique<LevelWorker>([m] { return std::make_unique<MixerBackend>(m); }, note); };
    const auto hold = [](LevelWorker& w, LevelGoal g, const std::function<bool()>& f, int ms = 4000) {
        for (int i = 0; i < ms / 5; ++i) { w.set(g, false); if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        return false;
    };
    const auto text = [](const fs::path& p) { std::ifstream f(p); return std::string(std::istreambuf_iterator<char>(f), {}); };
    enum { Reject, Ignore, OnlyVolume, Paused };
    for (int how : {Reject, Ignore, OnlyVolume, Paused}) {
        { std::lock_guard l(m->mu); m->v = user; m->fail = 0; m->ignore = m->only_volume = false; } fs::remove(note);
        auto w = make();
        const float pan = how == OnlyVolume ? 0.8f : 0;
        CHECK(hold(*w, {0.25f, pan, 0.02f}, [&] { return vol(0.2f); })); hold(*w, {0.25f, pan, 0.02f}, [] { return false; }, 150);
        int before;
        { std::lock_guard l(m->mu); (how == Ignore ? m->ignore : how == OnlyVolume ? m->only_volume : (m->fail = kRejectAll, m->ignore)) = how == Ignore || how == OnlyVolume; before = m->writes; }
        const auto tried = [&] { return m->writes >= before + 2; };
        if (how == Paused) CHECK(wait_for(tried, 6000)); // el juego deja de llamar: menú de pausa
        else CHECK(hold(*w, {1, 0, 0.02f}, tried));
        hold(*w, {1, 0, 0.02f}, [] { return false; }, 100);
        CHECK(text(note).find("0.8 1 1") != std::string::npos);
        // Lo que quedaría en disco tras un corte de luz, y el siguiente arranque con Windows ya sano.
        const fs::path after = d / "despues.txt"; std::error_code ec; fs::remove(after, ec); fs::copy_file(note, after, ec);
        { auto m2 = std::make_shared<Mixer>(); m2->note = after; m2->v = m->now();
          LevelWorker again([m2] { return std::make_unique<MixerBackend>(m2); }, after);
          again.set({1, 0, 0.02f}, false);
          CHECK(wait_for([&] { again.set({1, 0, 0.02f}, false); const Levels n = m2->now(); return near_(n.volume, 0.8f) && near_(n.left, 1) && !fs::exists(after); })); }
        // Y sin corte: en cuanto Windows lo acepta, vuelve y se borra el apunte.
        { std::lock_guard l(m->mu); m->fail = 0; m->ignore = m->only_volume = false; }
        CHECK(hold(*w, {1, 0, 0.02f}, [&] { const Levels n = m->now(); return near_(n.volume, 0.8f) && near_(n.left, 1) && !fs::exists(note); }, 12000));
        const int calm = m->writes; hold(*w, {1, 0, 0.02f}, [] { return false; }, 200); CHECK(m->writes == calm);
        // Lo mismo al devolverlo del todo, si Windows dice que sí y no lo hace.
        CHECK(hold(*w, {0.25f, 0, 0.02f}, [&] { return vol(0.2f); }));
        { std::lock_guard l(m->mu); m->ignore = true; } w->release(); std::this_thread::sleep_for(std::chrono::milliseconds(80));
        CHECK(text(note).find("0.8 1 1") != std::string::npos);
        { std::lock_guard l(m->mu); m->ignore = false; } CHECK(wait_for([&] { return vol(0.8f) && !fs::exists(note); }, 6000));
    }
    { // la herramienta de reparación tampoco lo da por hecho
        { std::ofstream(note) << "vice-audio-volumen 1\ns1 0.8 1 1\n"; }
        { std::lock_guard l(m->mu); m->v = low; m->ignore = true; } MixerBackend b(m);
        CHECK(!restore_levels(b, note) && fs::exists(note));
        { std::lock_guard l(m->mu); m->ignore = false; } CHECK(restore_levels(b, note) && vol(0.8f) && !fs::exists(note));
    }
    { // un proceso de verdad que muere a mitad
        const fs::path n = d / "proceso.txt";
        std::string cmd = "\"" + g_exe + "\" --corte \"" + n.string() + "\"";
#ifdef _WIN32
        cmd = "\"" + cmd + "\""; // cmd.exe quita las comillas de fuera
#endif
        int rc = std::system(cmd.c_str());
#ifndef _WIN32
        rc = WEXITSTATUS(rc);
#endif
        CHECK(rc == 7);
        CHECK(text(n).find("0.8 1 1") != std::string::npos);
        auto m2 = std::make_shared<Mixer>(); m2->note = n; m2->v = low;
        { LevelWorker w([m2] { return std::make_unique<MixerBackend>(m2); }, n); CHECK(wait_for([&] { return near_(m2->now().volume, 0.8f) && !fs::exists(n); })); }
    }
}

// El móvil es el mando; por dónde suena se elige aparte.
static void test_app_output() {
    for (bool sp : {false, true}) {
        Rig r("app7j", false);
        auto lv = std::make_shared<FakeLevel::State>();
        r.app.reset();
        r.app = std::make_unique<App>(r.dir, r.game, std::make_unique<FakeMedia>(r.ms, r.log, r.media_on), r.opt, std::make_unique<FakeLevel>(lv));
        wait_for([&] { return r.app->engine().status().has_track; });
        auto& c = r.app->config_for_tests();
        c.per_car = false;
        if (sp) { c.source = Source::Spotify; r.ms.available = true; }
        const auto sounds = [&] { return sp ? r.ms.playing : r.app->engine().playing(); };
        r.game.s.worn = 0; // no lleva ninguno
        c.output = Output::Ears;
        r.game.s.phone_open = true; r.run(0.5, Rig::menu()); CHECK(r.app->view().docked);
        r.run(0.5, Rig::toggle()); r.run(1); CHECK(sounds());
        const auto serial = r.app->engine().status().serial;
        const size_t orders = r.log.size();
        r.game.s.phone_open = false; r.run(5); CHECK(sounds() && !r.app->menu_open()); // guarda el móvil y camina
        r.enter(1); r.run(5); CHECK(sounds());
        r.leave(30); r.run(5); CHECK(sounds());
        CHECK(sp ? r.log.size() == orders : r.app->engine().status().serial == serial); // ni una orden de más, ni otra canción
        // Coche: con auriculares puestos también se queda en él.
        r.game.s.worn = 1; c.output = Output::Car; r.game.s.source_pos = {500, 0, 0}; r.run(8); CHECK(!sounds() && !r.game.need.ears);
        r.enter(1); r.run(3); CHECK(sounds());
        // Altavoz del móvil: flojo, más aún en el bolsillo, y no depende del coche.
        r.leave(500); c.output = Output::Phone; r.game.s.phone_open = true; r.run(3); CHECK(sounds());
        if (sp) { const float hand = lv->g.gain; r.game.s.phone_open = false; r.run(3); CHECK(lv->g.gain < hand && lv->g.gain > 0 && sounds()); }
        r.game.s.swimming = true; r.run(8); CHECK(!sounds() && r.app->pause_reason() == "En pausa: nadando"); r.game.s.swimming = false; r.run(4); CHECK(sounds());
        // Automática: sin auriculares se queda en el coche; al ponérselos, sigue.
        c.output = Output::Auto; r.game.s.worn = 0; r.run(8); CHECK(!sounds()); r.game.s.worn = 1; r.run(3); CHECK(sounds());
    }
    CHECK(phone_speaker(true).gain > phone_speaker(false).gain && phone_speaker(true).bass == 0 && phone_speaker(true).width == 0 && phone_speaker(false).cutoff_hz < phone_speaker(true).cutoff_hz);
    // El botón de Sonando y los ajustes de versiones anteriores.
    Rig r("app7k");
    r.run(0.2, Rig::menu()); for (int i = 0; i < 3; ++i) r.key(Nav::TabNext);
    r.key(Nav::Down); for (int i = 0; i < 6; ++i) r.key(Nav::Right);
    CHECK(r.app->view().hint == "Salida: Automática");
    r.key(Nav::Accept); CHECK(r.app->config().output == Output::Ears && r.app->view().hint == "Salida: Auriculares");
    const auto f = r.dir / "viejo.ini";
    for (auto [t, o] : {std::pair{"on", Output::Ears}, {"off", Output::Car}, {"auto", Output::Auto}}) {
        { std::ofstream(f) << "[radio]\nheadphones = " << t << "\n"; } Config old; CHECK(Config::load(f, old) && old.output == o);
    }
}

static void test_app_spotify_world() {
    Rig r("app30", false);
    auto lv = std::make_shared<FakeLevel::State>();
    r.app.reset();
    const auto open = [&] { r.app = std::make_unique<App>(r.dir, r.game, std::make_unique<FakeMedia>(r.ms, r.log, r.media_on), r.opt, std::make_unique<FakeLevel>(lv)); };
    open();
    r.ms.available = r.ms.running = true; r.ms.track = {"Tema", "Grupo"}; r.ms.duration = 100;
    auto& c = r.app->config_for_tests();
    r.enter(1); r.run(0.5, Rig::toggle());
    CHECK(lv->sets == 0 && !lv->held); // con música local no se toca el mezclador
    c.source = Source::Spotify; r.run(1);
    CHECK(r.ms.playing && lv->held && lv->silent > 0); // empieza en silencio y sube
    const float inside = lv->g.gain; CHECK(inside > 0.5f && std::fabs(lv->g.pan) < 0.2f);
    // Se baja: sigue sonando desde el coche, más baja y a su lado.
    const size_t n = r.log.size();
    r.leave(5); r.run(2);
    const float five = lv->g.gain;
    CHECK(r.ms.playing && r.log.size() == n && r.game.need.source && five < inside && five > 0.004f && lv->g.pan > 0.2f);
    r.game.s.source_pos = {-5, 0, 0}; r.run(1); CHECK(lv->g.pan < -0.2f);
    r.game.s.cabin.door[0] = 1; r.run(1); CHECK(lv->g.gain > five * 1.1f); r.game.s.cabin.door[0] = 0;
    r.game.s.walls = true; r.run(1); CHECK(lv->g.gain < five); r.game.s.walls = false;
    r.game.s.source_pos = {15, 0, 0}; r.run(1); CHECK(lv->g.gain < five && r.ms.playing);
    // Una pausa de carga corta no la corta.
    r.game.s.ready = false; r.run(0.2); r.game.s.ready = true; r.run(0.3); CHECK(r.ms.playing && r.log.size() == n);
    // Lejos deja de oírse: se pausa y Windows recupera lo suyo. Al volver, sigue.
    r.game.s.source_pos = {300, 0, 0}; r.run(3);
    CHECK(!r.ms.playing && lv->g.gain == 1 && lv->g.pan == 0);
    int s0 = lv->silent;
    r.game.s.source_pos = {4, 0, 0}; r.run(1); CHECK(r.ms.playing && lv->silent > s0 && lv->g.gain < inside);
    // Yendo y viniendo por el límite de lo audible no se pausa y reanuda sin parar.
    { const size_t n0 = r.log.size(); float edge = 4;
      while (exterior(c, {}, r.game.s.listener, {edge, 0, 0}, {}).gain > 0.004f) edge += 0.1f;
      for (int i = 0; i < 40; ++i) { r.game.s.source_pos = {edge + (i % 2 ? -0.3f : 0.3f), 0, 0}; r.run(1.5); }
      CHECK(r.log.size() <= n0 + 1); r.game.s.source_pos = {4, 0, 0}; r.run(1); CHECK(r.ms.playing); }
    // Fundido antes de pausar.
    c.exit_mode = ExitMode::Pause; r.enter(1); r.run(1); r.leave(3);
    bool faded = false; for (int i = 0; i < 30 && r.ms.playing; ++i) { r.run(0.05); faded |= r.ms.playing && lv->g.gain == 0; }
    CHECK(faded && !r.ms.playing);
    // Pausada a mano no vuelve sola al subirse.
    r.enter(1); r.run(1); CHECK(r.ms.playing);
    { Input i; i.play = true; r.run(1, i); } CHECK(!r.ms.playing && lv->g.gain == 1);
    r.leave(3); r.run(2); r.enter(1); r.run(2); CHECK(!r.ms.playing);
    s0 = lv->silent; { Input i; i.play = true; r.run(1, i); } CHECK(r.ms.playing && lv->silent > s0);
    // Bajar en una situación, ahora también con Spotify.
    const float full = lv->g.gain;
    { const size_t orders = r.log.size(); r.game.s.calling = true; r.run(2); CHECK(std::fabs(lv->g.gain / full - 0.3f) < 0.03f && r.ms.playing);
      r.game.s.calling = false; r.run(3); CHECK(std::fabs(lv->g.gain - full) < 0.01f && r.log.size() == orders); } // sin pausas ni órdenes a Spotify
    r.run(0.2); CHECK(r.game.need.talk);
    r.game.s.talking = true; r.run(1); CHECK(std::fabs(lv->g.gain / full - c.duck_level) < 0.05f && r.ms.playing); r.game.s.talking = false; r.run(3);
    // Volumen propio, con teclas.
    { Input i; i.volume = -1; r.run(0.2, i); } CHECK(std::fabs(c.spotify_volume - 0.95f) < 0.001f && lv->g.gain < full && c.volume == Config{}.volume);
    // Motor apagado, si se pide.
    c.rule(Moment::Engine) = Rule::Mute; r.run(0.2); CHECK(r.game.need.engine);
    r.game.s.engine_off = true; r.run(1); CHECK(r.ms.playing); r.run(3); CHECK(!r.ms.playing);
    r.game.s.engine_off = false; r.run(1); CHECK(r.ms.playing);
    c.rule(Moment::Engine) = Rule::Keep;
    // Pantalla: el volumen es de verdad.
    r.run(0.1, Rig::menu()); r.tab(3); CHECK(std::fabs(r.app->view().volume - 0.95f) < 0.001f);
    r.run(0.1, Rig::menu());
    // Sin obedecer Windows, como en 0.4.0: al salir se pausa.
    lv->ready = false; c.exit_mode = Config{}.exit_mode; r.run(0.5); CHECK(static_cast<MusicHost&>(*r.app).volume() < 0);
    r.leave(3); r.run(1); CHECK(!r.ms.playing);
    lv->ready = true; r.run(1); CHECK(r.ms.playing);
    // Apagada: el volumen vuelve al usuario y la radio original manda.
    r.enter(1); r.run(1); r.run(3, Rig::toggle()); CHECK(!lv->held && !r.app->config().active);
    r.run(1, Rig::toggle()); CHECK(lv->held && r.ms.playing);
    c.spotify_world = false; r.run(1); CHECK(!lv->held && r.ms.playing && static_cast<MusicHost&>(*r.app).volume() < 0); // desactivado: no se toca
    c.spotify_world = true; r.run(1); CHECK(lv->held);
    c.source = Source::Local; r.run(4); CHECK(!lv->held);
    c.source = Source::Spotify; r.run(1); CHECK(lv->held);
    r.app->stand_down(true); CHECK(!lv->held || lv->g.gain == 1);
    r.app->shutdown();
}

static void test_interop() {
    char t[8]; copy_text(t, sizeof t, "añoñañaña"); CHECK(std::string(t) == "añoña" || std::string(t) == "añoñ"); CHECK((sanitize_utf8(t, 99) == t));
    Interop x;
    vice_music_state_v1 st{}; CHECK(x.state(&st) == VICE_MUSIC_BAD_ARGUMENT && x.state(nullptr) == VICE_MUSIC_BAD_ARGUMENT);
    st.size = sizeof st; CHECK(x.state(&st) == VICE_MUSIC_NOT_RUNNING && x.command("a", 0, 0) == VICE_MUSIC_NOT_RUNNING && x.quiet("a", 0, 9) == VICE_MUSIC_NOT_RUNNING);
    x.open(true, false); CHECK(x.state(&st) == VICE_MUSIC_OK && x.command("a", 0, 0) == VICE_MUSIC_DENIED && x.quiet("a", 0, 9) == VICE_MUSIC_DENIED && x.host_ui("a", 9) == VICE_MUSIC_DENIED);
    x.open(false, true); CHECK(x.state(&st) == VICE_MUSIC_DENIED);
    x.open(true, true); CHECK(x.command("a", VICE_MUSIC_PLAY, 0) == VICE_MUSIC_UNAVAILABLE);
    { vice_music_state_v1 all{}; all.can = ~0u; x.publish(all); }
    for (const char* bad : {"", "ñ", "a\nb", "12345678901234567890123456789012"}) CHECK(x.command(bad, 0, 0) == VICE_MUSIC_BAD_ARGUMENT);
    CHECK(x.command(nullptr, 0, 0) == VICE_MUSIC_BAD_ARGUMENT && x.command("a", 10, 0) == VICE_MUSIC_BAD_ARGUMENT && x.command("a", ~0u, 0) == VICE_MUSIC_BAD_ARGUMENT);
    CHECK(x.command("a", VICE_MUSIC_SET_VOLUME, NAN) == VICE_MUSIC_BAD_ARGUMENT && x.command("a", VICE_MUSIC_SEEK, -1) == VICE_MUSIC_BAD_ARGUMENT && x.command("a", VICE_MUSIC_SET_SOURCE, 2) == VICE_MUSIC_BAD_ARGUMENT);
    CHECK(x.quiet("a", NAN, 9) == VICE_MUSIC_BAD_ARGUMENT && x.quiet("a", 2, 9) == VICE_MUSIC_BAD_ARGUMENT);
    int taken = 0; for (int i = 0; i < 30; ++i) taken += x.command("a", VICE_MUSIC_NEXT, 0) == VICE_MUSIC_OK; CHECK(taken == 16);
    while (x.take()) --taken; CHECK(taken == 0);
    CHECK(x.quiet_level() == 1); x.quiet("a", 0.5f, 60); x.quiet("b", 0.2f, 60000); CHECK(x.quiet_level() == 0.2f);
    x.quiet("b", 0, 0); CHECK(x.quiet_level() == 0.5f); CHECK(wait_for([&] { return x.quiet_level() == 1; }, 1000)); // caduca sola
    CHECK(x.host_ui("a", 60) == VICE_MUSIC_OK && x.hosted() && x.host_ui("b", 60) == VICE_MUSIC_BUSY); CHECK(wait_for([&] { return !x.hosted(); }, 1000) && x.host_ui("b", 60) == VICE_MUSIC_OK);
    x.close(); CHECK(!x.hosted() && x.state(&st) == VICE_MUSIC_NOT_RUNNING);

    // Con el mod entero.
    Rig r("app31", false);
    r.app.reset(); r.opt.interop = &x;
    auto lv = std::make_shared<FakeLevel::State>();
    r.app = std::make_unique<App>(r.dir, r.game, std::make_unique<FakeMedia>(r.ms, r.log, r.media_on), r.opt, std::make_unique<FakeLevel>(lv));
    wait_for([&] { return r.app->engine().status().has_track; });
    const auto get = [&] { r.run(0.15); vice_music_state_v1 v{}; v.size = sizeof v; CHECK(x.state(&v) == VICE_MUSIC_OK); return v; };
    const auto ask = [&](uint32_t c, double v = 0) { const int32_t a = x.command("prueba", c, v); r.run(0.3); return a; };
    r.enter(1); st = get();
    CHECK(!(st.flags & VICE_MUSIC_STATION_ON) && (st.flags & VICE_MUSIC_IN_VEHICLE) && st.route == VICE_MUSIC_SILENT && ask(VICE_MUSIC_NEXT) == VICE_MUSIC_UNAVAILABLE);
    CHECK(ask(VICE_MUSIC_SET_STATION, 1) == VICE_MUSIC_OK); st = get();
    CHECK((st.flags & (VICE_MUSIC_STATION_ON | VICE_MUSIC_PLAYING)) == (VICE_MUSIC_STATION_ON | VICE_MUSIC_PLAYING) && st.route == VICE_MUSIC_CABIN && st.title[0] && st.source == VICE_MUSIC_LOCAL && std::string(st.station) == "Vice Music");
    const uint32_t song = st.track_serial;
    CHECK(ask(VICE_MUSIC_NEXT) == VICE_MUSIC_OK && wait_for([&] { return get().track_serial != song; }, 100));
    ask(VICE_MUSIC_PAUSE); st = get(); CHECK((st.flags & VICE_MUSIC_PAUSED_BY_USER) && !(st.flags & VICE_MUSIC_PLAYING));
    ask(VICE_MUSIC_PAUSE); CHECK(get().flags & VICE_MUSIC_PAUSED_BY_USER); // repetirla no la reanuda
    ask(VICE_MUSIC_PLAY); CHECK(get().flags & VICE_MUSIC_PLAYING); ask(VICE_MUSIC_PLAY); CHECK(get().flags & VICE_MUSIC_PLAYING);
    ask(VICE_MUSIC_SET_VOLUME, 0.4); CHECK(std::fabs(get().volume - 0.4f) < 0.001f && std::fabs(r.app->config().volume - 0.4f) < 0.001f);
    // Interfaz: la abre y la cierra; si la muestra otro mod, no hay dos.
    CHECK(ask(VICE_MUSIC_OPEN_UI) == VICE_MUSIC_OK && r.app->menu_open() && (get().flags & VICE_MUSIC_UI_OPEN)); ask(VICE_MUSIC_CLOSE_UI); CHECK(!r.app->menu_open());
    r.app->config_for_tests().phone_app = r.game.icon = true;
    r.run(0.1, Rig::menu()); CHECK(r.app->menu_open());
    x.host_ui("experience", 400); r.run(0.1); CHECK(!r.app->menu_open() && !r.game.icon);
    r.run(0.1, Rig::menu()); CHECK(!r.app->menu_open()); st = get(); CHECK((st.flags & VICE_MUSIC_UI_HOSTED) && !(st.can >> VICE_MUSIC_OPEN_UI & 1));
    { r.game.s.app_launch = true; r.game.s.phone_open = true; r.run(0.1); CHECK(!r.app->menu_open()); r.game.s.phone_open = false; }
    const int told = r.game.notices; ask(VICE_MUSIC_NEXT); r.run(1); CHECK(r.game.notices == told);
    CHECK(wait_for([&] { return !x.hosted(); }, 1000)); r.run(0.1); CHECK(r.game.icon); r.run(0.1, Rig::menu()); CHECK(r.app->menu_open()); r.run(0.1, Rig::menu());
    // Spotify: mismas órdenes, y bajarla con el volumen de Windows.
    r.ms.available = r.ms.running = true; r.ms.track = {"Tema", "Grupo"}; r.ms.duration = 100;
    CHECK(ask(VICE_MUSIC_SET_SOURCE, 1) == VICE_MUSIC_OK); r.run(1); st = get();
    CHECK(st.source == VICE_MUSIC_SPOTIFY && std::string(st.title) == "Tema" && r.ms.playing && st.volume > 0.9f);
    const float full = lv->g.gain; x.quiet("escena", 0.25f, 300); r.run(0.2); CHECK(std::fabs(lv->g.gain / full - 0.25f) < 0.01f && (get().flags & VICE_MUSIC_QUIETED) && r.ms.playing);
    x.quiet("escena", 0, 300); r.run(2); CHECK(!r.ms.playing);                 // callada del todo: se pausa
    CHECK(wait_for([&] { return x.quiet_level() == 1; }, 1000)); r.run(1); CHECK(r.ms.playing); // y vuelve sola
    ask(VICE_MUSIC_PAUSE); r.run(1); CHECK(!r.ms.playing); ask(VICE_MUSIC_PAUSE); r.run(1); CHECK(!r.ms.playing);
    x.quiet("escena", 0, 50); r.run(1); wait_for([&] { return x.quiet_level() == 1; }, 1000); r.run(1); CHECK(!r.ms.playing); // la pausa del jugador manda
    ask(VICE_MUSIC_PLAY); r.run(1); CHECK(r.ms.playing);
    x.command("a", VICE_MUSIC_PAUSE, 0); x.command("a", VICE_MUSIC_PLAY, 0); r.run(1); CHECK(r.ms.playing && !r.ms.user_paused); // en el mismo fotograma: vale la última
    x.command("a", VICE_MUSIC_PLAY, 0); x.command("a", VICE_MUSIC_PAUSE, 0); r.run(1); CHECK(!r.ms.playing && r.ms.user_paused); ask(VICE_MUSIC_PLAY); r.run(1);
    r.ms.can_next = false; r.run(0.2); CHECK(ask(VICE_MUSIC_NEXT) == VICE_MUSIC_UNAVAILABLE); // anuncio
    r.app->set_conflict("otro"); st = get(); CHECK((st.flags & VICE_MUSIC_BLOCKED) && ask(VICE_MUSIC_SET_STATION, 1) == VICE_MUSIC_UNAVAILABLE); r.app->set_conflict("");
    std::this_thread::sleep_for(std::chrono::milliseconds(1600)); { vice_music_state_v1 v{}; v.size = sizeof v; x.state(&v); CHECK((v.flags & VICE_MUSIC_GAME_STOPPED) && v.age_ms >= 1500 && x.command("a", VICE_MUSIC_PAUSE, 0) == VICE_MUSIC_UNAVAILABLE); }
    r.app->config_for_tests().interop_share = false; x.open(false, true); r.run(0.3); CHECK(ask(VICE_MUSIC_SET_VOLUME, 0.7) == VICE_MUSIC_OK); x.open(true, true); r.run(0.3); // las órdenes no dependen de share
    // Muchos mods a la vez desde sus hilos.
    { std::vector<std::thread> ts; std::atomic<bool> stop{false}; std::atomic<int> bad{0};
      for (int k = 0; k < 4; ++k) ts.emplace_back([&, k] { const std::string me = "mod" + std::to_string(k);
          for (uint32_t i = 0; !stop; ++i) { vice_music_state_v1 v{}; v.size = sizeof v; if (x.state(&v) == VICE_MUSIC_OK && v.title[255]) ++bad; x.command(me.c_str(), i % 10, i % 2); x.quiet(me.c_str(), float(i % 3) / 2, i % 5); x.host_ui(me.c_str(), i % 4); std::this_thread::yield(); } });
      r.run(40); r.app->shutdown(); stop = true; for (auto& t2 : ts) t2.join(); CHECK(bad == 0); }
    CHECK(x.state(&st) == VICE_MUSIC_NOT_RUNNING);
}

static void test_links() {
    const std::string id = "37i9dQZF1DXcBWIGoYBM5M";
    for (const std::string& s : {"https://open.spotify.com/playlist/" + id, "  https://open.spotify.com/intl-es/playlist/" + id + "?si=abc\r\n", "spotify:playlist:" + id, "https://open.spotify.com/playlist/" + id + "#x"}) {
        const auto l = parse_link(s); CHECK(l && l->uri() == "spotify:playlist:" + id && std::string(l->what()) == "Playlist");
    }
    CHECK(parse_link("spotify:track:" + id)->kind == "track");
    for (const std::string& s : std::vector<std::string>{"", "spotify:", "http://open.spotify.com/playlist/" + id, "https://open.spotify.com.malo.es/playlist/" + id, "https://malo.es/https://open.spotify.com/playlist/" + id,
             "spotify:playlist:" + id + "x", "spotify:playlist:" + id.substr(1), "spotify:user:" + id, "spotify:playlist:../../../../windows/x", "file:///c:/x.exe", "https://open.spotify.com/intl-demasiado/playlist/" + id, "spotify:playlist:" + id + "\" & calc", std::string(5000, 'a')})
        CHECK(!parse_link(s));
    CHECK(search_uri("sol y mar & \"x\"") == "spotify:search:sol%20y%20mar%20%26%20%22x%22" && search_uri("ñ") == "spotify:search:%C3%B1");
    const auto d = tmp_dir("accesos");
    std::vector<Link> v{*parse_link("spotify:album:" + id), *parse_link("spotify:artist:" + id)};
    v[0].name = "Mi disco ñ"; v[1].name = "Grupo";
    CHECK(save_links(d / "a.txt", v));
    auto b = load_links(d / "a.txt"); CHECK(b.size() == 2 && b[0].name == "Mi disco ñ" && b[1].uri() == v[1].uri());
    std::ofstream(d / "b.txt", std::ios::binary) << "basura\nspotify:track:" << id << "\n\x00\xFFspotify\nspotify:track:" << id << " repetida\n" << std::string(9000, 'x');
    b = load_links(d / "b.txt"); CHECK(b.size() == 1 && b[0].name == "Canción");
    CHECK(load_links(d / "no.txt").empty());

    Rig r("app31", false);
    r.app.reset();
    std::string clip = "hola"; std::vector<std::string> opened; bool can = true; std::mutex mu;
    r.opt.clipboard = [&] { std::lock_guard l(mu); return clip; };
    r.opt.open_uri = [&](const std::string& u) { std::lock_guard l(mu); opened.push_back(u); return can; };
    const auto count = [&] { std::lock_guard l(mu); return opened.size(); };
    r.open(); r.app->config_for_tests().source = Source::Spotify; r.enter(1);
    r.run(0.2, Rig::menu()); r.tab(2); r.pick("Accesos");
    const auto toast = [&](const char* t) { return wait_for([&] { r.run(0.05); return r.app->view().hint.find(t) != std::string::npos || r.app->view().title.find(t) != std::string::npos; }); };
    r.pick("Añadir enlace copiado"); CHECK(toast("Copia antes"));
    { std::lock_guard l(mu); clip = "https://open.spotify.com/playlist/" + id + "?si=1"; }
    r.pick("Añadir enlace copiado"); CHECK(wait_for([&] { r.run(0.05); return static_cast<MusicHost&>(*r.app).links().size() == 1; }));
    r.pick("Añadir enlace copiado"); CHECK(toast("Ya está"));
    r.pick("Playlist 1"); CHECK(wait_for([&] { return count() == 1; }) && opened[0] == "spotify:playlist:" + id);
    r.select("Playlist 1"); r.key(Nav::Options); r.pick("Cambiar el nombre");
    CHECK(r.app->typing());
    CHECK(r.app->view().text == "Playlist 1");
    while (!r.app->view().text.empty()) r.key(Nav::Options);
    for (char ch : std::string("noche")) { Input i; i.typed = ch; r.run(0.05, i); }
    r.key(Nav::Accept); r.run(0.2);
    CHECK(static_cast<MusicHost&>(*r.app).links().size() == 1 && static_cast<MusicHost&>(*r.app).links()[0].name.find("Noche") != std::string::npos);
    CHECK(wait_for([&] { const auto f = load_links(r.dir / "spotify-accesos.txt"); return f.size() == 1 && f[0].name.find("Noche") != std::string::npos; }));
    { Input i; i.search = true; r.run(0.1, Rig::menu()); r.run(0.2, i); } CHECK(r.app->view().open && r.app->view().tab == 1); // tecla de búsqueda
    for (char ch : std::string("mar")) { Input i; i.typed = ch; r.run(0.05, i); }
    { std::lock_guard l(mu); can = false; }
    r.key(Nav::Accept);
    r.pick("Buscar en Spotify"); CHECK(wait_for([&] { return count() == 2; }) && opened[1] == "spotify:search:mar"); CHECK(toast("no encuentra"));
    r.tab(2); if (r.app->view().heading != "Accesos de Spotify") r.pick("Accesos");
    r.select(static_cast<MusicHost&>(*r.app).links()[0].name); r.key(Nav::Options); r.pick("Quitar"); r.run(0.2); CHECK(static_cast<MusicHost&>(*r.app).links().empty());
    r.app->shutdown();
}

static void test_shortcuts() {
    CHECK(parse_pad("LB+Right") == (Pad::LB | Pad::Right) && parse_pad(" lb + x ") == (Pad::LB | Pad::X) && parse_pad("none") == 0);
    for (const char* b : {"LB", "LB+", "LB+LB", "LB+Start", "+"}) CHECK(parse_pad(b) == -1); // un botón suelto ya hace algo en el juego
    for (int k : {0x60, 0x69, 0x6A, 0x6B, 0x6D, 0xB3, 0x70}) CHECK(parse_key(key_name(k)) == k);
    CHECK(pad_name(Pad::RB | Pad::Up) == "RB+Up" && pad_name(0) == "none");
    const uint32_t ch[] = {Pad::LB | Pad::Down, Pad::LB | Pad::RB | Pad::Down, 0};
    CHECK(pad_chord(Pad::LB | Pad::Down, Pad::Down, ch, 3) == 0 && pad_chord(Pad::LB | Pad::RB | Pad::Down, Pad::Down, ch, 3) == 1);
    CHECK(pad_chord(Pad::LB | Pad::Down, 0, ch, 3) == -1 && pad_chord(Pad::Down, Pad::Down, ch, 3) == -1); // mantenido no repite
    Config c; c.pad_play = Pad::RB | Pad::A; c.key_volume_up = 0x6B; c.spotify_volume = 0.4f; c.room_echo = false; c.spotify_world = false; c.rule(Moment::Engine) = Rule::Duck;
    const Config r = Config::parse(c.serialize());
    CHECK(r.serialize() == c.serialize() && r.pad_play == c.pad_play && r.key_volume_up == 0x6B && !r.room_echo && !r.spotify_world && r.rule(Moment::Engine) == Rule::Duck && std::fabs(r.spotify_volume - 0.4f) < 0.001f);
    CHECK(Config::parse("[input]\npad_next = LB\npad_play = tonterias\n").pad_next == Config{}.pad_next);
    CHECK(Config::parse("[radio]\nspotify_volume = 0\n").spotify_volume >= 0.05f);
}

static void test_echo() {
    Config cfg;
    const Listener l; const Vec3 car{3, 0, 0};
    const auto dry = exterior(cfg, {}, l, car), wet = exterior(cfg, {}, l, car, {}, false, true);
    CHECK(dry.echo == 0 && wet.echo > 0 && wet.gain == dry.gain);
    cfg.room_echo = false; CHECK(exterior(cfg, {}, l, car, {}, false, true).echo == 0);
    { auto w = underwater(headphones()); CHECK(w.cutoff_hz < 1000 && w.gain < 1); }
    Echo e; std::vector<float> b(960 * 2, 0.0f);
    e.add(b.data(), 960, 0); CHECK(e.resting());
    float peak = 0; double early = 0, late = 0;
    for (int i = 0; i < 500; ++i) { // cinco segundos: dos con música y el resto de cola
        for (int k = 0; k < 480; ++k) b[size_t(k * 2)] = b[size_t(k * 2 + 1)] = i < 200 ? 0.9f * float(std::sin((i * 480 + k) * 0.03)) : 0;
        e.add(b.data(), 480, i < 200 ? 1.0f : 0.0f);
        for (int k = 0; k < 960; ++k) { peak = std::max(peak, std::fabs(b[size_t(k)])); if (i >= 200 && i < 210) early += std::fabs(b[size_t(k)]); if (i >= 380 && i < 390) late += std::fabs(b[size_t(k)]); }
    }
    CHECK(peak <= 1 && early > 1 && late < early * 0.01 && e.resting()); // acaba en silencio y sin gastar
    b.assign(960, NAN); e.add(b.data(), 480, 1); b.assign(960, 0.1f); e.add(b.data(), 480, 1);
    CHECK(std::isfinite(b[500]));
}

// Una partida larga: horas de juego simuladas con todo cambiando a la vez.
static void test_long_run() {
    Rig r("app32", false);
    auto lv = std::make_shared<FakeLevel::State>();
    r.app.reset();
    r.app = std::make_unique<App>(r.dir, r.game, std::make_unique<FakeMedia>(r.ms, r.log, r.media_on), r.opt, std::make_unique<FakeLevel>(lv));
    r.ms.available = r.ms.running = true; r.ms.track = {"Tema", "Grupo"}; r.ms.duration = 100;
    uint32_t seed = 50; const auto rnd = [&](uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; };
    auto& c = r.app->config_for_tests();
    for (int i = 0; i < kMoments; ++i) c.rule(Moment(i)) = Rule(rnd(3));
    c.source = Source::Spotify; r.enter(1); r.run(0.2, Rig::toggle());
    bool bad = false;
    for (int step = 0; step < 12000; ++step) { // unas 2 h de partida
        switch (rnd(16)) {
        case 0: r.enter(1 + rnd(4)); break;
        case 1: r.leave(float(rnd(80)) - 40); break;
        case 2: r.game.s.worn = int(rnd(3)) - 1; break;
        case 3: r.game.s.ready = !r.game.s.ready; break;
        case 4: r.game.s.blocked = rnd(4) == 0; break;
        case 5: r.game.s.talking = rnd(2); r.game.s.calling = rnd(3) == 0; break;
        case 6: r.game.s.engine_off = rnd(2); r.game.s.combat = rnd(2); break;
        case 7: r.game.s.swimming = r.game.s.underwater = rnd(3) == 0; break;
        case 8: r.ms.available = rnd(5) != 0; if (!r.ms.available) r.ms.playing = false; break;
        case 9: lv->ready = rnd(4) != 0; break;
        case 10: r.game.s.character = rnd(2) ? 0xD058819F : 1; break;
        case 11: c.source = rnd(4) ? Source::Spotify : Source::Local; break;
        case 12: r.run(0.05, Rig::toggle()); break;
        case 13: { Input i; i.play = rnd(3) == 0; i.volume = int(rnd(3)) - 1; i.next = rnd(4) == 0; r.run(0.05, i); break; }
        default: r.game.s.source_pos.x = float(rnd(60)); break;
        }
        r.run(0.6);
        bad |= lv->held && !(lv->g.gain >= 0 && lv->g.gain <= 1 && std::fabs(lv->g.pan) <= 1);
        if (r.log.size() > 4000) r.log.clear();
    }
    CHECK(!bad);
    // Y al final todo vuelve a su sitio.
    r.game.s = {}; r.game.s.ready = true; r.game.s.game_radio_on = true; lv->ready = r.ms.available = true;
    r.enter(1); r.run(2);
    if (r.app->config().active) r.run(0.05, Rig::toggle());
    r.enter(1); r.run(6);
    CHECK(!r.app->config().active && !lv->held && r.game.s.game_radio_on);
    r.app->shutdown();
}

#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned __stdcall timeBeginPeriod(unsigned);
#endif
int main(int argc, char** argv) {
#ifdef _WIN32
    timeBeginPeriod(1); // solo las pruebas: sin esto, cada espera de 1 ms dura unos 15
#endif
    g_exe = argv[0];
    if (argc == 3 && std::string_view(argv[1]) == "--corte") { cut_child(argv[2]); return 9; }
    const fs::path fx = argc > 1 ? fs::path(argv[1]) : fs::path(__FILE__).parent_path() / "fixtures";
    const std::pair<const char*, std::function<void()>> all[] = {
        {"configuración", test_config}, {"texto", test_text}, {"etiquetas", test_tags}, {"lista", test_playlist},
        {"acústica", test_acoustics}, {"filtro", test_filter}, {"motor", test_engine}, {"formatos", [&] { test_formats(fx); }},
        {"app: radio", test_app_radio}, {"app: salir del coche", test_app_exit}, {"app: menú", test_app_menu},
        {"app: Spotify", test_app_spotify}, {"app: rueda", test_app_wheel},
        {"archivos dañados", [&] { test_damaged(fx); }}, {"listas", test_lists}, {"recuperación", test_recovery}, {"app: emisora de la rueda", test_app_carrier}, {"app: lista de emisoras", test_app_carrier_list}, {"app: elegirla en la rueda", test_app_wheel_choice}, {"app: radio de los auriculares", test_app_headphone_radio}, {"app: del coche a los auriculares", test_app_handover}, {"mando: toque y mantener", test_pad_quick}, {"controles con el menú abierto", test_controls}, {"app: salida de sonido", test_app_output}, {"coche: aislamiento", test_occlusion}, {"app: memoria por vehículo", test_app_cars}, {"spotify: órdenes con retraso", test_pilot_lag}, {"app: volver al coche", test_app_return},
        {"app: misiones y conflictos", test_app_missions}, {"app: páginas", test_app_pages},
        {"spotify: decisiones", test_pilot}, {"spotify: hilos", test_media_worker}, {"spotify: averías", test_media_errors},
        {"cortacircuitos", test_breaker_runs}, {"app: spotify y cargas", test_app_spotify_pauses},
        {"app: conflicto", test_app_conflict}, {"app: devolver la radio", test_app_restore},
        {"configuración 0.3.0", test_config_030}, {"auriculares", test_ears}, {"contexto", test_context}, {"app: auriculares", test_app_ears}, {"app: radio a pie", test_app_ears_radio},
        {"app: Spotify a pie", test_app_ears_spotify}, {"app: Vice Music", test_app_music}, {"carátulas", test_covers}, {"spotify: carátula", test_media_cover},
        {"biblioteca", test_library}, {"motor 0.4.0", test_engine_040}, {"app: situaciones", test_app_moments}, {"app: biblioteca y teclado", test_app_library},
        {"spotify: aleatorio, repetir y posición", test_media_extras},
        {"volumen: cuentas", test_level_math}, {"volumen: hilo", test_level_worker}, {"volumen: fallos de Windows", test_level_failures}, {"volumen: vuelta rechazada", test_level_restore}, {"app: Spotify en el mundo", test_app_spotify_world}, {"accesos de Spotify", test_links},
        {"otros mods", test_interop}, {"atajos", test_shortcuts}, {"eco", test_echo}, {"app: reproductor en el móvil nativo", test_native_player}, {"app: partida larga", test_long_run}};
    // Segundo argumento: parte del nombre de una prueba, o "2/6" para repartirlas en seis procesos.
    std::string only = argc > 2 ? argv[2] : "";
    size_t part = 0, parts = 1, at = 0;
    if (only.size() == 3 && only[1] == '/') { part = size_t(only[0] - '0'); parts = size_t(only[2] - '0'); g_part = "-" + std::to_string(part); only.clear(); }
    for (auto& [n, f] : all) {
        if (std::string(n).find(only) == std::string::npos || at++ % parts != part % parts) continue;
        const int before = failures;
        const auto t0 = std::chrono::steady_clock::now();
        f();
        std::printf("%s %s (%.1f s)\n", failures == before ? "[ok]   " : "[FALLO]", n, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        std::fflush(stdout);
    }
    std::printf("%d comprobaciones, %d fallos\n", checks, failures);
    return failures ? 1 : 0;
}
