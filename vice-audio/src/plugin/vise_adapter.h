#pragma once
#include "core/retry.h"
#include "core/wardrobe.h"
#include "game/adapter.h"
#include "plugin/native_phone.h"
#include <functional>
#include <vise.hpp>
#include <vise/game_ui.hpp>

namespace va {

// Adaptador de VISE (ABI 1.x). Solo usa la ABI pública: ni lee memoria del juego ni instala hooks. La emisora propia está aparte, en own_station.
class ViseAdapter final : public GameAdapter {
public:
    // Devuelve false hasta que la tabla gameui esté lista.
    using GameUiGetter = std::function<bool(vise_gameui_api_v1&)>;
    enum class Compat { Ok, BadAbi, NoNatives, UnknownBuild };

    // Mínimo real que se usa: invoke_native (1.1) y target_image (1.2).
    static bool host_usable(const vise_host_api_v1* h);
    static Compat check(const vise_host_api_v1* h, std::string& build);

    struct Options { bool notices = true; std::string station = "Vice Music"; };
    ViseAdapter(const vise_host_api_v1* host, GameUiGetter ui, Options o);

    GameState poll(double now, const Handle& source, const Demand& need) override;
    void set_game_radio(bool on) override;
    bool notice(std::string_view title, std::string_view body) override;
    void hold_menu_controls(bool pad, bool typing) override;
    void hold_gesture_controls() override;
    const std::vector<uint32_t>& stations() const override { return stations_; }
    void phone_icon(bool on) override { want_icon_ = on; }
    void phone_native(bool on) override;
    void phone_words(const PhoneWords& w) override { native_.words(w); }
    void phone_claim(bool on) override;
    void phone_let_go(); // al descargar el complemento: no queda nada nuestro en Ajustes
    void also_ours(uint32_t station) { added_ = station; } // la que se ha añadido a la rueda
    // Nombre e icono de la emisora propia, ya registrados en el juego. false: VISE aún no los tiene.
    bool wheel_face(double now, uint32_t& name, uint64_t& icon);
    // Último recurso: VISE pone la nuestra en el sitio de una original (WKTT) hasta reiniciar. 1 puesta, 0 aún no, -1 no se puede.
    int replace_station(double now);

private:
    template <class R, class... A> R call(uint64_t hash, A... a);
    // Consulta prescindible: si falla devuelve def, no invalida el estado y se espacia (Retry).
    template <class R, class... A> R maybe(int slot, R def, uint64_t hash, A... a);
    void poll_ui(double now);
    void poll_phone(double now);
    void drop_tile();
    bool add_native_tile(uint64_t key);
    bool read_call(double now);
    void read_stations();
    std::vector<uint32_t> read_wheel();
    uint64_t icon_key();
    int read_worn(vise::NativeHandle ped, uint32_t character, double now);
    template <class F> bool has(F vise_gameui_api_v1::*f) const;
    Cabin read_cabin(vise::NativeHandle v);
    void log(vise_log_level_t l, std::string_view m) const;

    const vise_host_api_v1* host_;
    GameUiGetter get_ui_;
    vise_gameui_api_v1 ui_{};
    bool ui_ready_ = false, want_notices_;
    std::string station_;
    uint32_t station_id_ = 0, station_hash_ = 0, added_ = 0;
    uint64_t icon_ = 0;
    int face_tries_ = 0, replace_tries_ = 0;
    double next_face_ = 0, next_replace_ = 0;
    bool ours(uint32_t h) const { return h && h != 0x077E9145 && (h == station_hash_ || h == added_); }
    Handle model_of_;
    uint64_t model_ = 0;
    int stolen_ = -1;
    double next_stolen_ = 0;
    double next_ui_try_ = 0, next_cabin_ = 0, next_slow_ = 0, next_walls_ = 0;
    bool walls_ = false, room_ = false, whole_ = false; // whole_: también posición, morro y estado del coche
    bool failed_ = false; // hubo un error en la consulta actual
    int fails_ = 0;        // consultas fallidas seguidas
    double retry_at_ = 0;
    double now_ = 0;
    Retry optional_[30], calls_, mission_, notices_;
    bool calling_ = false, connected_ = false;
    double call_seen_ = -1, ring_since_ = -1;
    Wardrobe wardrobe_;
    NativePhone native_;
    bool want_native_ = false, native_no_ = false, cloned_ = false; // cloned_: el icono lleva a la pantalla prestada
    uint64_t fills_at_add_ = 0;
    bool want_icon_ = false, claimed_ = false;
    int icon_tries_ = 0, icon_looks_ = 0;
    double next_icon_ = 0, next_list_ = 0;
    Tile tile_ = Tile::None;
    vise_gameui_phone_home_v1 home_{};
    std::vector<uint32_t> stations_;
    bool own_station_ = false; // la rueda ya tiene una emisora con nuestro nombre, la haya puesto quien la haya puesto
    uint32_t app_id_ = 0, claim_token_ = 0;
    double busy_since_ = -1;
    uint32_t logged_errors_ = 0;
    GameState slow_;      // últimos valores de lo que se consulta 10 veces por segundo
    Handle cabin_of_;
    Cabin cabin_;
    Vec3 forward_;
    bool source_alive_ = false;
};

} // namespace va
