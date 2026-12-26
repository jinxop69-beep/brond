#include "core/app.h"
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

struct FakeMedia : MediaControl {
    MediaStatus& s; std::vector<MediaCommand>& log; bool& enabled;
    FakeMedia(MediaStatus& a, std::vector<MediaCommand>& b, bool& c) : s(a), log(b), enabled(c) {}
    MediaStatus status() override { return s; }
    void send(MediaCommand c) override { log.push_back(c); if (c == MediaCommand::Play) s.playing = true; if (c == MediaCommand::Pause) s.playing = false; }
    void set_enabled(bool on) override { enabled = on; }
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
    open.door[0] = 1; open.open_windows = 2;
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
    void open(bool media = true) {
        app = std::make_unique<App>(dir, game, media ? std::make_unique<FakeMedia>(ms, log, media_on) : nullptr, false);
        wait_for([&] { return app->engine().status().has_track; });
    }
    void run(double seconds, Input in = {}) {
        for (double t = 0; t < seconds; t += 0.05) { app->tick(now += 0.05, in); in = {}; }
    }
    void key(Nav n) { Input i; i.nav = n; run(0.05, i); }
    void select(int row) { while (app->view().selected != row) key(Nav::Down); }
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
    CHECK(v.menu && v.rows.size() == 9 && r.game.holds > 0);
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
    r.ms = {true, false, {"Tema", "Grupo"}, 1, 100};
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
    r.ms.playing = true;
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

int main(int argc, char** argv) {
    const fs::path fx = argc > 1 ? fs::path(argv[1]) : fs::path(__FILE__).parent_path() / "fixtures";
    const std::pair<const char*, std::function<void()>> all[] = {
        {"configuración", test_config}, {"texto", test_text}, {"etiquetas", test_tags}, {"lista", test_playlist},
        {"acústica", test_acoustics}, {"filtro", test_filter}, {"motor", test_engine}, {"formatos", [&] { test_formats(fx); }},
        {"app: radio", test_app_radio}, {"app: salir del coche", test_app_exit}, {"app: menú", test_app_menu},
        {"app: Spotify", test_app_spotify}, {"app: rueda", test_app_wheel}};
    for (auto& [n, f] : all) {
        const int before = failures;
        f();
        std::printf("%s %s\n", failures == before ? "[ok]   " : "[FALLO]", n);
    }
    std::printf("%d comprobaciones, %d fallos\n", checks, failures);
    return failures ? 1 : 0;
}
