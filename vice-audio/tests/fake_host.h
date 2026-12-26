#pragma once
// Anfitrión VISE simulado: misma ABI C, mundo de mentira. NO demuestra que las nativas
// se comporten así en el juego; comprueba que el mod llama con la forma documentada.
#include <bit>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <vise.hpp>
#include <vise_natives.hpp>

struct FakeWorld {
    bool in_vehicle = true, radio_on = true, exists = true, dead = false, natives = true;
    float car[3] = {0, 0, 0}, cam[3] = {0, 0, 1}, yaw = 0, door_fl = 0;
    float forward[3] = {0, 1, 0};
    uint32_t station = 0x8AA15692;
    bool scripted = false, no_optional = false, switching = false, loading = false;
    bool in_tick = true; // fuera del fotograma, VISE rechaza las nativas
    int stray = 0;
    int disabled = 0, radio_off_calls = 0, bad = 0, fail_status = 0;
    std::string build = "1.0.2.1", log;
    std::map<uint64_t, int> calls;
    vise_tick_fn tick = nullptr;
    void* user = nullptr;
    vise_host_api_v1 api{};

    FakeWorld() {
        api.size = sizeof api;
        api.abi_major = 1;
        api.abi_minor = 10;
        api.ctx = this;
        api.log = [](void* c, vise_log_level_t, vise_str_view_t m) {
            auto& w = *static_cast<FakeWorld*>(c);
            w.log.append(m.data, m.len) += '\n';
        };
        api.register_tick = [](void* c, vise_tick_fn f, void* u, vise_handle_t* h) {
            auto& w = *static_cast<FakeWorld*>(c);
            w.tick = f; w.user = u; *h = {1, 1};
            return VISE_OK;
        };
        api.unregister_tick = [](void* c, vise_handle_t) { static_cast<FakeWorld*>(c)->tick = nullptr; return VISE_OK; };
        api.query_capability = [](void* c, vise_str_view_t n, int32_t* o) {
            *o = std::string(n.data, n.len) == "natives" && static_cast<FakeWorld*>(c)->natives;
            return VISE_OK;
        };
        api.target_image = [](void* c, vise_target_image_info_v1* i) {
            auto& w = *static_cast<FakeWorld*>(c);
            i->build = {w.build.data(), w.build.size()};
            return VISE_OK;
        };
        api.invoke_native = [](void* c, uint64_t h, vise_native_ctx_v1* x) { return static_cast<FakeWorld*>(c)->native(h, x); };
        // register_hud y register_ui se dejan nulos a propósito: usarlos activaría el overlay de VISE.
    }

    vise_status_t native(uint64_t h, vise_native_ctx_v1* x) {
        namespace n = vise::natives;
        ++calls[h];
        if (!in_tick) { ++stray; return VISE_ERR_UNAVAILABLE; }
        if (fail_status) return vise_status_t(fail_status);
        auto want = [&](uint32_t cells) { if (x->size != sizeof *x || x->arg_count != cells) { ++bad; std::printf("aridad 0x%llX: %u\n", (unsigned long long)h, x->arg_count); } };
        auto f = [](float v) { return uint64_t(std::bit_cast<uint32_t>(v)); };
        auto ret = [&](uint64_t v) { x->returns[0] = v; x->return_count = 1; };
        auto vec = [&](const float* v) { x->returns[0] = f(v[0]) | f(v[1]) << 32; x->returns[1] = f(v[2]); x->return_count = 2; };
        auto handle = [&](uint64_t id) { x->returns[0] = id; x->returns[1] = id ? 7 : 0; x->return_count = 2; };
        if (no_optional && (h == n::ENTITY::GET_ENTITY_FORWARD_VECTOR || h == n::AUDIO::_GET_PLAYER_RADIO_STATION_HASH || h == n::AUDIO::_IS_SCRIPTED_CAR_RADIO_OVERRIDE_ACTIVE
            || h == n::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS || h == n::DLC::GET_IS_LOADING_SCREEN_ACTIVE
            || h == n::ENTITY::GET_ENTITY_SUBMERGED_LEVEL || h == n::ANIMSCENE::_IS_CUTSCENE_PLAYING || h == n::CAMERA::IS_SCREEN_FADED_OUT)) return VISE_ERR_NOT_FOUND;
        switch (h) {
        case n::ENTITY::GET_ENTITY_FORWARD_VECTOR: want(2); vec(forward); break;
        case n::AUDIO::_GET_PLAYER_RADIO_STATION_HASH: want(0); ret(radio_on ? station : 0); break;
        case n::AUDIO::_IS_SCRIPTED_CAR_RADIO_OVERRIDE_ACTIVE: want(0); ret(scripted); break;
        case n::PLAYER::PLAYER_PED_ID: want(0); handle(100); break;
        case n::ENTITY::DOES_ENTITY_EXIST: want(2); ret(x->args[0] == 100 || (x->args[0] == 200 && x->args[1] == 7 && exists)); break;
        case n::ENTITY::IS_ENTITY_DEAD: want(2); ret(dead); break;
        case n::ENTITY::GET_ENTITY_SUBMERGED_LEVEL: want(2); ret(f(0)); break;
        case n::ENTITY::GET_ENTITY_COORDS: want(3); vec(car); break;
        case n::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS: want(0); ret(switching); break;
        case n::DLC::GET_IS_LOADING_SCREEN_ACTIVE: want(0); ret(loading); break;
        case n::CAMERA::IS_SCREEN_FADED_OUT: case n::ANIMSCENE::_IS_CUTSCENE_PLAYING: want(0); ret(0); break;
        case n::CAMERA::GET_FINAL_RENDERED_CAM_COORD: want(0); vec(cam); break;
        case n::CAMERA::GET_FINAL_RENDERED_CAM_ROT: { want(1); const float r[3] = {0, 0, yaw}; vec(r); break; }
        case n::PED::IS_PED_IN_ANY_VEHICLE: want(5); ret(in_vehicle); break;
        case n::PED::GET_VEHICLE_PED_IS_USING: want(3); handle(in_vehicle ? 200 : 0); break;
        case n::AUDIO::DOES_PLAYER_VEH_HAVE_RADIO: want(0); ret(1); break;
        case n::AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON: want(0); ret(radio_on); break;
        case n::AUDIO::_TURN_PLAYER_RADIO_OFF: want(1); radio_on = false; ++radio_off_calls; x->return_count = 0; break;
        case n::AUDIO::_TURN_PLAYER_RADIO_ON: want(1); radio_on = true; ret(1); break;
        case n::VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS: want(2); ret(4); break;
        case n::VEHICLE::DOES_VEHICLE_HAVE_ROOF: want(2); ret(1); break;
        case n::VEHICLE::IS_VEHICLE_A_CONVERTIBLE: want(3); ret(0); break;
        case n::VEHICLE::_DOES_VEHICLE_HAVE_DOOR: want(3); ret(1); break;
        case n::VEHICLE::_IS_VEHICLE_DOOR_BROKEN: want(3); ret(0); break;
        case n::VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO: want(3); ret(f(x->args[2] == 0 ? door_fl : 0)); break;
        case n::VEHICLE::IS_VEHICLE_WINDOW_INTACT: want(3); ret(1); break;
        case n::PAD::DISABLE_CONTROL_ACTION: want(3); ++disabled; x->return_count = 0; break;
        default: ++bad; std::printf("nativa no prevista 0x%llX\n", (unsigned long long)h); return VISE_ERR_NOT_FOUND;
        }
        return VISE_OK;
    }
};
