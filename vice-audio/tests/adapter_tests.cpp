#include "fake_host.h"
#include "plugin/vise_adapter.h"
#include <chrono>
using namespace va;
static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("  FALLO %d  %s\n", __LINE__, #x); } } while (0)

static int notices = 0;
static vise_status_t notice_result = VISE_OK;
static int32_t mission = 1;
static vise_status_t mission_status = VISE_OK;
static bool gameui(vise_gameui_api_v1& t) {
    t = {};
    t.size = sizeof t; t.version = VISE_GAMEUI_API_VERSION; t.available = 1;
    t.notice_show = [](void*, int32_t, const char*, const char* b, uint64_t, float, const char* const*, uint32_t, uint32_t* id) {
        ++notices; *id = 1;
        return std::strlen(b) <= 255 ? notice_result : VISE_ERR_INVALID_ARG;
    };
    t.mission_flag_get = [](void*, int32_t* o) { *o = mission; return mission_status; };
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
    auto s = a.poll(t, {}, false);
    CHECK(s.ready && s.in_vehicle && s.vehicle.lo == 200 && s.vehicle.hi == 7 && s.game_radio_on && s.wheel == Wheel::Unavailable);
    CHECK(s.mission == 1 && s.station == 0x8AA15692 && !s.scripted_radio);
    a.set_game_radio(false);
    s = a.poll(t += 0.01, {}, false);
    CHECK(!s.game_radio_on);
    w.in_vehicle = false; w.car[0] = 3; w.car[1] = 4; w.car[2] = 5; w.yaw = 1.25f; w.door_fl = 0.5f;
    s = a.poll(t += 0.2, {200, 7}, true);
    CHECK(!s.in_vehicle && s.source_ok && s.source_pos.x == 3 && s.source_pos.y == 4 && s.source_pos.z == 5 && s.listener.yaw == 1.25f && s.listener.pos.z == 1);
    CHECK(s.cabin.door[0] == 0.5f && !s.cabin.window[0] && s.source_forward.y == 1 && !s.cabin.open_body && s.cabin.roof == 0);
    w.dead = true; CHECK(!a.poll(t += 0.2, {200, 7}, true).source_ok); w.dead = false;
    w.exists = false; CHECK(!a.poll(t += 0.2, {200, 7}, true).source_ok); w.exists = true;
    a.hold_menu_controls();
    CHECK(w.disabled > 20);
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
        for (int i = 0; i < 100; ++i) CHECK(o.poll(u += 0.1, {}, false).ready);
        CHECK(o.poll(u += 0.1, {}, false).mission == -1);
        CHECK(q.calls[vise::natives::AUDIO::_GET_PLAYER_RADIO_STATION_HASH] == 3 && q.bad == 0);
        q.in_vehicle = false;
        CHECK(o.poll(u += 0.2, {200, 7}, true).source_ok);
        mission_status = VISE_OK;
    }

    // Cambio de personaje y carga bloquean; una consulta atascada no deja el mod mudo para siempre.
    CHECK(!a.poll(t += 0.2, {}, false).blocked);
    w.switching = true; CHECK(a.poll(t += 0.2, {}, false).blocked); w.switching = false;
    CHECK(!a.poll(t += 0.2, {}, false).blocked);
    w.loading = true; CHECK(a.poll(t += 0.2, {}, false).blocked && a.poll(t += 60, {}, false).blocked);
    CHECK(!a.poll(t += 61, {}, false).blocked);
    w.loading = false; a.poll(t += 0.2, {}, false);
    w.loading = true; CHECK(a.poll(t += 0.2, {}, false).blocked); w.loading = false;
    a.poll(t += 0.2, {}, false);

    // Llamadas nativas por segundo a 120 fps, fuera del coche.
    w.calls.clear();
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 120; ++i) a.poll(t += 1.0 / 120, {200, 7}, true);
    int total = 0;
    for (auto& [h, n] : w.calls) total += n;
    std::printf("  nativas por fotograma (peor caso, a pie junto al coche): %.1f; coste propio %.2f us\n", total / 120.0,
                std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 120);
    CHECK(total / 120.0 < 12);

    // El anfitrión falla en todo: estado no fiable, sin inundar el registro.
    w.log.clear(); w.fail_status = VISE_ERR_UNAVAILABLE;
    for (int i = 0; i < 500; ++i) CHECK(!a.poll(t += 0.05, {200, 7}, true).ready);
    CHECK(std::count(w.log.begin(), w.log.end(), '\n') <= 8);
    w.fail_status = 0;
    CHECK(a.poll(t += 1, {}, false).ready);

    ViseAdapter r(&w.api, gameui, {false, true, "Vice Audio"});
    w.in_vehicle = true;
    w.api.invoke_native = [](void* c, uint64_t h, vise_native_ctx_v1* x) {
        if (h == vise::natives::AUDIO::_GET_PLAYER_RADIO_STATION_HASH) { x->returns[0] = 1234; x->return_count = 1; return VISE_OK; }
        return static_cast<FakeWorld*>(c)->native(h, x);
    };
    CHECK(r.poll(10, {}, false).wheel == Wheel::Tuned);
    std::printf("%d comprobaciones, %d fallos\n", checks, failures);
    return failures ? 1 : 0;
}
