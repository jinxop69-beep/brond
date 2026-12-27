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

// Vestuario simulado con la disposición que documenta el menú de VISE.
struct FakeItem { uint32_t item, slot; int parent; bool worn = false; };

struct FakeWorld {
    std::vector<FakeItem> items;      // el guid es la posición + 1
    int32_t inventory = 0;
    uint32_t character = 0x072B3FF4;
    bool veh_radio = true, swimming = false, scenario = false, station_known = true;
    bool worn(uint32_t item, bool on) { for (auto& i : items) if (i.item == item) { i.worn = on; return true; } return false; }
    void dress() { // raíz > (Jason, Lucía) > vestuario > prendas
        inventory = 5;
        items = {{1, 0, -1}, {0x4F31C2D3, 11, 0}, {0x4F31C2D3, 12, 0}, {0x350BCC77, 0x3DABBFA7, 1}, {0x350BCC77, 0x3DABBFA7, 2}};
        for (uint32_t i = 0; i < 700; ++i) items.push_back({0x1000 + i, 0, i % 2 ? 3 : 4, true});
        items.push_back({0x28B9713F, 0, 3, true}); items.push_back({0xF31883A7, 0, 4, true});
        items.push_back({0x2B6BA4B2, 0, 3}); items.push_back({0x9BDFDDF5, 0, 4, true}); // Jason se los quitó; Lucía los lleva
    }
    void record(int at, uint64_t out) const {
        uint8_t b[128] = {};
        const uint64_t id = uint64_t(at) + 1, up = uint64_t(items[size_t(at)].parent + 1);
        uint32_t kids = 0;
        for (auto& i : items) kids += i.parent == at;
        std::memcpy(b, &id, 8); std::memcpy(b + 0x10, &items[size_t(at)].item, 4); std::memcpy(b + 0x14, &up, 8);
        std::memcpy(b + 0x24, &items[size_t(at)].slot, 4); b[0x28] = items[size_t(at)].worn; std::memcpy(b + 0x38, &kids, 4);
        std::memcpy(reinterpret_cast<void*>(uintptr_t(out)), b, sizeof b);
    }
    bool in_vehicle = true, radio_on = true, exists = true, dead = false, natives = true;
    float car[3] = {0, 0, 0}, cam[3] = {0, 0, 1}, yaw = 0, door_fl = 0, speed = 0;
    uint64_t model = 77;
    bool stolen = false, score = false;
    int window_down = -1; // índice de la ventanilla bajada
    float forward[3] = {0, 1, 0};
    uint32_t station = 0x8AA15692;
    bool scripted = false, no_optional = false, switching = false, loading = false;
    bool in_tick = true; // fuera del fotograma, VISE rechaza las nativas
    bool engine = true, under = false;
    bool talking = false, combat = false, melee = false;
    int32_t ped_room = 0, car_room = 0;
    std::vector<uint32_t> wheel{0xA1, 0xA2, 0x8AA15692};
    int stray = 0;
    uint64_t image = 0, image_size = 0; // el juego cargado, para quien busque en su código
    std::map<uint32_t, int> locked;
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
            i->base_address = w.image; i->image_size = w.image_size;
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
            || h == n::PLAYER::_GET_PLAYER_CHARACTER_HASH || h == n::PED::IS_PED_SWIMMING || h == n::PED::IS_PED_SWIMMING_UNDER_WATER || h == n::PED::IS_PED_USING_ANY_SCENARIO
            || h == n::INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED || h == n::AUDIO::_GET_ENTITY_TUNED_RADIO_STATION
            || h == n::AUDIO::_IS_ANY_SCRIPTED_CONVERSATION_PLAYING || h == n::PED::IS_PED_IN_COMBAT || h == n::PED::IS_PED_IN_MELEE_COMBAT
            || h == n::INTERIOR::GET_INTERIOR_FROM_ENTITY || h == n::INTERIOR::IS_VALID_INTERIOR
            || h == n::AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS || h == n::AUDIO::GET_RADIO_STATION_NAME
            || h == n::ENTITY::GET_ENTITY_SUBMERGED_LEVEL || h == n::ANIMSCENE::_IS_CUTSCENE_PLAYING || h == n::CAMERA::IS_SCREEN_FADED_OUT)) return VISE_ERR_NOT_FOUND;
        switch (h) {
        case n::ENTITY::GET_ENTITY_FORWARD_VECTOR: want(2); vec(forward); break;
        case n::AUDIO::_GET_PLAYER_RADIO_STATION_HASH: want(0); ret(radio_on && station_known ? station : 0); break;
        case n::AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS: want(0); ret(uint32_t(wheel.size())); break;
        case n::AUDIO::GET_RADIO_STATION_NAME: want(1); if (x->args[0] >= wheel.size()) { ++bad; ret(0x077E9145); } else ret(wheel[x->args[0]]); break;
        case n::AUDIO::_IS_SCRIPTED_CAR_RADIO_OVERRIDE_ACTIVE: want(0); ret(scripted); break;
        case n::AUDIO::_IS_ANY_SCRIPTED_CONVERSATION_PLAYING: want(1); if (x->args[0]) ++bad; ret(talking); break;
        case n::PED::IS_PED_IN_COMBAT: want(4); if (x->args[2] || x->args[3]) ++bad; ret(combat); break;
        case n::VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING: want(2); if (x->args[0] != 200) ++bad; ret(engine); break;
        case n::PED::IS_PED_IN_MELEE_COMBAT: want(2); ret(melee); break;
        case n::INTERIOR::GET_INTERIOR_FROM_ENTITY: want(2); ret(uint32_t(x->args[0] == 100 ? ped_room : car_room)); break;
        case n::INTERIOR::IS_VALID_INTERIOR: want(1); ret(uint32_t(x->args[0]) != 0); break;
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
        case n::AUDIO::DOES_PLAYER_VEH_HAVE_RADIO: want(0); ret(veh_radio); break;
        case n::AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON: want(0); ret(radio_on); break;
        case n::AUDIO::_TURN_PLAYER_RADIO_OFF: want(1); radio_on = false; ++radio_off_calls; x->return_count = 0; break;
        case n::AUDIO::_TURN_PLAYER_RADIO_ON: want(1); radio_on = true; ret(1); break;
        case n::VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS: want(2); ret(4); break;
        case n::VEHICLE::DOES_VEHICLE_HAVE_ROOF: want(2); ret(1); break;
        case n::VEHICLE::IS_VEHICLE_A_CONVERTIBLE: want(3); ret(0); break;
        case n::VEHICLE::_DOES_VEHICLE_HAVE_DOOR: want(3); ret(1); break;
        case n::VEHICLE::_IS_VEHICLE_DOOR_BROKEN: want(3); ret(0); break;
        case n::VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO: want(3); ret(f(x->args[2] == 0 ? door_fl : 0)); break;
        case n::VEHICLE::IS_VEHICLE_WINDOW_INTACT: want(3); ret(int(x->args[2]) == window_down ? 0 : 1); break;
        case n::ENTITY::GET_ENTITY_MODEL: want(2); ret(model); break;
        case n::VEHICLE::IS_VEHICLE_STOLEN: want(2); ret(stolen); break;
        case n::AUDIO::AUDIO_IS_MUSIC_PLAYING: want(0); ret(score); break;
        case n::ENTITY::GET_ENTITY_SPEED: want(2); ret(f(speed)); break;
        case n::PAD::DISABLE_CONTROL_ACTION: want(3); ++disabled; ++locked[uint32_t(x->args[1])]; x->return_count = 0; break;
        case n::AUDIO::_GET_ENTITY_TUNED_RADIO_STATION: want(2); ret(station); break;
        case n::PLAYER::_GET_PLAYER_CHARACTER_HASH: want(1); ret(character); break;
        case n::PED::IS_PED_SWIMMING: want(2); ret(swimming); break;
        case n::PED::IS_PED_SWIMMING_UNDER_WATER: want(2); ret(under); break;
        case n::PED::IS_PED_USING_ANY_SCENARIO: want(3); ret(scenario); break;
        case n::INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED: want(2); ret(uint32_t(inventory)); break;
        case n::INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID: {
            want(5);
            ret(0);
            for (size_t i = 0; i < items.size(); ++i)
                if (items[i].item == x->args[2] && items[i].slot == x->args[3]) {
                    *reinterpret_cast<uint64_t*>(uintptr_t(x->args[4])) = i + 1; ret(1); break;
                }
            break;
        }
        case n::INVENTORY::INVENTORY_GET_INVENTORY_ITEM: {
            want(4);
            const uint64_t id = *reinterpret_cast<const uint64_t*>(uintptr_t(x->args[1]));
            if (x->args[2] % 16) ++bad; // el juego copia el registro alineado
            const bool ok = id && id <= items.size();
            if (ok) record(int(id - 1), x->args[2]);
            ret(ok); break;
        }
        case n::INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD: {
            want(4);
            const int up = int(*reinterpret_cast<const uint64_t*>(uintptr_t(x->args[1]))) - 1;
            int k = int(x->args[2]);
            if (x->args[3] % 16) ++bad;
            ret(0);
            for (size_t i = 0; i < items.size(); ++i)
                if (items[i].parent == up && k-- == 0) { record(int(i), x->args[3]); ret(1); break; }
            break;
        }
        default: ++bad; std::printf("nativa no prevista 0x%llX\n", (unsigned long long)h); return VISE_ERR_NOT_FOUND;
        }
        return VISE_OK;
    }
};
