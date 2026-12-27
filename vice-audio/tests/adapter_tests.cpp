#include "fake_host.h"
#include "fake_radio.h"
#include "plugin/vise_adapter.h"
#include <functional>
#include <chrono>
#include <cmath>
#include <utility>
using namespace va;
static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("  FALLO %d  %s\n", __LINE__, #x); } } while (0)

static constexpr Demand kFoot{false, true, false}, kAll{true, true, true};
static int notices = 0;
static vise_status_t notice_result = VISE_OK;
static int32_t mission = 1;
static vise_status_t mission_status = VISE_OK;
static int32_t phone_open = 0;
static vise_status_t phone_status = VISE_OK;
static float phone_y = 0.445f;
static int phone_bad = 0, apps = 0;
static int32_t calling = 0, on_call = 0;
static vise_status_t call_status = VISE_OK;
static int call_asks = 0;
static uint32_t launched = 0, claim = 0;
static int add_refusals = 0, home_reads = 0;
static bool landed = false;
static bool in_tick = false;
#include "fake_phone.h"
static bool gameui(vise_gameui_api_v1& t) {
    t = {};
    t.size = sizeof t; t.version = VISE_GAMEUI_API_VERSION; t.available = 1;
    t.notice_show = [](void*, int32_t, const char*, const char* b, uint64_t, float, const char* const*, uint32_t, uint32_t* id) {
        ++notices; *id = 1;
        return std::strlen(b) <= 255 ? notice_result : VISE_ERR_INVALID_ARG;
    };
    t.mission_flag_get = [](void*, int32_t* o) { *o = mission; return mission_status; };
    t.phone_is_open = [](void*, int32_t* o) { *o = phone_open; return phone_status; };
    t.phone_screen_rect = [](void*, float* x, float* y, float* w, float* h) { *x = 0.775f; *y = phone_y; *w = 0.175f; *h = 0.485f; return VISE_OK; };
    t.picture_rgba = [](void*, const char*, uint32_t w, uint32_t h, const uint8_t* p, size_t n, uint64_t* k) {
        if (!in_tick || w != 128 || h != 128 || n != 128 * 128 * 4 || p[3] != 255) ++phone_bad;
        *k = 77; return VISE_OK;
    };
    t.phone_app_add = [](void*, const char*, const char*, uint64_t k, uint32_t* id) { if (!in_tick || k != 77) ++phone_bad; if (add_refusals) { --add_refusals; *id = 0; return VISE_ERR_UNAVAILABLE; } ++apps; *id = 501; return phone_open ? VISE_OK : VISE_ERR_UNAVAILABLE; };
    t.phone_app_remove = [](void*, uint32_t id) { if (!in_tick || id != 501) ++phone_bad; --apps; return VISE_OK; };
    t.phone_home_apps = [](void*, vise_gameui_phone_home_v1* h) {
        if (!in_tick) ++phone_bad;
        ++home_reads; *h = {}; h->count = 2; h->apps[0].id = 3; h->apps[1].id = landed ? 501 : 4; return VISE_OK;
    };
    t.phone_call_state = [](void*, vise_gameui_phone_call_info_t* i) { ++call_asks; if (i->size != sizeof *i) ++phone_bad; if (call_status != VISE_OK) { i->screen_registered = i->is_on_call = 1; return call_status; } i->screen_registered = uint32_t(calling); i->is_on_call = on_call; return VISE_OK; };
    t.phone_app_poll = [](void*, uint32_t, uint32_t* o) { *o = std::exchange(launched, 0u); return VISE_OK; };
    t.phone_overlay_set = [](void*, uint32_t token, int32_t on, const char*) { if (!token) ++phone_bad; claim = on ? token : 0; return VISE_OK; };
    t.text_key = [](void*, const char*, uint32_t* h) { *h = 1234; return VISE_OK; };
    t.radio_station_add = [](void*, const char*, uint64_t, uint32_t* id) { *id = 9; return VISE_OK; };
    return true;
}

static bool native_ui(vise_gameui_api_v1& t) { gameui(t); fake_phone_table(t); return true; }

static void test_native_phone() {
    struct Rig {
        FakePhone p; FakeWorld q; ViseAdapter o; double u = 1; GameState s;
        explicit Rig(std::function<bool(vise_gameui_api_v1&)> ui = native_ui) : o(&q.api, ui, {}) { fp = &p; }
        void start() { o.phone_icon(true); o.phone_native(true); o.phone_words({{"Siguiente", "Cambiar", "Suena: A"}}); run(1); }
        GameState& tick(double d = 0.02) { in_tick = true; s = o.poll(u += d, {}, kFoot); in_tick = false; return s; }
        void run(double secs) { bool launched = false; for (double t = 0; t < secs; t += 0.02) launched = tick().app_launch || launched; s.app_launch = launched; }
        void open() { p.open = true; ++p.fills; run(0.3); }
        void enter() { p.focus_clone(); tick(); p.press_tile(); run(0.4); }
    };
    { // el camino entero, con tres filas
        Rig r; r.start();
        CHECK(r.p.clone_of == FakePhone::kStock && r.s.native.rows == 3 && !r.s.native.up && r.p.clean());
        r.open(); CHECK(r.p.clean()); r.run(4); CHECK(r.s.tile == Tile::Shown);
        // Ajustes desde su propio icono: la del juego.
        r.p.focus_stock(); r.tick(); r.p.press_tile(); r.run(1);
        CHECK(r.p.line[0] == "Fondo" && r.p.line[1] == "Tono" && r.p.third().empty() && r.p.clean() && !r.s.native.up);
        r.p.press("WALLPAPER"); CHECK(r.p.stock_actions == 1);
        // Desde el nuestro.
        r.p.screen = false; r.enter();
        CHECK(!r.s.app_launch && r.s.native.up && r.s.native.live && r.p.line[0] == "Siguiente" && r.p.line[1] == "Cambiar" && r.p.third() == "Suena: A" && r.p.rows == 2);
        const int w = r.p.writes; r.run(2); CHECK(r.p.writes == w); // sin cambios no se escribe nada
        r.o.phone_words({{"Siguiente", "Cambiar", "Suena: B"}}); r.run(0.2); CHECK(r.p.third() == "Suena: B" && r.p.writes == w + 1);
        for (const char* k : {"WALLPAPER", "RINGTONE", "PLUGIN_SCANNER", "PLUGIN_CLONER"}) r.p.press(k);
        r.p.press("RINGTONE"); CHECK(r.p.stock_actions == 1);
        r.tick(); CHECK((r.s.native.pressed == std::array<int, 3>{1, 2, 1})); r.tick(); CHECK((r.s.native.pressed == std::array<int, 3>{}));
        // El menú completo encima no la suelta; el juego reconstruye la pantalla: se vuelve a poner la fila.
        r.o.phone_claim(true); r.run(0.5); CHECK(r.p.overlay == r.p.tile && r.s.native.up); r.o.phone_claim(false); r.run(0.2); CHECK(r.s.native.up);
        r.p.build(); r.run(0.3); CHECK(r.p.third() == "Suena: B");
        // Mover el foco, guardar el móvil, apagarlo o descargar el complemento: todo vuelve a su sitio.
        r.p.focus_stock(); r.tick(); CHECK(r.p.clean() && !r.s.native.up); r.p.build(); CHECK(r.p.line[0] == "Fondo");
        r.enter(); CHECK(r.s.native.up); r.p.open = r.p.screen = false; r.tick(); CHECK(r.p.clean());
        r.open(); r.enter(); CHECK(r.s.native.up); in_tick = true; r.o.phone_native(false); in_tick = false; CHECK(r.p.clean() && !r.p.tile);
        r.run(4); CHECK(r.p.tile && !r.p.clone_of && !r.s.native.rows); // el icono de siempre
        r.o.phone_native(true); r.run(4); CHECK(r.p.clone_of && r.s.native.rows == 3 && !r.s.native.refused);
        r.p.screen = false; r.enter(); CHECK(r.s.native.up);
        r.p.field = 0; r.p.screen = false; r.o.phone_let_go(); CHECK(r.p.clean() && !r.p.tile); // fuera del fotograma, como al cerrar
    }
    { // el juego deja de contestar con la pantalla puesta: se devuelve igual
        Rig r; r.start(); r.open(); r.enter(); CHECK(r.s.native.up);
        r.q.fail_status = VISE_ERR_UNAVAILABLE; r.p.open = false; r.tick(); CHECK(r.p.clean());
    }
    { // el juego no confirma la tercera fila: dos, y ninguna escritura en vivo
        Rig r; r.p.title.erase(FakePhone::kPlugin); r.start(); r.open(); r.enter();
        CHECK(r.s.native.rows == 2 && r.s.native.up && !r.s.native.live && r.p.watches.empty() && !r.p.writes && r.p.line[1] == "Cambiar");
        r.p.focus_stock(); r.tick(); CHECK(r.p.clean());
    }
    { // el texto existe, pero la fila no aparece: avisa y la próxima vez usa dos
        Rig r; r.p.bind = false; r.start(); r.open(); r.enter(); CHECK(r.s.native.rows == 3 && !r.s.native.live);
        r.run(4); CHECK(r.q.log.find("no respondio") != std::string::npos && r.s.native.rows == 3);
        r.p.focus_stock(); r.tick(); CHECK(r.p.clean()); r.p.focus_clone(); r.run(0.2); CHECK(r.s.native.rows == 2 && r.s.native.up);
    }
    { // sin el texto documentado, sin lector de pulsaciones, con Ajustes ocupada o con un VISE anterior: icono normal y nada tocado
        for (int k = 0; k < 5; ++k) {
            Rig r(k == 4 ? std::function<bool(vise_gameui_api_v1&)>([](vise_gameui_api_v1& t) { native_ui(t); t.size = uint32_t(offsetof(vise_gameui_api_v1, phone_select_watch)); return true; }) : native_ui);
            if (k == 0) r.p.title.erase(FakePhone::kWall);
            if (k == 1) r.p.title.erase(FakePhone::kTone);
            if (k == 2) r.p.select_status = VISE_ERR_NOT_SUPPORTED;
            if (k == 3) r.p.clone_status = VISE_ERR_ALREADY_REGISTERED;
            r.start(); r.run(4);
            CHECK(r.p.tile && !r.p.clone_of && !r.s.native.rows && r.s.native.refused && r.p.clean() && r.q.log.find("Movil nativo no disponible") != std::string::npos);
            r.open(); r.p.focus_clone(); r.tick(); r.p.launch = r.p.tile; r.run(0.4); CHECK(r.s.app_launch && r.p.clean());
        }
    }
    { // todavía no está listo: lo reintenta y acaba poniéndolo
        Rig r; r.p.text_status = VISE_ERR_UNAVAILABLE; r.start(); CHECK(!r.p.tile && !r.s.native.refused);
        r.p.text_status = VISE_OK; r.run(4); CHECK(r.p.clone_of && r.s.native.rows == 3);
        // y si falla al prepararla, se abre el menú completo y no queda nada a medias
        r.open(); r.p.text_status = VISE_ERR_OUT_OF_MEMORY; r.p.focus_clone(); r.run(0.2); CHECK(!r.s.native.up && r.p.clean());
        r.p.press_tile(); r.run(0.4); CHECK(r.s.app_launch && r.p.clean() && r.p.line[0] == "Fondo");
        r.p.text_status = VISE_OK; r.run(40); CHECK(r.s.native.up);
    }
    { // el icono no llega a la pantalla: solo cuenta después de guardar y sacar el móvil
        Rig r; r.p.lands = false; r.p.open = true; r.start(); r.run(30); CHECK(r.p.clone_of && !r.s.native.refused);
        ++r.p.fills; r.run(30); CHECK(!r.p.clone_of && r.p.tile && r.s.native.refused);
    }
    { // las filas no se dejan forzar: sin tercera fila
        Rig r; r.start(); r.p.rows_status = VISE_ERR_NOT_SUPPORTED; r.open(); r.p.focus_clone(); r.run(3); CHECK(r.s.native.up && r.s.native.rows == 2);
        r.p.focus_stock(); r.tick(); CHECK(r.p.clean());
    }
    fp = nullptr;
}


static void test_own_station() {
    using S = OwnStation::State;
    { // se añade al final, con su nombre y su icono, y no falta ninguna de las otras
        FakeRadio r;
        auto o = r.station();
        const auto old = r.names;
        CHECK(o.poll(1, 0, 0) == S::Waiting && r.writes == 0); // sin nombre registrado, nada
        CHECK(o.poll(2, kMine, 77) == S::Added && o.station() == kMine && r.built == 1);
        CHECK(r.get<uint32_t>(0x840) == 142 && r.get<uint32_t>(0x964) == 22 && r.get<uint8_t>(0x978) == 1 && r.key(141) == kMine && r.order(141) == 142000);
        for (uint32_t i = 0; i < 141; ++i) CHECK(r.key(i) == (i == 3 ? 0x52D5C2C4 : i == 20 ? 0x8AA15692 : 0xE000 + i));
        const uint8_t* l = r.get<uint8_t*>(8);
        CHECK(l != r.names.data() && r.names == old && !std::memcmp(l, old.data(), old.size()) && r.get<uint16_t>(0x10) == 23 && r.get<uint16_t>(0x12) >= 23); // la tabla del juego queda intacta
        uint32_t a[2]; uint64_t icon; std::memcpy(a, l + 22 * 0x18, 8); std::memcpy(&icon, l + 22 * 0x18 + 8, 8);
        CHECK(a[0] == kMine && a[1] == kMine && icon == 77);
        const uint8_t* m; std::memcpy(&m, r.get<uint8_t*>(0x40 + 141 * 8) + 0x360, 8);
        uint32_t ref; std::memcpy(&ref, m + 0x14, 4); CHECK(ref == 0xFFFFFFFF); // nada que emitir
        std::memcpy(&ref, m + 0x34, 4); CHECK(ref == 0xFFFFFFFF);
        r.sort(true);
        for (double t = 3; t < 60; t += 0.1) o.poll(t, kMine, 77);
        CHECK(o.state() == S::Added && r.said("puesto 22 de 142, 23 visibles, nombre si, orden hecho") && r.built == 1 && r.log.size() <= 3);
        r.set(8, r.names.data()); r.set(0x10, uint16_t(22)); r.set(0x12, uint16_t(22)); // el juego vuelve a leer su tabla de nombres
        for (double t = 60; t < 90; t += 0.1) o.poll(t, kMine, 77);
        CHECK(r.get<uint16_t>(0x10) == 23 && r.built == 1 && o.state() == S::Added);
        auto again = r.station(); // recarga del complemento: se reconoce, no se duplica
        CHECK(again.poll(100, kMine, 77) == S::Added && r.built == 1 && r.get<uint32_t>(0x840) == 142 && r.said("ya estaba en la rueda"));
    }
    { // el juego la cuenta, pero no la enseña: se quita y se dice
        FakeRadio r; auto o = r.station();
        CHECK(o.poll(1, kMine, 0) == S::Added);
        const uint8_t* l = r.get<uint8_t*>(8); uint64_t icon; std::memcpy(&icon, l + 22 * 0x18 + 8, 8); CHECK(icon == 0x1003); // sin icono propio, prestado
        r.sort(false);
        for (double t = 1; t < 30; t += 0.1) o.poll(t, kMine, 0);
        CHECK(o.state() == S::Failed && o.station() == 0 && r.get<uint32_t>(0x840) == 141 && r.get<uint16_t>(0x10) == 22 && r.said("no la pone entre las visibles"));
    }
    { // lo que no tiene la forma esperada no se toca
        const auto tries = [](FakeRadio& r, S want) {
            const std::vector<uint8_t> before(r.manager, r.manager + sizeof r.manager);
            auto o = r.station();
            for (double t = 1; t < 10; t += 0.5) o.poll(t, kMine, 1);
            CHECK(o.state() == want && r.built == 0 && r.writes == 0 && !std::memcmp(before.data(), r.manager, before.size()) && r.log.size() == 1);
        };
        { FakeRadio r; r.slot = nullptr; tries(r, S::Waiting); }
        { FakeRadio r; r.readable = false; tries(r, S::Failed); }
        { FakeRadio r; r.set(0x840, uint32_t(0)); tries(r, S::Waiting); }
        { FakeRadio r; r.set(0x840, uint32_t(9999)); tries(r, S::Failed); }
        { FakeRadio r; r.set(0x964, uint32_t(200)); tries(r, S::Failed); }
        { FakeRadio r; r.set(0x10, uint16_t(0)); tries(r, S::Waiting); }
        { FakeRadio r; r.set(0x40 + 5 * 8, static_cast<uint8_t*>(nullptr)); tries(r, S::Waiting); }
        { FakeRadio r; uint8_t* m; std::memcpy(&m, r.get<uint8_t*>(0x40 + 3 * 8) + 0x360, 8); m[0] = 0x11; tries(r, S::Failed); }
        { FakeRadio r; uint8_t* m; std::memcpy(&m, r.get<uint8_t*>(0x40 + 3 * 8) + 0x360, 8); m[8] = 1; tries(r, S::Failed); }
        FakeRadio r; r.build_ok = false; auto o = r.station();
        CHECK(o.poll(1, kMine, 1) == S::Failed && r.get<uint32_t>(0x840) == 141 && r.get<uint8_t*>(8) == r.names.data());
    }
    { // patrones
        std::vector<uint8_t> b(5000, 0x48);
        const uint8_t m[] = {0x48, 0x8B, 0x05, 1, 2, 3, 4, 0x8B, 0x80, 0x64, 0x09, 0, 0, 0xC3};
        std::memcpy(&b[100], m, sizeof m); std::memcpy(&b[5000 - sizeof m], m, sizeof m);
        std::vector<size_t> at; find_bytes(b.data(), b.size(), kManagerPattern, 1000, at);
        CHECK((at == std::vector<size_t>{1100, 6000 - sizeof m}));
        at.clear(); find_bytes(b.data(), 5, kBuildPattern, 0, at); find_bytes(b.data(), b.size(), kBuildPattern, 0, at); CHECK(at.empty());
    }
}

// VISE pone la suya en el sitio de WKTT con un identificador que no dice cuál es.
static void test_replaced_station() {
    namespace n = vise::natives;
    static FakeWorld* world; static bool keeps_name;
    for (bool keep : {false, true}) {
        FakeWorld q; world = &q; keeps_name = keep;
        ViseAdapter o(&q.api, [](vise_gameui_api_v1& t) { gameui(t); t.radio_station_add = [](void*, const char*, uint64_t, uint32_t* id) { *id = 1; if (!keeps_name) world->wheel[2] = 0x4C415251; return VISE_OK; }; return true; }, {});
        double u = 1; Demand d = kFoot;
        CHECK(o.replace_station(u) == 0);
        o.poll(u += 0.2, {}, d);
        CHECK(o.replace_station(u) == 1 && o.replace_station(u) == 1);
        const uint32_t mine = keep ? 0x8AA15692 : 0x4C415251;
        q.station = 0xA1; CHECK(o.poll(u += 0.2, {}, d).wheel == Wheel::NotTuned);
        q.station = mine; auto z = o.poll(u += 0.2, {}, d); CHECK(z.wheel == Wheel::Tuned && z.dial == mine);
        q.in_vehicle = false; z = o.poll(u += 0.2, {}, d); CHECK(z.wheel == Wheel::Tuned); // también a pie
    }
}

int main() {
    test_native_phone();
    FakeWorld w;
    std::string b;
    using C = ViseAdapter::Compat;
    CHECK(ViseAdapter::check(&w.api, b) == C::Ok);
    w.build = "1.0.3.0"; CHECK(ViseAdapter::check(&w.api, b) == C::UnknownBuild); w.build = "1.0.2.1";
    w.natives = false; CHECK(ViseAdapter::check(&w.api, b) == C::NoNatives); w.natives = true;
    w.api.abi_minor = 1; CHECK(ViseAdapter::check(&w.api, b) == C::BadAbi);
    w.api.abi_minor = 2; w.api.size = 64; CHECK(ViseAdapter::check(&w.api, b) == C::BadAbi);
    w.api.size = sizeof w.api;
    CHECK(!ViseAdapter::host_usable(nullptr));

    ViseAdapter a(&w.api, gameui, {});
    double t = 1;
    auto s = a.poll(t, {}, kFoot);
    CHECK(s.ready && s.in_vehicle && s.vehicle.lo == 200 && s.vehicle.hi == 7 && s.game_radio_on && s.wheel == Wheel::Unavailable);
    CHECK(s.mission == 1 && s.station == 0x8AA15692 && !s.scripted_radio);
    a.set_game_radio(false);
    s = a.poll(t += 0.01, {}, kFoot);
    CHECK(!s.game_radio_on);
    w.in_vehicle = false; w.car[0] = 3; w.car[1] = 4; w.car[2] = 5; w.yaw = 1.25f; w.door_fl = 0.5f;
    s = a.poll(t += 0.2, {200, 7}, kAll);
    CHECK(!s.in_vehicle && s.source_ok && s.source_pos.x == 3 && s.source_pos.y == 4 && s.source_pos.z == 5 && s.listener.yaw == 1.25f && s.listener.pos.z == 1);
    CHECK(s.cabin.door[0] == 0.5f && !s.cabin.window[0] && s.source_forward.y == 1 && !s.cabin.open_body && s.cabin.roof == 0);
    w.dead = true; CHECK(!a.poll(t += 0.2, {200, 7}, kAll).source_ok); w.dead = false;
    w.exists = false; CHECK(!a.poll(t += 0.2, {200, 7}, kAll).source_ok); w.exists = true;
    { // qué se retiene, por su nombre
        const auto j = [](std::string_view s) { uint32_t h = 0; for (char ch : s) { h += uint8_t(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch); h += h << 10; h ^= h >> 6; } h += h << 3; h ^= h >> 11; return h + (h << 15); };
        const auto held = [&](std::string_view s) { return w.locked.count(j(s)) != 0; };
        const auto free_to_move = [&] {
            for (auto s : {"INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_LOOK_LR", "INPUT_LOOK_UD", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_VEH_MOVE_LR", "INPUT_VEH_MOVE_UD",
                           "INPUT_VEH_MOVE_LEFT_ONLY", "INPUT_VEH_MOVE_RIGHT_ONLY", "INPUT_LOOK_BEHIND", "INPUT_AIM", "INPUT_VEH_HORN", "INPUT_NEXT_CAMERA", "INPUT_FRONTEND_PAUSE"}) if (held(s)) { std::printf("  retenido: %s\n", s); return false; }
            return true;
        };
        const auto no_shots = [&] { // todas las acciones de disparo y golpe que el menú oficial de VISE conoce
            for (auto s : {"INPUT_ATTACK", "INPUT_ATTACK2", "INPUT_VEH_ATTACK", "INPUT_VEH_ATTACK2", "INPUT_VEH_PASSENGER_ATTACK", "INPUT_MELEE_ATTACK", "INPUT_MELEE_ATTACK_LIGHT",
                           "INPUT_MELEE_ATTACK_HEAVY", "INPUT_MELEE_ATTACK_ALTERNATE"}) if (!held(s)) { std::printf("  dispara: %s\n", s); return false; }
            return true;
        };
        for (bool pad : {false, true}) for (bool typing : {false, true}) {
            w.locked.clear(); a.hold_menu_controls(pad, typing); CHECK(no_shots() && !held("INPUT_LOOK_LR") && !held("INPUT_LOOK_UD") && !held("INPUT_FRONTEND_PAUSE"));
            if (!typing) CHECK(free_to_move());
            if (pad) CHECK(held("INPUT_VEH_AIM") && held("INPUT_SELECT_NEXT_WEAPON") && held("INPUT_SPECIAL_ABILITY") && held("INPUT_VEH_SELECT_NEXT_WEAPON"));
        }
        w.locked.clear(); a.hold_gesture_controls(); CHECK(no_shots());
        w.locked.clear(); a.hold_menu_controls(false, false);
        CHECK(free_to_move() && held("INPUT_FRONTEND_ACCEPT") && held("INPUT_PHONE") && !held("INPUT_SPRINT") && !held("INPUT_JUMP") && !held("INPUT_VEH_HANDBRAKE") && !held("INPUT_VEH_EXIT"));
        w.locked.clear(); a.hold_menu_controls(true, false);
        CHECK(free_to_move() && held("INPUT_SPRINT") && held("INPUT_VEH_EXIT") && held("INPUT_ENTER") && held("INPUT_SELECT_WEAPON"));
        w.locked.clear(); a.hold_menu_controls(false, true); CHECK(held("INPUT_MOVE_UD") && held("INPUT_VEH_ACCELERATE") && !held("INPUT_LOOK_LR"));
        w.locked.clear(); a.hold_gesture_controls(); CHECK(free_to_move() && w.locked.size() == 13);
    }
    CHECK(a.notice("Vice Audio", std::string(600, 'x')) && notices == 1);
    notice_result = VISE_ERR_NOT_SUPPORTED;
    CHECK(!a.notice("a", "b") && !a.notice("a", "b") && notices == 2); // no insiste enseguida
    CHECK(w.bad == 0);

    // Sin las consultas prescindibles el mod sigue funcionando y deja de insistir.
    {
        FakeWorld q; q.no_optional = true;
        mission_status = VISE_ERR_NOT_SUPPORTED;
        ViseAdapter o(&q.api, gameui, {});
        double u = 1;
        for (int i = 0; i < 100; ++i) CHECK(o.poll(u += 0.1, {}, kFoot).ready);
        CHECK(o.poll(u += 0.1, {}, kFoot).mission == -1);
        CHECK(q.calls[vise::natives::AUDIO::_GET_PLAYER_RADIO_STATION_HASH] <= 4 && q.bad == 0);
        q.in_vehicle = false;
        CHECK(o.poll(u += 0.2, {200, 7}, kAll).source_ok);
        mission_status = VISE_OK;
    }

    // Cambio de personaje y carga bloquean; una consulta atascada no deja el mod mudo para siempre.
    CHECK(!a.poll(t += 0.2, {}, kFoot).blocked);
    w.switching = true; CHECK(a.poll(t += 0.2, {}, kFoot).blocked); w.switching = false;
    CHECK(!a.poll(t += 0.2, {}, kFoot).blocked);
    w.loading = true; CHECK(a.poll(t += 0.2, {}, kFoot).blocked && a.poll(t += 60, {}, kFoot).blocked);
    CHECK(!a.poll(t += 61, {}, kFoot).blocked);
    w.loading = false; a.poll(t += 0.2, {}, kFoot);
    w.loading = true; CHECK(a.poll(t += 0.2, {}, kFoot).blocked); w.loading = false;
    a.poll(t += 0.2, {}, kFoot);

    // A pie: radio de los auriculares, bicicleta, natación y actividad.
    {
        FakeWorld q;
        ViseAdapter o(&q.api, gameui, {});
        double u = 1;
        q.in_vehicle = false;
        auto z = o.poll(u += 0.2, {}, {});
        CHECK(z.ready && !z.game_radio_on && !z.station && q.calls[vise::natives::AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON] == 0); // si no hace falta, no se pregunta
        CHECK(q.calls[vise::natives::INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED] == 0 && z.worn == -1);
        z = o.poll(u += 0.2, {}, kFoot);
        CHECK(z.game_radio_on && z.station == 0x8AA15692 && z.character == kJason && !z.activity);
        q.station_known = false; z = o.poll(u += 0.2, {}, kFoot);
        CHECK(z.station == 0x8AA15692); // a pie puede responder 0 estando encendida
        q.in_vehicle = true; q.veh_radio = false; z = o.poll(u += 0.2, {}, kFoot);
        CHECK(!z.in_vehicle && z.ready);
        q.in_vehicle = false; q.swimming = q.scenario = true; q.character = 0xD058819F; z = o.poll(u += 0.2, {}, kFoot);
        CHECK(z.swimming && !z.underwater && z.activity && z.character == kLucia);
        q.under = true; q.swimming = false; z = o.poll(u += 0.2, {}, kFoot); CHECK(z.swimming && z.underwater); q.under = false; q.swimming = true;
        { FakeWorld e; ViseAdapter v(&e.api, gameui, {}); Demand en = kFoot; e.engine = false; double y = 1; CHECK(!v.poll(y, {}, en).engine_off); // sin pedirlo no se consulta
          en.engine = true; CHECK(v.poll(y += 0.2, {}, en).engine_off); e.engine = true; CHECK(!v.poll(y += 0.2, {}, en).engine_off && e.bad == 0); }
        q.switching = true; CHECK(o.poll(u += 0.2, {}, kFoot).why == Block::Switch);
        q.switching = false; q.loading = true; CHECK(o.poll(u += 0.2, {}, kFoot).why == Block::Loading);
        CHECK(q.bad == 0);
    }

    // Vestuario: cada personaje el suyo, por partes y sin tocar nada.
    {
        FakeWorld q;
        ViseAdapter o(&q.api, gameui, {});
        double u = 1;
        q.in_vehicle = q.radio_on = false;
        constexpr Demand look{false, true, true};
        const uint64_t child = vise::natives::INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD;
        auto run = [&](double s) { GameState z; for (double e = u + s; u < e;) { q.calls.clear(); z = o.poll(u += 0.01, {}, look); CHECK(q.calls[child] <= Wardrobe::kBudget); } return z; };
        CHECK(run(1).worn == -1);          // sin inventario todavía
        q.dress();
        CHECK(run(4).worn == 0);           // Jason tiene unos, pero no los lleva
        q.worn(0x2B6BA4B2, true);  CHECK(run(0.7).worn == 1);
        q.worn(0x2B6BA4B2, false); CHECK(run(0.7).worn == 0);
        q.character = 0xD058819F;  CHECK(run(2).worn == 1);
        q.worn(0x9BDFDDF5, false); CHECK(run(0.7).worn == 0);
        q.items.push_back({0xEB352E99, 0, 4, true}); CHECK(run(2.5).worn == 1); // recién comprados
        q.calls.clear(); run(0.01);
        for (int i = 0; i < 100; ++i) o.poll(u += 0.01, {}, look);
        CHECK(q.calls[child] == 0);        // en reposo no lo recorre
        q.items.resize(5); CHECK(run(3).worn == -1); // sin saber de quién es cada uno, no adivina
        q.items.clear(); CHECK(run(70).worn == -1);
        CHECK(q.bad == 0);
        FakeWorld w2; w2.no_optional = true; w2.in_vehicle = false; w2.dress();
        ViseAdapter p(&w2.api, gameui, {});
        for (int i = 0; i < 2000; ++i) CHECK(p.poll(u += 0.05, {}, look).worn == -1);
        CHECK(w2.calls[vise::natives::INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED] <= 9 && w2.bad == 0);
    }

    // Móvil: sin icono, VISE no escribe nada; con icono, todo ocurre dentro del fotograma.
    {
        FakeWorld q;
        ViseAdapter o(&q.api, gameui, {});
        double u = 1;
        auto poll = [&] { in_tick = true; auto z = o.poll(u += 0.2, {}, kFoot); in_tick = false; return z; };
        CHECK(!poll().phone_open);
        phone_open = 1;
        auto z = poll();
        CHECK(z.phone_ui && z.phone_open && z.phone_rect[0] == 0.775f && z.phone_rect[3] == 0.485f && apps == 0);
        phone_y = NAN; CHECK(!poll().phone_open); phone_y = 0.445f;
        phone_status = VISE_ERR_UNAVAILABLE; z = poll(); CHECK(!z.phone_ui && !z.phone_open); phone_status = VISE_OK; CHECK(poll().phone_ui); // VISE #535
        o.phone_claim(true); CHECK(claim != 0); o.phone_claim(false); CHECK(claim == 0);
        o.phone_icon(true); CHECK(apps == 0); poll(); poll(); CHECK(apps == 1);
        launched = 501; CHECK(poll().app_launch && !o.poll(u += 0.01, {}, kFoot).app_launch && !poll().app_launch);
        o.phone_claim(true); CHECK(claim == 501); o.phone_claim(false);
        o.phone_icon(false); poll(); poll(); CHECK(apps == 0 && phone_bad == 0);
        ViseAdapter old(&q.api, [](vise_gameui_api_v1& t) { gameui(t); t.size = uint32_t(offsetof(vise_gameui_api_v1, phone_is_open)); return true; }, {});
        old.phone_icon(true);
        CHECK(!old.poll(u += 0.2, {}, kFoot).phone_open && apps == 0 && !old.poll(u += 0.2, {}, kFoot).phone_ui); // VISE anterior
        phone_open = 0;
    }

    // Icono: insiste si VISE no está listo, comprueba que se ve y no mira más de la cuenta.
    {
        FakeWorld q;
        double u = 1;
        auto poll = [&](ViseAdapter& o) { in_tick = true; auto z = o.poll(u += 0.2, {}, kFoot); in_tick = false; return z; };
        apps = 0; phone_open = 0; add_refusals = 2;
        ViseAdapter o(&q.api, gameui, {});
        o.phone_icon(true);
        CHECK(poll(o).tile == Tile::None && apps == 0);
        for (int i = 0; i < 40; ++i) poll(o);
        CHECK(apps == 1 && poll(o).tile == Tile::Asked && home_reads == 0); // con el móvil cerrado no lee la pantalla
        phone_open = 1; for (int i = 0; i < 20; ++i) poll(o);
        CHECK(poll(o).tile == Tile::Asked && home_reads > 0);
        landed = true; for (int i = 0; i < 6; ++i) poll(o);
        CHECK(poll(o).tile == Tile::Shown && q.log.find("Icono visible") != std::string::npos);
        const int seen = home_reads; for (int i = 0; i < 50; ++i) poll(o); CHECK(home_reads == seen && apps == 1);
        o.phone_icon(false); CHECK(poll(o).tile == Tile::None && apps == 0);
        landed = false; o.phone_icon(true); for (int i = 0; i < 200; ++i) poll(o);
        CHECK(home_reads == seen + 10 && poll(o).tile == Tile::Asked && apps == 1);
        o.phone_icon(false); poll(o); add_refusals = 99; o.phone_icon(true);
        for (int i = 0; i < 200; ++i) poll(o);
        CHECK(add_refusals == 94 && poll(o).tile == Tile::Refused && apps == 0); // cinco intentos y deja de insistir
        add_refusals = 0; for (int i = 0; i < 200; ++i) poll(o); CHECK(poll(o).tile != Tile::Refused && apps == 1); o.phone_icon(false); poll(o); add_refusals = 0;
        add_refusals = 0; o.phone_icon(false); poll(o); o.phone_icon(true); CHECK(poll(o).tile == Tile::Asked); // apagar y encender reintenta
        o.phone_icon(false); poll(o); CHECK(phone_bad == 0);
        phone_open = 0; apps = 0;
    }

    // Lista de emisoras del juego, y una propia que ponga otro (una VISE futura): se reconoce por su nombre.
    {
        FakeWorld q;
        namespace n = vise::natives;
        double u = 1;
        Demand d = kFoot;
        ViseAdapter o(&q.api, gameui, {});
        o.also_ours(1234); // la que añade el propio mod
        o.poll(u += 0.2, {}, d); CHECK(o.stations().empty() && !q.calls[n::AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS]);
        d.stations = true;
        auto z = o.poll(u += 0.2, {}, d);
        CHECK((o.stations() == std::vector<uint32_t>{0xA1, 0xA2, 0x8AA15692}) && z.wheel == Wheel::NotTuned);
        for (int i = 0; i < 100; ++i) o.poll(u += 0.2, {}, d);
        CHECK(q.calls[n::AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS] == 1);
        q.wheel = {0xA1, 0x077E9145, 0, 0xA1, 1234, 0xA3}; // apagada, vacía, repetida y la propia
        for (int i = 0; i < 60; ++i) z = o.poll(u += 0.2, {}, d);
        CHECK((o.stations() == std::vector<uint32_t>{0xA1, 0xA3}) && z.wheel == Wheel::NotTuned);
        q.station = 1234; CHECK(o.poll(u += 0.2, {}, d).wheel == Wheel::Tuned);
        q.wheel.clear(); for (int i = 0; i < 200; ++i) o.poll(u += 0.2, {}, d);
        CHECK(o.stations().size() == 2 && q.bad == 0); // si deja de contestar, vale la última
        FakeWorld w4; w4.no_optional = true;
        ViseAdapter p(&w4.api, gameui, {});
        for (int i = 0; i < 200; ++i) CHECK(p.poll(u += 0.2, {}, d).ready);
        CHECK(p.stations().empty() && w4.calls[n::AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS] <= 8);
    }

    // Conversaciones, combate, llamadas e interiores: solo se preguntan si sirven para algo.
    {
        FakeWorld q;
        ViseAdapter o(&q.api, gameui, {});
        double u = 1;
        namespace n = vise::natives;
        Demand d = kFoot;
        q.talking = q.combat = true; calling = 1;
        auto z = o.poll(u += 0.2, {}, d);
        CHECK(!z.talking && !z.combat && !z.calling && !q.calls[n::AUDIO::_IS_ANY_SCRIPTED_CONVERSATION_PLAYING] && !q.calls[n::PED::IS_PED_IN_COMBAT]);
        d.talk = d.call = d.combat = true;
        z = o.poll(u += 0.2, {}, d); CHECK(z.talking && z.combat && z.calling);
        q.talking = q.combat = false; q.melee = true; calling = 0; z = o.poll(u += 0.2, {}, d); CHECK(!z.talking && z.combat && !z.calling);
        q.melee = false; CHECK(!o.poll(u += 0.2, {}, d).combat);
        // Dentro del coche, las ventanillas; a pie, las paredes.
        d = {true, true, false}; d.cabin = true; q.door_fl = 1;
        z = o.poll(u += 0.3, {}, d); CHECK(z.in_vehicle && z.cabin.door[0] == 1 && z.cabin.window[1] == 0 && z.cabin.speed == 0);
        q.window_down = 1; q.speed = 20; z = o.poll(u += 0.3, {}, d); CHECK(z.cabin.window[1] == 1 && z.cabin.window[0] == 0 && z.cabin.speed == 20); q.window_down = -1; q.speed = 0;
        CHECK(!q.calls[n::ENTITY::GET_ENTITY_MODEL] && z.stolen == -1 && !z.score); // sin pedirlo, no se pregunta
        d.car = d.score = true; z = o.poll(u += 0.2, {}, d); CHECK(z.vehicle_model == 77 && z.stolen == 0);
        q.stolen = q.score = true; z = o.poll(u += 1.2, {}, d); CHECK(z.stolen == 1 && z.score == (z.mission == 1)); q.stolen = q.score = false; d.car = d.score = false;
        q.calls.clear(); for (int i = 0; i < 100; ++i) o.poll(u += 0.01, {}, d);
        CHECK(q.calls[n::VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO] <= 30); // 4 veces por segundo
        q.in_vehicle = false; q.car[0] = 9;
        o.poll(u += 0.11, {}, d); z = o.poll(u += 0.01, {200, 7}, d); CHECK(z.source_ok && z.source_pos.x == 9 && z.source_forward.y == 1 && !z.walls); // al bajar, los datos completos ya
        q.ped_room = 7; z = o.poll(u += 0.6, {200, 7}, d); CHECK(z.walls && !z.room);
        q.car_room = 7; z = o.poll(u += 0.6, {200, 7}, d); CHECK(!z.walls && z.room); // los dos en el mismo garaje
        q.ped_room = 0; CHECK(!o.poll(u += 0.6, {200, 7}, d).walls);
        CHECK(q.bad == 0);
        FakeWorld w3; w3.no_optional = true; w3.in_vehicle = false;
        ViseAdapter p(&w3.api, gameui, {});
        d.talk = d.combat = d.call = true;
        for (int i = 0; i < 200; ++i) { z = p.poll(u += 0.6, {200, 7}, d); CHECK(z.ready && !z.talking && !z.combat && !z.walls); }
        CHECK(w3.calls[n::AUDIO::_IS_ANY_SCRIPTED_CONVERSATION_PLAYING] <= 10 && w3.calls[n::PED::IS_PED_IN_COMBAT] <= 10 && w3.calls[n::INTERIOR::GET_INTERIOR_FROM_ENTITY] <= 10);
    }

    // 0.6.3: un error pasajero de phone_call_state no apaga la detección de llamadas para el resto de la partida.
    {
        FakeWorld q;
        ViseAdapter o(&q.api, gameui, {});
        double u = 1;
        Demand d = kFoot; d.call = true;
        const auto poll = [&] { return o.poll(u += 0.1, {}, d); };
        const auto wait = [&](double s) { GameState z; for (double e = u + s; u < e;) z = poll(); return z; };
        calling = 0; CHECK(!poll().calling);
        call_status = VISE_ERR_UNAVAILABLE; CHECK(!poll().calling); // un solo error; lo que haya escrito VISE no cuenta
        call_status = VISE_OK; calling = 1; CHECK(poll().calling); // y a la siguiente ya se entera
        call_status = VISE_ERR_INTERNAL; CHECK(poll().calling); // en plena llamada, un parpadeo no la da por terminada
        call_status = VISE_OK; CHECK(poll().calling);
        call_status = VISE_ERR_INTERNAL; CHECK(!wait(5).calling); // sin noticias, no se queda baja para siempre
        call_asks = 0; wait(300); CHECK(call_asks > 5 && call_asks < 60); // insiste, pero poco
        call_status = VISE_OK; CHECK(wait(11).calling); // un fallo largo también se recupera
        calling = 0; CHECK(!poll().calling);
        for (int i = 0; i < 50; ++i) { call_status = VISE_ERR_UNAVAILABLE; wait(3); call_status = VISE_OK; calling = 1; CHECK(wait(11).calling); calling = 0; CHECK(!wait(0.2).calling); }
        // La pantalla de llamada que se queda registrada sin conectar deja de contar; si conecta, cuenta entera.
        calling = 1; CHECK(wait(30).calling && !wait(60).calling);
        on_call = 1; CHECK(poll().calling && wait(300).calling); on_call = calling = 0; CHECK(!poll().calling);
        calling = 1; CHECK(poll().calling); calling = 0; poll();
        CHECK(q.bad == 0 && phone_bad == 0);
    }

    // Lo mismo con las demás consultas: descansan tras varios fallos y vuelven.
    {
        FakeWorld q;
        namespace n = vise::natives;
        ViseAdapter o(&q.api, gameui, {});
        double u = 1;
        Demand d = kFoot; d.talk = d.combat = true;
        const auto wait = [&](double s) { GameState z; for (double e = u + s; u < e;) { z = o.poll(u += 0.1, {}, d); CHECK(z.ready); } return z; };
        q.talking = q.combat = true; q.no_optional = true; mission = 1; mission_status = VISE_ERR_UNAVAILABLE;
        auto z = wait(120);
        CHECK(!z.talking && !z.combat && z.mission == -1 && q.calls[n::AUDIO::_IS_ANY_SCRIPTED_CONVERSATION_PLAYING] <= 8);
        q.no_optional = false; mission_status = VISE_OK;
        z = wait(61); CHECK(z.talking && z.combat && z.mission == 1 && z.station == 0x8AA15692);
        notice_result = VISE_ERR_UNAVAILABLE; CHECK(!o.notice("a", "b")); notice_result = VISE_OK;
        CHECK(!o.notice("a", "b")); wait(31); CHECK(o.notice("a", "b")); // la ventana propia mientras tanto
    }

    // Llamadas nativas por segundo a 120 fps, fuera del coche.
    w.calls.clear();
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 120; ++i) a.poll(t += 1.0 / 120, {200, 7}, kAll);
    int total = 0;
    for (auto& [h, n] : w.calls) total += n;
    std::printf("  nativas por fotograma (peor caso, a pie junto al coche): %.1f; coste propio %.2f us\n", total / 120.0,
                std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 120);
    CHECK(total / 120.0 < 12);

    // El anfitrión falla en todo: estado no fiable, sin inundar el registro.
    w.log.clear(); w.fail_status = VISE_ERR_UNAVAILABLE;
    for (int i = 0; i < 500; ++i) CHECK(!a.poll(t += 0.05, {200, 7}, kAll).ready);
    CHECK(std::count(w.log.begin(), w.log.end(), '\n') <= 8);
    w.fail_status = 0;
    CHECK(a.poll(t += 1, {}, kFoot).ready);

    test_own_station();
    test_replaced_station();
    std::printf("%d comprobaciones, %d fallos\n", checks, failures);
    return failures ? 1 : 0;
}
