#include "plugin/vise_adapter.h"
#include "core/joaat.h"
#include "core/text.h"
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <vector>
#include <vise_natives.hpp>

namespace va {
namespace n = vise::natives;

namespace {
constexpr uint32_t kRadioOff = 0x077E9145; // hash documentado de "OFF"

// Nombres de acciones del menú oficial de VISE (vise-menu, MIT). Se dividen por lo que las pulsa.
constexpr uint32_t kMenu[] = { // cruceta y menús: siempre
    joaat("INPUT_GAME_MENU_UP"), joaat("INPUT_GAME_MENU_DOWN"), joaat("INPUT_GAME_MENU_LEFT"), joaat("INPUT_GAME_MENU_RIGHT"),
    joaat("INPUT_GAME_MENU_ACCEPT"), joaat("INPUT_GAME_MENU_CANCEL"), joaat("INPUT_GAME_MENU_TAB_LEFT"), joaat("INPUT_GAME_MENU_TAB_RIGHT"),
    joaat("INPUT_FRONTEND_UP"), joaat("INPUT_FRONTEND_DOWN"),
    joaat("INPUT_FRONTEND_LEFT"), joaat("INPUT_FRONTEND_RIGHT"), joaat("INPUT_FRONTEND_ACCEPT"), joaat("INPUT_FRONTEND_CANCEL"),
    joaat("INPUT_PHONE"), joaat("INPUT_CELLPHONE_CANCEL"), joaat("INPUT_OPEN_WHEEL_MENU"), joaat("INPUT_CHARACTER_WHEEL"),
    joaat("INPUT_VEH_NEXT_RADIO"), joaat("INPUT_VEH_PREV_RADIO")};
constexpr uint32_t kPad[] = { // A, B, X, Y, LB y RB: solo si se navega con el mando
    joaat("INPUT_JUMP"), joaat("INPUT_SPRINT"), joaat("INPUT_RELOAD"), joaat("INPUT_CONTEXT"), joaat("INPUT_ENTER"), joaat("INPUT_COVER"),
    joaat("INPUT_DUCK"), joaat("INPUT_SELECT_WEAPON"),
    joaat("INPUT_VEH_EXIT"), joaat("INPUT_VEH_OPEN_VEHICLE_MENU"), joaat("INPUT_VEH_HANDBRAKE"),
    // Lo que esos botones y la cruceta pueden hacer con un arma en la mano o desde un vehículo.
    joaat("INPUT_VEH_AIM"), joaat("INPUT_VEH_PASSENGER_AIM"), joaat("INPUT_DRAW_WEAPON"), joaat("INPUT_MELEE_BLOCK"), joaat("INPUT_DIVE"),
    joaat("INPUT_SELECT_NEXT_WEAPON"), joaat("INPUT_SELECT_PREV_WEAPON"), joaat("INPUT_VEH_SELECT_NEXT_WEAPON"), joaat("INPUT_VEH_SELECT_PREV_WEAPON"),
    joaat("INPUT_WEAPON_WHEEL_NEXT"), joaat("INPUT_WEAPON_WHEEL_PREV"), joaat("INPUT_SPECIAL_ABILITY"), joaat("INPUT_HUD_SPECIAL"),
    joaat("INPUT_CONTEXT_Y"), joaat("INPUT_CONTEXT_SECONDARY"), joaat("INPUT_VEH_HEADLIGHT")};
// Disparar y golpear: con el menú abierto, nunca, lo pulse lo que lo pulse. Acelerar es otra acción, aunque comparta gatillo.
constexpr uint32_t kFire[] = {
    joaat("INPUT_ATTACK"), joaat("INPUT_ATTACK2"), joaat("INPUT_VEH_ATTACK"), joaat("INPUT_VEH_ATTACK2"), joaat("INPUT_VEH_PASSENGER_ATTACK"),
    joaat("INPUT_MELEE_ATTACK"), joaat("INPUT_MELEE_ATTACK_LIGHT"), joaat("INPUT_MELEE_ATTACK_HEAVY"), joaat("INPUT_MELEE_ATTACK_ALTERNATE")};
// Además, mientras se escribe con el teclado: las teclas de andar, conducir y pelear también son letras.
constexpr uint32_t kTyping[] = {
    joaat("INPUT_MOVE_LR"), joaat("INPUT_MOVE_UD"), joaat("INPUT_MOVE_UP_ONLY"), joaat("INPUT_MOVE_DOWN_ONLY"), joaat("INPUT_MOVE_LEFT_ONLY"),
    joaat("INPUT_MOVE_RIGHT_ONLY"), joaat("INPUT_VEH_ACCELERATE"), joaat("INPUT_VEH_BRAKE"), joaat("INPUT_VEH_MOVE_LR"), joaat("INPUT_VEH_MOVE_UD"),
    joaat("INPUT_VEH_EXIT"), joaat("INPUT_VEH_OPEN_VEHICLE_MENU"), joaat("INPUT_ENTER"), joaat("INPUT_COVER"), joaat("INPUT_DUCK"),
    joaat("INPUT_LOOK_BEHIND"), joaat("INPUT_SELECT_WEAPON"), joaat("INPUT_CHARACTER_WHEEL")};
constexpr uint32_t kGesture[] = {joaat("INPUT_SELECT_WEAPON"), joaat("INPUT_CHARACTER_WHEEL"), joaat("INPUT_OPEN_WHEEL_MENU"), joaat("INPUT_PHONE")};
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
    : host_(host), get_ui_(std::move(ui)), want_notices_(o.notices), station_(std::move(o.station)),
      native_(ui_, [this](vise_log_level_t l, std::string_view m) { log(l, m); }) {}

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
        else if constexpr (std::is_same_v<V, void*>) c.push_u64(reinterpret_cast<uintptr_t>(v)); // memoria nuestra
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
    else if constexpr (std::is_same_v<R, uint64_t>) return c.return_u64();
    else static_assert(std::is_void_v<R>, "tipo de retorno sin leer");
}

template <class R, class... A> R ViseAdapter::maybe(int slot, R def, uint64_t hash, A... a) {
    Retry& t = optional_[slot];
    if (failed_ || t.resting(now_)) return def;
    const R r = call<R>(hash, a...);
    if (!failed_) { t.ok(); return r; }
    failed_ = false;
    t.fail(now_);
    return def;
}

template <class F> bool ViseAdapter::has(F vise_gameui_api_v1::*f) const { return ui_ready_ && gameui_has(ui_, f); }

namespace {
// Icono propio: disco con tres barras, sin archivos. 128 x 128, RGBA.
std::vector<uint8_t> music_icon() {
    constexpr int n = 128;
    std::vector<uint8_t> p(size_t(n) * n * 4);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float fx = float(x) - 63.5f, fy = float(y) - 63.5f, d = std::sqrt(fx * fx + fy * fy), t = float(y) / n;
            bool on = std::fabs(d - 46) < 4;
            for (int i = -1; i <= 1; ++i) on = on || (std::fabs(fx - float(i) * 16) < 4.5f && std::fabs(fy) < (i ? 14 : 25));
            uint8_t* o = &p[size_t(y * n + x) * 4];
            const float c[3] = {on ? 240 : 24 + 60 * t, on ? 246 : 120 - 74 * t, on ? 243 : 92 + 20 * t};
            for (int i = 0; i < 3; ++i) o[i] = uint8_t(c[i]);
            o[3] = 255;
        }
    return p;
}
constexpr uint32_t kMusicToken = joaat("vice_audio_music");
} // namespace

void ViseAdapter::poll_phone(double now) {
    slow_.phone_ui = false;
    if (!has(&vise_gameui_api_v1::phone_is_open) || !has(&vise_gameui_api_v1::phone_screen_rect)) return;
    int32_t open = 0;
    float q[4] = {};
    slow_.phone_ui = ui_.phone_is_open(ui_.ctx, &open) == VISE_OK; // con LMB 0.9 puede existir y no funcionar
    if (!slow_.phone_ui) return;
    if (open && ui_.phone_screen_rect(ui_.ctx, q, q + 1, q + 2, q + 3) == VISE_OK) {
        bool ok = q[2] > 0.02f && q[3] > 0.05f; // también descarta NaN
        for (float v : q) ok = ok && v >= 0 && v <= 1;
        slow_.phone_open = ok;
        if (ok) std::copy(q, q + 4, slow_.phone_rect);
    }

    // Poner el icono es lo único que hace escribir a VISE en el guion del móvil.
    if (!want_icon_) {
        drop_tile();
        icon_tries_ = 0;
    } else if (!app_id_ && now >= next_icon_) { // VISE puede no estar listo todavía
        next_icon_ = now + (icon_tries_ < 4 ? 3 : 60); // cinco intentos seguidos; después, uno por minuto
        icon_tries_ = std::min(icon_tries_ + 1, 6);
        const uint64_t key = icon_key();
        if (key && has(&vise_gameui_api_v1::phone_app_add) && has(&vise_gameui_api_v1::phone_app_poll))
            if (!add_native_tile(key)) ui_.phone_app_add(ui_.ctx, "vice_audio_music", "Vice Music", key, &app_id_); // con el móvil cerrado queda en espera y da el número igual
        tile_ = app_id_ ? Tile::Asked : icon_tries_ < 5 ? Tile::None : Tile::Refused;
        if (app_id_) log(VISE_LOG_INFO, "Icono de Vice Music pedido");
        else if (icon_tries_ == 5) log(VISE_LOG_WARN, "El movil no acepto el icono; abre Vice Music con el atajo del menu");
    } else if (app_id_ && tile_ == Tile::Asked && open && now >= next_icon_ && icon_looks_ < 10 && has(&vise_gameui_api_v1::phone_home_apps)) {
        next_icon_ = now + 1; // ¿ha llegado a la pantalla? Solo lee, y deja de mirar al verlo
        if (ui_.phone_home_apps(ui_.ctx, &home_) == VISE_OK) {
            for (uint32_t i = 0; i < std::min(home_.count, uint32_t(VISE_GAMEUI_PHONE_HOME_MAX)); ++i)
                if (home_.apps[i].id == app_id_) tile_ = Tile::Shown;
            if (tile_ == Tile::Shown) log(VISE_LOG_INFO, "Icono visible en el movil");
            else if (++icon_looks_ == 10 && cloned_ && home_.page_count <= 1 && native_.fills() == fills_at_add_) icon_looks_ = 0; // hasta que no se guarde y saque el móvil no puede llegar
            else if (icon_looks_ == 10 && cloned_ && home_.page_count <= 1) { // VISE solo lo pone si Ajustes está en la pantalla
                log(VISE_LOG_WARN, "Movil nativo: el icono no aparece; se vuelve al normal");
                native_no_ = true;
                drop_tile();
            } else if (icon_looks_ == 10) log(VISE_LOG_WARN, "El icono no aparece en la pagina abierta del movil; mira en las siguientes");
        }
    }
    slow_.tile = tile_;
    if (app_id_) {
        uint32_t opened = 0;
        slow_.app_launch = ui_.phone_app_poll(ui_.ctx, app_id_, &opened) == VISE_OK && opened == app_id_
                        && !(cloned_ && native_.launched(now)); // la enseña el propio móvil; si no estaba lista, el menú completo
    }
}

void ViseAdapter::drop_tile() {
    native_.drop(); // antes que el icono: mientras existe, Ajustes es solo nuestra
    if (app_id_ && has(&vise_gameui_api_v1::phone_app_remove)) ui_.phone_app_remove(ui_.ctx, app_id_);
    app_id_ = 0;
    cloned_ = false;
    icon_looks_ = 0;
    next_icon_ = 0;
    tile_ = Tile::None;
}

// true: ya hay icono, o hay que volver a intentarlo dentro de un momento. false: que se ponga el normal.
bool ViseAdapter::add_native_tile(uint64_t key) {
    if (!want_native_ || native_no_) return false;
    const auto no = [&](const char* why) {
        native_no_ = true;
        log(VISE_LOG_WARN, std::string("Movil nativo no disponible: ") + why + ". Se pone el icono normal");
        return false;
    };
    if (!ui_ready_ || !native_.offered()) return no("hace falta VISE 1.1.0 o posterior");
    uint32_t id = 0;
    const vise_status_t st = ui_.phone_app_add_clone(ui_.ctx, "vice_audio_music", "Vice Music", key, NativePhone::kSettings, &id);
    if (!id) return st == VISE_ERR_UNAVAILABLE && icon_tries_ < 4 ? true : no(st == VISE_ERR_ALREADY_REGISTERED ? "otro mod usa la pantalla Ajustes" : "VISE rechazo el icono");
    // Solo ahora: VISE da Ajustes a un único mod, así que comprobar los textos no puede pisar los de otro.
    const auto c = native_.check();
    if (c == NativePhone::Check::Yes) {
        app_id_ = id;
        cloned_ = true;
        fills_at_add_ = native_.fills();
        native_.take(id);
        return true;
    }
    ui_.phone_app_remove(ui_.ctx, id);
    return c == NativePhone::Check::Later && icon_tries_ < 4 ? true : no("el juego no confirma los textos de Ajustes");
}

void ViseAdapter::phone_native(bool on) {
    if (on == want_native_) return;
    want_native_ = on;
    native_no_ = false;
    icon_tries_ = 0;
    drop_tile(); // se vuelve a pedir enseguida, de la otra clase
}

void ViseAdapter::phone_let_go() {
    if (cloned_) drop_tile();
}

void ViseAdapter::phone_claim(bool on) {
    if (!has(&vise_gameui_api_v1::phone_overlay_set)) return;
    if (on) {
        claim_token_ = app_id_ ? app_id_ : kMusicToken;
        claimed_ = ui_.phone_overlay_set(ui_.ctx, claim_token_, 1, "Vice Music") == VISE_OK;
    } else if (claimed_ || app_id_) {
        ui_.phone_overlay_set(ui_.ctx, claimed_ ? claim_token_ : app_id_, 0, nullptr);
        claimed_ = false;
    }
}

int ViseAdapter::read_worn(vise::NativeHandle ped, uint32_t character, double now) {
    struct Inv {
        ViseAdapter& a;
        vise::NativeHandle ped;
        int32_t id() { return a.maybe<int32_t>(12, 0, n::INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED, ped); }
        bool find(int32_t inv, uint32_t item, uint32_t slot, ItemGuid& out) {
            alignas(16) uint64_t none[4]{}, g[4]{};
            const bool ok = a.maybe<bool>(13, false, n::INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID, inv, static_cast<void*>(none), item, slot, static_cast<void*>(g));
            out = {g[0], g[1]};
            return ok;
        }
        bool item(int32_t inv, const ItemGuid& of, InvRecord& r) {
            alignas(16) uint64_t g[4]{of[0], of[1]};
            r = {};
            return a.maybe<bool>(14, false, n::INVENTORY::INVENTORY_GET_INVENTORY_ITEM, inv, static_cast<void*>(g), static_cast<void*>(r.b), false);
        }
        bool child(int32_t inv, const ItemGuid& of, int32_t index, InvRecord& r) {
            alignas(16) uint64_t g[4]{of[0], of[1]};
            r = {};
            return a.maybe<bool>(15, false, n::INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD, inv, static_cast<void*>(g), index, static_cast<void*>(r.b));
        }
    } inv{*this, ped};
    const int worn = wardrobe_.step(inv, character, now);
    for (int slot = 12; slot <= 15; ++slot) if (optional_[slot].down()) return -1; // VISE no las ofrece, al menos ahora
    return worn;
}

void ViseAdapter::poll_ui(double now) {
    if (ui_ready_ || !get_ui_ || now < next_ui_try_) return;
    next_ui_try_ = now + 2;
    vise_gameui_api_v1 t{};
    if (!get_ui_(t) || t.version != VISE_GAMEUI_API_VERSION || t.available == 0
        || t.size < offsetof(vise_gameui_api_v1, mission_flag_get) + sizeof t.mission_flag_get) return; // tabla más antigua: sin gameui
    ui_ = t;
    ui_ready_ = true;
    if (has(&vise_gameui_api_v1::phone_is_open) == false) log(VISE_LOG_INFO, "Este VISE no informa del movil: Vice Music no estara disponible");
}

uint64_t ViseAdapter::icon_key() { // una sola imagen para el móvil y la rueda
    if (icon_ || !has(&vise_gameui_api_v1::picture_rgba)) return icon_;
    const auto px = music_icon();
    if (ui_.picture_rgba(ui_.ctx, "vice_audio_music", 128, 128, px.data(), px.size(), &icon_) != VISE_OK) icon_ = 0;
    return icon_;
}

bool ViseAdapter::wheel_face(double now, uint32_t& name, uint64_t& icon) {
    if (!ui_ready_) return false;
    if ((!station_hash_ || !icon_) && now >= next_face_ && face_tries_ < 30) {
        next_face_ = now + 1;
        ++face_tries_;
        vise_status_t st = VISE_ERR_NOT_SUPPORTED;
        if (!station_hash_ && ui_.text_key && (st = ui_.text_key(ui_.ctx, station_.c_str(), &station_hash_)) != VISE_OK) station_hash_ = 0;
        icon_key();
        if (station_hash_ && icon_) log(VISE_LOG_INFO, "Emisora propia: nombre e icono listos");
        else if (face_tries_ == 5 || face_tries_ == 30)
            log(VISE_LOG_WARN, !station_hash_ ? "Emisora propia: VISE no registra su nombre (" + std::to_string(st) + ")" : "Emisora propia: VISE no registra su icono; ira con uno prestado");
    }
    name = station_hash_;
    icon = icon_;
    return station_hash_ && (icon_ || face_tries_ >= 5);
}

int ViseAdapter::replace_station(double now) {
    if (station_id_) return 1;
    if (!ui_ready_ || now < next_replace_) return 0;
    next_replace_ = now + 3;
    if (!ui_.radio_station_add) return -1;
    const auto before = read_wheel();
    if (before.empty()) return ++replace_tries_ < 10 ? 0 : -1;
    const vise_status_t st = ui_.radio_station_add(ui_.ctx, station_.c_str(), icon_key(), &station_id_);
    if (st != VISE_OK || !station_id_) {
        station_id_ = 0;
        if (++replace_tries_ < 10) return 0;
        log(VISE_LOG_WARN, "La rueda no acepto la emisora por medio de VISE (" + std::to_string(st) + ")");
        return -1;
    }
    // VISE no dice con qué identificador la ha puesto, y no es el de su texto: es el que antes no estaba.
    uint32_t mine = 0;
    for (uint32_t h : read_wheel()) if (std::find(before.begin(), before.end(), h) == before.end()) mine = h;
    if (!mine) mine = 0x8AA15692; // sin nombre propio conserva el de WKTT, que es la que sustituye
    added_ = mine;
    char b[120];
    std::snprintf(b, sizeof b, "Emisora puesta por VISE en el sitio de una original, hasta reiniciar: 0x%08X", unsigned(mine));
    log(VISE_LOG_INFO, b);
    return 1;
}

// VISE registra la pantalla de llamada del móvil al sonar y marca is_on_call mientras se habla.
bool ViseAdapter::read_call(double now) {
    if (!has(&vise_gameui_api_v1::phone_call_state)) return false;
    if (!calls_.resting(now)) {
        vise_gameui_phone_call_info_t c{};
        c.size = sizeof c;
        if (ui_.phone_call_state(ui_.ctx, &c) == VISE_OK) {
            if (calls_.down()) log(VISE_LOG_INFO, "Las llamadas vuelven a detectarse");
            calls_.ok();
            if (now - call_seen_ > 2) ring_since_ = -1; // tras un rato sin noticias se empieza de cero
            call_seen_ = now;
            const bool shown = c.screen_registered != 0;
            if (!shown) { ring_since_ = -1; connected_ = false; }
            else if (ring_since_ < 0) ring_since_ = now;
            if (c.is_on_call) connected_ = true;
            // Sonando, como mucho un minuto; colgada, ya no cuenta aunque la pantalla siga ahí.
            calling_ = shown && (c.is_on_call || (!connected_ && now - ring_since_ < 60));
        } else {
            calls_.fail(now, 1, 10);
            if (calls_.fails == 3) log(VISE_LOG_WARN, "VISE no responde sobre las llamadas; se seguira preguntando");
        }
    }
    return calling_ && now - call_seen_ < 2; // un fallo suelto no corta la llamada, y sin noticias no se queda puesta
}

std::vector<uint32_t> ViseAdapter::read_wheel() {
    std::vector<uint32_t> v;
    const int32_t count = maybe<int32_t>(23, 0, n::AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS);
    if (count <= 0 || count > 255) return v; // la tabla del juego tiene 256 huecos
    for (int32_t i = 0; i < count; ++i)
        if (const uint32_t h = maybe<uint32_t>(24, 0u, n::AUDIO::GET_RADIO_STATION_NAME, i); h && h != kRadioOff && std::find(v.begin(), v.end(), h) == v.end()) v.push_back(h); // en esta versión devuelve un hash, no un texto
    return v;
}

void ViseAdapter::read_stations() {
    auto v = read_wheel();
    for (uint32_t h : v) own_station_ = own_station_ || ours(h);
    std::erase_if(v, [&](uint32_t h) { return ours(h); });
    if (v.empty()) return;
    if (stations_ != v) {
        std::string t = "Rueda: " + std::to_string(v.size()) + " emisoras originales" + (own_station_ ? " y la propia:" : ":");
        for (uint32_t h : v) { char b[16]; std::snprintf(b, sizeof b, " %08X", unsigned(h)); t += b; }
        log(VISE_LOG_INFO, t);
    }
    stations_ = std::move(v);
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
        if (d < 4) c.window[size_t(d)] = call<bool>(n::VEHICLE::IS_VEHICLE_WINDOW_INTACT, v, d) ? 0.0f : 1.0f; // bajada o rota
    }
    if (call<bool>(n::VEHICLE::IS_VEHICLE_A_CONVERTIBLE, v, false)) {
        const int st = call<int32_t>(n::VEHICLE::GET_CONVERTIBLE_ROOF_STATE, v);
        c.roof = st == 2 ? 1.0f : st == 1 || st == 3 ? 0.5f : 0.0f;
    } else if (!roof) c.roof = 1;
    if (failed_) return {};
    return c;
}

GameState ViseAdapter::poll(double now, const Handle& source, const Demand& need) {
    GameState s;
    now_ = now;
    native_.poll(now); // antes que nada: sus textos vuelven a su sitio aunque el juego no esté para consultas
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
        const bool scene = maybe<bool>(1, false, n::ANIMSCENE::_IS_CUTSCENE_PLAYING);
        // Cambio de personaje y pantallas de carga. Ninguna dura minutos: si una consulta se queda
        // en "sí" (nadie las ha comprobado dentro del juego), se ignora hasta que diga "no".
        const bool change = maybe<bool>(6, false, n::STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS);
        const bool busy = change || maybe<bool>(7, false, n::DLC::GET_IS_LOADING_SCREEN_ACTIVE);
        if (!busy) busy_since_ = -1;
        else if (busy_since_ < 0) busy_since_ = now;
        if (busy && now - busy_since_ < 120) slow_.why = change ? Block::Switch : Block::Loading;
        else if (scene) slow_.why = Block::Cutscene;
        else if (maybe<bool>(0, false, n::CAMERA::IS_SCREEN_FADED_OUT)) slow_.why = Block::Loading;
        slow_.blocked = slow_.why != Block::None;
        if (const uint32_t c = maybe<uint32_t>(8, 0u, n::PLAYER::_GET_PLAYER_CHARACTER_HASH, int32_t{0}); c == kJason || c == kLucia) slow_.character = c;
        // "In any vehicle" (y no "using"): durante la animación de entrada aún se oye desde fuera.
        // En una bicicleta, sin radio, la música va por los auriculares como a pie.
        if (call<bool>(n::PED::IS_PED_IN_ANY_VEHICLE, ped, false, false, false) && call<bool>(n::AUDIO::DOES_PLAYER_VEH_HAVE_RADIO)) {
            const auto v = call<vise::NativeHandle>(n::PED::GET_VEHICLE_PED_IS_USING, ped, false);
            slow_.vehicle = {v.lo, v.hi};
            slow_.in_vehicle = slow_.vehicle_has_radio = v.valid();
            if (need.car && v.valid()) {
                if (!(model_of_ == slow_.vehicle)) {
                    model_of_ = slow_.vehicle;
                    model_ = maybe<uint64_t>(27, uint64_t{0}, n::ENTITY::GET_ENTITY_MODEL, v);
                    next_stolen_ = now;
                }
                if (now >= next_stolen_) {
                    next_stolen_ = now + 1;
                    const bool st = maybe<bool>(28, false, n::VEHICLE::IS_VEHICLE_STOLEN, v);
                    stolen_ = optional_[28].fails ? -1 : st;
                }
                slow_.vehicle_model = model_;
                slow_.stolen = stolen_;
            }
            if (need.engine && v.valid()) slow_.engine_off = !maybe<bool>(22, true, n::VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING, v);
        } else {
            slow_.underwater = maybe<bool>(10, false, n::PED::IS_PED_SWIMMING_UNDER_WATER, ped);
            slow_.swimming = slow_.underwater || maybe<bool>(9, false, n::PED::IS_PED_SWIMMING, ped);
        }
        if (slow_.in_vehicle || need.foot) {
            slow_.game_radio_on = maybe<bool>(29, false, n::AUDIO::_GET_LOCAL_PLAYER_RADIO_IS_ON);
            const bool mute = optional_[29].fails != 0; // no contesta: vale la emisora
            uint32_t h = maybe<uint32_t>(2, 0u, n::AUDIO::_GET_PLAYER_RADIO_STATION_HASH);
            // La primera puede callar. La del coche o la del personaje, según dónde esté.
            if (!h && (slow_.game_radio_on || mute)) h = maybe<uint32_t>(16, 0u, n::AUDIO::_GET_ENTITY_TUNED_RADIO_STATION, slow_.in_vehicle ? vise::NativeHandle{slow_.vehicle.lo, slow_.vehicle.hi} : ped);
            slow_.dial = h == kRadioOff ? 0 : h;
            if (mute) slow_.game_radio_on = slow_.dial != 0;
            slow_.station = slow_.game_radio_on ? slow_.dial : 0;
            if (ours(h)) own_station_ = true;
            if (added_ || own_station_) slow_.wheel = ours(h) ? Wheel::Tuned : Wheel::NotTuned;
        }
        if (need.foot && !slow_.in_vehicle) slow_.activity = maybe<bool>(11, false, n::PED::IS_PED_USING_ANY_SCENARIO, ped, false);
        // Conversaciones del guion y combate, solo si los ajustes hacen algo con ellos.
        if (need.talk) slow_.talking = maybe<bool>(17, false, n::AUDIO::_IS_ANY_SCRIPTED_CONVERSATION_PLAYING, false);
        if (need.combat) slow_.combat = maybe<bool>(18, false, n::PED::IS_PED_IN_COMBAT, ped, vise::NativeHandle{}) || maybe<bool>(19, false, n::PED::IS_PED_IN_MELEE_COMBAT, ped);
        poll_phone(now);
        if (need.stations && now >= next_list_) {
            read_stations();
            next_list_ = now + (stations_.empty() ? 2 : 30);
        }
        slow_.calling = need.call && read_call(now);
        slow_.scripted_radio = maybe<bool>(3, false, n::AUDIO::_IS_SCRIPTED_CAR_RADIO_OVERRIDE_ACTIVE);
        if (ui_ready_ && ui_.mission_flag_get && !mission_.resting(now)) {
            int32_t on = 0;
            if (ui_.mission_flag_get(ui_.ctx, &on) == VISE_OK) { slow_.mission = on != 0; mission_.ok(); }
            else mission_.fail(now);
        }
        if (need.score && slow_.mission == 1) slow_.score = maybe<bool>(26, false, n::AUDIO::AUDIO_IS_MUSIC_PLAYING);
        slow_.ready = !failed_;
    }
    s = slow_;
    slow_.app_launch = false; // una sola vez
    s.native = native_.take_state();
    s.native.refused = want_native_ && native_no_;
    if (s.ready && !s.blocked && need.ears) s.worn = read_worn(ped, s.character, now);
    if (s.ready && s.in_vehicle && need.cabin && s.vehicle.valid()) { // ventanillas y puertas del coche en el que va, a 4 Hz
        if (now >= next_cabin_ || !(cabin_of_ == s.vehicle)) {
            next_cabin_ = now + 0.25;
            cabin_of_ = s.vehicle;
            cabin_ = read_cabin({s.vehicle.lo, s.vehicle.hi});
            failed_ = false;
            cabin_.speed = std::max(0.0f, maybe<float>(25, 0.0f, n::ENTITY::GET_ENTITY_SPEED, vise::NativeHandle{s.vehicle.lo, s.vehicle.hi}));
            failed_ = whole_ = false; // al bajar se vuelve a mirar entero
        }
        s.cabin = cabin_;
    }
    if (!s.ready || s.in_vehicle || !need.source || !source.valid()) return s;

    // Fuera del coche: posición y cámara en cada fotograma, carrocería a 8 Hz.
    const vise::NativeHandle v{source.lo, source.hi};
    if (!call<bool>(n::ENTITY::DOES_ENTITY_EXIST, v) || failed_) return s;
    const auto p = call<vise::Vec3>(n::ENTITY::GET_ENTITY_COORDS, v, true);
    const auto cp = call<vise::Vec3>(n::CAMERA::GET_FINAL_RENDERED_CAM_COORD);
    const auto cr = call<vise::Vec3>(n::CAMERA::GET_FINAL_RENDERED_CAM_ROT, int32_t{2});
    if (failed_) return s;
    if (now >= next_cabin_ || !whole_ || !(cabin_of_ == source)) {
        whole_ = true;
        next_cabin_ = now + 0.125;
        cabin_of_ = source;
        cabin_ = read_cabin(v);
        failed_ = false;
        source_alive_ = !call<bool>(n::ENTITY::IS_ENTITY_DEAD, v)
            && maybe<float>(4, 0.0f, n::ENTITY::GET_ENTITY_SUBMERGED_LEVEL, v) < 0.6f && !failed_;
        const auto f = maybe<vise::Vec3>(5, vise::Vec3{}, n::ENTITY::GET_ENTITY_FORWARD_VECTOR, v);
        forward_ = {f.x, f.y, f.z};
    }
    if (now >= next_walls_) { // 2 Hz
        next_walls_ = now + 0.5;
        const int32_t me = maybe<int32_t>(20, 0, n::INTERIOR::GET_INTERIOR_FROM_ENTITY, ped);
        const bool inside = me && maybe<bool>(21, false, n::INTERIOR::IS_VALID_INTERIOR, me);
        room_ = inside && maybe<int32_t>(20, 0, n::INTERIOR::GET_INTERIOR_FROM_ENTITY, v) == me;
        walls_ = inside && !room_ && optional_[20].fails == 0;
    }
    s.walls = walls_;
    s.room = room_;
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
    if (!want_notices_ || !ui_ready_ || !ui_.notice_show || notices_.resting(now_)) return false;
    uint32_t id = 0;
    const vise_status_t st = ui_.notice_show(ui_.ctx, VISE_GAMEUI_NOTICE_TOAST, sanitize_utf8(title, 200).c_str(),
                                             sanitize_utf8(body, 240).c_str(), 0, 4.5f, nullptr, 0, &id);
    if (st == VISE_OK) { notices_.ok(); return true; }
    if (!notices_.down()) log(VISE_LOG_WARN, "Avisos nativos no disponibles; de momento se usa la ventana de Vice Audio");
    notices_.fails = std::max(notices_.fails, 2); // al primer fallo ya descansa: cada aviso perdido se vería dos veces
    notices_.fail(now_, 30, 300);
    return false;
}

void ViseAdapter::hold_gesture_controls() {
    for (uint32_t c : kGesture) call<void>(n::PAD::DISABLE_CONTROL_ACTION, int32_t{0}, c, true);
    for (uint32_t c : kFire) call<void>(n::PAD::DISABLE_CONTROL_ACTION, int32_t{0}, c, true);
}

void ViseAdapter::hold_menu_controls(bool pad, bool typing) {
    // Vale para este fotograma: al dejar de llamar, el juego lo recupera todo solo.
    const auto hold = [&](int32_t group, const auto& list) { for (uint32_t c : list) call<void>(n::PAD::DISABLE_CONTROL_ACTION, group, c, true); };
    for (int32_t group : {0, 2}) { hold(group, kMenu); hold(group, kFire); }
    if (pad || typing) hold(0, kPad);
    if (typing) hold(0, kTyping);
}

} // namespace va
