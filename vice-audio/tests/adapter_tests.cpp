#include "fake_host.h"
#include "plugin/vise_adapter.h"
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
static int32_t calling = 0;
static uint32_t launched = 0, claim = 0;
static bool in_tick = false;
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
    t.phone_app_add = [](void*, const char*, const char*, uint64_t k, uint32_t* id) { if (!in_tick || k != 77) ++phone_bad; ++apps; *id = 501; return phone_open ? VISE_OK : VISE_ERR_UNAVAILABLE; };
    t.phone_app_remove = [](void*, uint32_t id) { if (!in_tick || id != 501) ++phone_bad; --apps; return VISE_OK; };
    t.phone_call_state = [](void*, vise_gameui_phone_call_info_t* i) { if (i->size != sizeof *i) ++phone_bad; i->screen_registered = uint32_t(calling); return VISE_OK; };
    t.phone_app_poll = [](void*, uint32_t, uint32_t* o) { *o = std::exchange(launched, 0u); return VISE_OK; };
    t.phone_overlay_set = [](void*, uint32_t token, int32_t on, const char*) { if (!token) ++phone_bad; claim = on ? token : 0; return VISE_OK; };
    t.text_key = [](void*, const char*, uint32_t* h) { *h = 1234; return VISE_OK; };
    t.radio_station_add = [](void*, const char*, uint64_t, uint32_t* id) { *id = 9; return VISE_OK; };
    return true;
}

int main() {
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
    a.hold_menu_controls(false);
    const int held = w.disabled;
    CHECK(held > 20);
    a.hold_menu_controls(true); CHECK(w.disabled > held * 2 + 10); // escribiendo, también los de andar y conducir
    CHECK(a.notice("Vice Audio", std::string(600, 'x')) && notices == 1);
    notice_result = VISE_ERR_NOT_SUPPORTED;
    CHECK(!a.notice("a", "b") && !a.notice("a", "b") && notices == 2); // no insiste
    CHECK(w.bad == 0);

    // Sin las consultas prescindibles el mod sigue funcionando y deja de insistir.
    {
        FakeWorld q; q.no_optional = true;
        mission_status = VISE_ERR_NOT_SUPPORTED;
        ViseAdapter o(&q.api, gameui, {});
        double u = 1;
        for (int i = 0; i < 100; ++i) CHECK(o.poll(u += 0.1, {}, kFoot).ready);
        CHECK(o.poll(u += 0.1, {}, kFoot).mission == -1);
        CHECK(q.calls[vise::natives::AUDIO::_GET_PLAYER_RADIO_STATION_HASH] == 3 && q.bad == 0);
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
        CHECK(w2.calls[vise::natives::INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED] == 3 && w2.bad == 0);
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
        z = o.poll(u += 0.3, {}, d); CHECK(z.in_vehicle && z.cabin.door[0] == 1);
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
        CHECK(w3.calls[n::AUDIO::_IS_ANY_SCRIPTED_CONVERSATION_PLAYING] == 3 && w3.calls[n::PED::IS_PED_IN_COMBAT] == 3 && w3.calls[n::INTERIOR::GET_INTERIOR_FROM_ENTITY] == 3);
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

    ViseAdapter r(&w.api, gameui, {false, true, "Vice Audio"});
    w.in_vehicle = true;
    w.api.invoke_native = [](void* c, uint64_t h, vise_native_ctx_v1* x) {
        if (h == vise::natives::AUDIO::_GET_PLAYER_RADIO_STATION_HASH) { x->returns[0] = 1234; x->return_count = 1; return VISE_OK; }
        return static_cast<FakeWorld*>(c)->native(h, x);
    };
    CHECK(r.poll(10, {}, kFoot).wheel == Wheel::Tuned);
    std::printf("%d comprobaciones, %d fallos\n", checks, failures);
    return failures ? 1 : 0;
}
