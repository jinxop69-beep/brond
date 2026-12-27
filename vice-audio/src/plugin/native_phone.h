#pragma once
#include "core/retry.h"
#include "game/adapter.h"
#include <array>
#include <functional>
#include <string>
#include <vise/game_ui.hpp>

namespace va {

// La tabla crece por el final: un VISE anterior puede no traer la función.
template <class F> bool gameui_has(const vise_gameui_api_v1& t, F vise_gameui_api_v1::*f) {
    const auto at = size_t(reinterpret_cast<const char*>(&(t.*f)) - reinterpret_cast<const char*>(&t));
    return t.size >= at + sizeof(F) && t.*f;
}

// EXPERIMENTAL. Toma prestada la pantalla Ajustes del móvil para un reproductor de dos o tres filas de texto.
// Solo cambia palabras mientras el foco está en nuestro icono y las devuelve en cuanto lo deja: Ajustes, abierta
// desde su propio icono, es la del juego. No dibuja nada: ni ventana, ni overlay, ni DirectX.
class NativePhone {
public:
    static constexpr uint32_t kSettings = 0xA4FEB6F7; // joaat("settings"), el icono original que se toma prestado
    enum class Check { Yes, No, Later };
    using Log = std::function<void(vise_log_level_t, std::string_view)>;

    NativePhone(const vise_gameui_api_v1& ui, Log log) : ui_(ui), log_(std::move(log)) {}

    bool offered() const; // VISE trae todas las funciones
    // Con nuestro icono ya aceptado (nadie más usa Ajustes): ¿tiene el juego los textos que hacen falta?
    Check check();
    void take(uint32_t app_id) { id_ = app_id; }
    void drop(); // devuelve todo y suelta la pantalla
    void words(const PhoneWords& w) { words_ = w; }
    // Cada fotograma, en el hilo de script. No usa nativas.
    void poll(double now);
    bool launched(double now); // han pulsado nuestro icono; false si la pantalla no está preparada
    PhoneScreen take_state();
    uint64_t fills() const; // veces que el juego ha llenado la pantalla de inicio

private:
    Check exists(uint32_t label);
    bool arm(double now);
    void restore();
    void show_live(double now);

    const vise_gameui_api_v1& ui_;
    Log log_;
    PhoneWords words_;
    uint32_t id_ = 0;
    int rows_ = 0; // filas que admite este juego: 0 sin comprobar, 2 o 3
    // Lo que hay que devolver
    bool armed_ = false, live_held_ = false;
    std::array<bool, 4> selects_{};
    std::array<bool, 2> texts_{};
    int32_t slot_ = -1;
    int shown_rows_ = 0;
    std::string live_text_;
    int key_ = 0;
    bool live_ = false, touched_ = false, told_ = false; // touched_: la fila tiene un texto nuestro
    double opened_at_ = -1, next_show_ = 0;
    Retry arm_;
    std::array<uint32_t, 3> presses_{};
};

} // namespace va
