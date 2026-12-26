#include "plugin/vise_adapter.h"
#include "core/text.h"
#include <cstddef>
#include <cstdio>
#include <vise_natives.hpp>

namespace va {
namespace n = vise::natives;

namespace {
constexpr uint32_t kRadioOff = 0x077E9145; // hash documentado de "OFF"

constexpr uint32_t joaat(std::string_view s) {
    uint32_t h = 0;
    for (char c : s) {
        h += uint8_t(c >= 'A' && c <= 'Z' ? c + 32 : c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
// Selección de acciones del menú oficial de VISE (vise-menu, MIT): dirección, mirada y pausa siguen libres.
constexpr uint32_t kHeld[] = {
    joaat("INPUT_GAME_MENU_UP"), joaat("INPUT_GAME_MENU_DOWN"), joaat("INPUT_GAME_MENU_LEFT"), joaat("INPUT_GAME_MENU_RIGHT"),
    joaat("INPUT_GAME_MENU_ACCEPT"), joaat("INPUT_GAME_MENU_CANCEL"), joaat("INPUT_GAME_MENU_TAB_LEFT"), joaat("INPUT_GAME_MENU_TAB_RIGHT"),
    joaat("INPUT_FRONTEND_UP"), joaat("INPUT_FRONTEND_DOWN"),
    joaat("INPUT_FRONTEND_LEFT"), joaat("INPUT_FRONTEND_RIGHT"), joaat("INPUT_FRONTEND_ACCEPT"), joaat("INPUT_FRONTEND_CANCEL"),
    joaat("INPUT_PHONE"), joaat("INPUT_CELLPHONE_CANCEL"), joaat("INPUT_JUMP"), joaat("INPUT_SPRINT"), joaat("INPUT_RELOAD"),
    joaat("INPUT_OPEN_WHEEL_MENU"), joaat("INPUT_CONTEXT"), joaat("INPUT_VEH_HORN"), joaat("INPUT_VEH_HANDBRAKE")};
} // namespace

bool ViseAdapter::host_usable(const vise_host_api_v1* h) {
    return h && h->abi_major == 1 && h->abi_minor >= 2
        && h->size >= offsetof(vise_host_api_v1, target_image) + sizeof(h->target_image)
        && h->log && h->register_tick && h->unregister_tick && h->query_capability && h->invoke_native && h->target_image;
}

ViseAdapter::Compat ViseAdapter::check(const vise_host_api_v1* h, std::string& build) {
    if (!host_usable(h)) return Compat::BadAbi;
    int32_t have = 0;
    if (h->query_capability(h->ctx, {"natives", 7}, &have) != VISE_OK || !have) return Compat::NoNatives;
    vise_target_image_info_v1 i{};
    i.size = sizeof i;
    if (h->target_image(h->ctx, &i) != VISE_OK || !i.build.data) return Compat::UnknownBuild;
    build.assign(i.build.data, i.build.len);
    // Los hashes incluidos están documentados solo para esta versión.
    return build.find("1.0.2.1") != std::string::npos ? Compat::Ok : Compat::UnknownBuild;
}

ViseAdapter::ViseAdapter(const vise_host_api_v1* host, GameUiGetter ui, Options o)
    : host_(host), get_ui_(std::move(ui)), want_notices_(o.notices), want_wheel_(o.wheel), station_(std::move(o.station)) {}

void ViseAdapter::log(vise_log_level_t l, std::string_view m) const {
    const std::string s = "[Vice Audio] " + std::string(m);
    host_->log(host_->ctx, l, {s.data(), s.size()});
}

template <class R, class... A> R ViseAdapter::call(uint64_t hash, A... a) {
    vise::NativeCall c;
    auto push = [&](auto v) {
        using V = decltype(v);
        if constexpr (std::is_same_v<V, vise::NativeHandle>) c.push_handle(v);
        else if constexpr (std::is_same_v<V, bool>) c.push_bool(v);
        else if constexpr (std::is_same_v<V, int32_t>) c.push_i32(v);
        else if constexpr (std::is_same_v<V, uint32_t>) c.push_u32(v);
        else static_assert(sizeof(V) == 0, "tipo no admitido");
    };
    (push(a), ...);
    const vise_status_t st = host_->invoke_native(host_->ctx, hash, &c.ctx);
    if (st != VISE_OK) {
        failed_ = true;
        if (logged_errors_ < 8) { // sin inundar el registro
            ++logged_errors_;
            char b[96];
            std::snprintf(b, sizeof b, "La nativa 0x%016llX respondio %d", static_cast<unsigned long long>(hash), int(st));
            log(VISE_LOG_WARN, b);
        }
        return R();
    }
    if constexpr (std::is_same_v<R, vise::NativeHandle>) return c.return_handle();
    else if constexpr (std::is_same_v<R, vise::Vec3>) return c.return_vec3();
    else if constexpr (std::is_same_v<R, bool>) return c.return_bool();
    else if constexpr (std::is_same_v<R, float>) return c.return_f32();
    else if constexpr (std::is_same_v<R, int32_t>) return c.return_i32();
    else if constexpr (std::is_same_v<R, uint32_t>) return uint32_t(c.return_u64());
}

template <class R, class... A> R ViseAdapter::maybe(int slot, R def, uint64_t hash, A... a) {
    if (failed_ || optional_fails_[slot] >= 3) return def;
    const R r = call<R>(hash, a...);
    if (!failed_) { optional_fails_[slot] = 0; return r; }
    failed_ = false;
    ++optional_fails_[slot];
    return def;
}

void ViseAdapter::poll_ui(double now) {
    if (ui_ready_ || !get_ui_ || now < next_ui_try_) return;
    next_ui_try_ = now + 2;
    vise_gameui_api_v1 t{};
    if (!get_ui_(t) || t.version != VISE_GAMEUI_API_VERSION || t.available == 0
        || t.size < offsetof(vise_gameui_api_v1, mission_flag_get) + sizeof t.mission_flag_get) return; // tabla más antigua: sin gameui
    ui_ = t;
    ui_ready_ = true;
    if (!want_wheel_ || !ui_.radio_station_add || !ui_.text_key) return;
    // Experimental. VISE solo ha comprobado esta función por bytes, no dentro del juego.
    if (ui_.text_key(ui_.ctx, station_.c_str(), &station_hash_) == VISE_OK
        && ui_.radio_station_add(ui_.ctx, station_.c_str(), 0, &station_id_) == VISE_OK && station_id_)
        log(VISE_LOG_INFO, "Emisora anadida a la rueda (experimental)");
    else {
        station_id_ = 0;
        log(VISE_LOG_WARN, "La rueda no acepto la emisora; se usa el atajo de teclado o mando");
    }
}

Cabin ViseAdapter::read_cabin(vise::NativeHandle v) {
    Cabin c;
    const int doors = call<int32_t>(n::VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS, v);
    const bool roof = call<bool>(n::VEHICLE::DOES_VEHICLE_HAVE_ROOF, v);
    if (failed_) return {}; // desconocido: cerrado
    c.open_body = !roof && doors <= 0;
    if (c.open_body) return c;
    for (int32_t d = 0; d < 6; ++d) {
        if (!call<bool>(n::VEHICLE::_DOES_VEHICLE_HAVE_DOOR, v, d)) continue;
        if (d == 4) continue; // el capó no afecta
        c.door[size_t(d)] = call<bool>(n::VEHICLE::_IS_VEHICLE_DOOR_BROKEN, v, d) ? 1.0f
                                                                                  : clamp01(call<float>(n::VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO, v, d));
        if (d < 4) c.window[size_t(d)] = !call<bool>(n::VEHICLE::IS_VEHICLE_WINDOW_INTACT, v, d);
    }
    if (call<bool>(n::VEHICLE::IS_VEHICLE_A_CONVERTIBLE, v, false)) {
        const int st = call<int32_t>(n::VEHICLE::GET_CONVERTIBLE_ROOF_STATE, v);
        c.roof = st == 2 ? 1.0f : st == 1 || st == 3 ? 0.5f : 0.0f;
    } else if (!roof) c.roof = 1;
    if (failed_) return {};
    return c;
}

GameState ViseAdapter::poll(double now, const Handle& source, bool need_source) {
    GameState s;
    if (now < retry_at_) return s;
    failed_ = false;
    poll_ui(now);
    const auto ped = call<vise::NativeHandle>(n::PLAYER::PLAYER_PED_ID);
    if (failed_) { // VISE no responde: se espacian los intentos hasta 0,8 s
        retry_at_ = now + 0.05 * double(1 << std::min(fails_++, 4));
        return s;
    }
    fails_ = 0;
    if (!ped.valid()) return s;

    if (now >= next_slow_) { // 10 Hz: nada de esto necesita cada fotograma
        next_slow_ = now + 0.1;
        slow_ = {};
        if (!call<bool>(n::ENTITY::DOES_ENTITY_EXIST, ped)) return s;
        slow_.blocked = maybe<bool>(0, false, n::CAMERA::IS_SCREEN_FADED_OUT) || maybe<bool>(1, false, n::ANIMSCENE::_IS_CUTSCENE_PLAYING);
        // Cambio de personaje y pantallas de carga. Ninguna dura minutos: si una consulta se queda
        // en "sí" (nadie las ha comprobado dentro del juego), se ignora hasta que diga "no".
        const bool busy = maybe<bool>(6, false, n::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS) || maybe<bool>(7, false, n::DLC::GET_IS_LOADING_SCREEN_ACTIVE);
        if (!busy) busy_since_ = -1;
        else if (busy_since_ < 0) busy_since_ = now;
        slow_.blocked = slow_.blocked || (busy && now - busy_since_ < 120);
        // "In any vehicle" (y no "using"): durante la animación de entrada aún se oye desde fuera.
        slow_.in_vehicle = call<bool>(n::PED::IS_PED_IN_ANY_VEHICLE, ped, false, false, false);
        if (slow_.in_vehicle) {
            const auto v = call<vise::NativeHandle>(n::PED::GET_VEHICLE_PED_IS_USING, ped, false);
            slow_.vehicle = {v.lo, v.hi};
            slow_.in_vehicle = v.valid();
            slow_.vehicle_has_radio = call<bool>(n::AUDIO::DOES_PLAYER_VEH_HAVE_RADIO);
            slow_.game_radio_on = call<bool>(n::AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON);
            const uint32_t h = maybe<uint32_t>(2, 0u, n::AUDIO::_GET_PLAYER_RADIO_STATION_HASH);
            slow_.station = slow_.game_radio_on && h != kRadioOff ? h : 0;
            if (station_id_) slow_.wheel = h == station_hash_ && h != kRadioOff && h ? Wheel::Tuned : Wheel::NotTuned;
        }
        slow_.scripted_radio = maybe<bool>(3, false, n::AUDIO::_IS_SCRIPTED_CAR_RADIO_OVERRIDE_ACTIVE);
        if (ui_ready_ && ui_.mission_flag_get && mission_fails_ < 3) {
            int32_t on = 0;
            if (ui_.mission_flag_get(ui_.ctx, &on) == VISE_OK) { slow_.mission = on != 0; mission_fails_ = 0; }
            else ++mission_fails_;
        }
        slow_.ready = !failed_;
    }
    s = slow_;
    if (!s.ready || s.in_vehicle || !need_source || !source.valid()) return s;

    // Fuera del coche: posición y cámara en cada fotograma, carrocería a 8 Hz.
    const vise::NativeHandle v{source.lo, source.hi};
    if (!call<bool>(n::ENTITY::DOES_ENTITY_EXIST, v) || failed_) return s;
    const auto p = call<vise::Vec3>(n::ENTITY::GET_ENTITY_COORDS, v, true);
    const auto cp = call<vise::Vec3>(n::CAMERA::GET_FINAL_RENDERED_CAM_COORD);
    const auto cr = call<vise::Vec3>(n::CAMERA::GET_FINAL_RENDERED_CAM_ROT, int32_t{2});
    if (failed_) return s;
    if (now >= next_cabin_ || !(cabin_of_ == source)) {
        next_cabin_ = now + 0.125;
        cabin_of_ = source;
        cabin_ = read_cabin(v);
        failed_ = false;
        source_alive_ = !call<bool>(n::ENTITY::IS_ENTITY_DEAD, v)
            && maybe<float>(4, 0.0f, n::ENTITY::GET_ENTITY_SUBMERGED_LEVEL, v) < 0.6f && !failed_;
        const auto f = maybe<vise::Vec3>(5, vise::Vec3{}, n::ENTITY::GET_ENTITY_FORWARD_VECTOR, v);
        forward_ = {f.x, f.y, f.z};
    }
    s.source_forward = forward_;
    s.cabin = cabin_;
    s.source_ok = source_alive_;
    s.source_pos = {p.x, p.y, p.z};
    s.listener.pos = {cp.x, cp.y, cp.z};
    s.listener.yaw = cr.z; // radianes
    return s;
}

void ViseAdapter::set_game_radio(bool on) {
    if (on) call<bool>(n::AUDIO::_TURN_PLAYER_RADIO_ON, false);
    else call<void>(n::AUDIO::_TURN_PLAYER_RADIO_OFF, false);
    next_slow_ = 0;
}

bool ViseAdapter::notice(std::string_view title, std::string_view body) {
    if (!want_notices_ || !ui_ready_ || !ui_.notice_show) return false;
    uint32_t id = 0;
    const vise_status_t st = ui_.notice_show(ui_.ctx, VISE_GAMEUI_NOTICE_TOAST, sanitize_utf8(title, 200).c_str(),
                                             sanitize_utf8(body, 240).c_str(), 0, 4.5f, nullptr, 0, &id);
    if (st == VISE_OK) return true;
    want_notices_ = false; // no se insiste: a partir de ahora, la ventana propia
    log(VISE_LOG_WARN, "Avisos nativos no disponibles; se usa la ventana de Vice Audio");
    return false;
}

void ViseAdapter::hold_menu_controls() {
    for (int32_t group : {0, 2})
        for (uint32_t c : kHeld) call<void>(n::PAD::DISABLE_CONTROL_ACTION, group, c, true);
}

} // namespace va
