#include "plugin/native_phone.h"
#include "core/joaat.h"
#include <algorithm>

namespace va {
namespace {
// Lo que cada fila de Ajustes manda al pulsarla. Se retienen las cuatro: con nuestra pantalla puesta, ninguna
// puede cambiar el fondo, el tono ni los complementos del jugador.
constexpr uint32_t kSelect[4] = {joaat("WALLPAPER"), joaat("RINGTONE"), joaat("PLUGIN_SCANNER"), joaat("PLUGIN_CLONER")};
static_assert(kSelect[0] == 0xE4985CC2 && kSelect[1] == 0x9493EF99 && kSelect[2] == 0x6323FD41 && kSelect[3] == 0x4AA52E63);
static_assert(NativePhone::kSettings == joaat("settings"));
// Textos de las filas. El primero está documentado; los otros dos siguen su misma regla de nombres y no se usan
// hasta que el propio juego confirma que existen (exists).
constexpr uint32_t kText[2] = {joaat("SETTINGSAPP_WALLPAPER"), joaat("SETTINGSAPP_RINGTONE")};
constexpr uint32_t kLive = joaat("SETTINGSAPP_PLUGIN_SCANNER");
static_assert(kText[0] == 0xBF03BCA5);
// Dos textos propios que se turnan: la interfaz solo relee la fila si cambia el identificador.
constexpr uint32_t kOwn[2] = {joaat("vice_audio_live_a"), joaat("vice_audio_live_b")};
} // namespace

bool NativePhone::offered() const {
    using T = vise_gameui_api_v1;
    return gameui_has(ui_, &T::phone_app_add_clone) && gameui_has(ui_, &T::phone_app_remove) && gameui_has(ui_, &T::phone_app_poll)
        && gameui_has(ui_, &T::text_set) && gameui_has(ui_, &T::text_clear) && gameui_has(ui_, &T::text_override)
        && gameui_has(ui_, &T::phone_screen_state) && gameui_has(ui_, &T::phone_select_watch) && gameui_has(ui_, &T::phone_select_poll);
}

// text_set solo acepta identificadores sin texto del juego: que lo rechace es la prueba de que existe, y no deja rastro.
NativePhone::Check NativePhone::exists(uint32_t label) {
    const vise_status_t st = ui_.text_set(ui_.ctx, label, ".");
    if (st == VISE_ERR_INVALID_ARG) return Check::Yes;
    if (st != VISE_OK) return Check::Later;
    ui_.text_clear(ui_.ctx, label);
    return Check::No;
}

NativePhone::Check NativePhone::check() {
    if (rows_) return Check::Yes; // una vez puestos nuestros textos, preguntar otra vez ya no serviría
    const vise_status_t st = ui_.phone_select_watch(ui_.ctx, kSelect[0], 1);
    if (st != VISE_OK) return st == VISE_ERR_NOT_SUPPORTED ? Check::No : Check::Later;
    ui_.phone_select_watch(ui_.ctx, kSelect[0], 0);
    for (uint32_t t : kText)
        if (const Check c = exists(t); c != Check::Yes) return c;
    using T = vise_gameui_api_v1;
    rows_ = gameui_has(ui_, &T::phone_label_watch) && gameui_has(ui_, &T::phone_label_show) && gameui_has(ui_, &T::phone_label_rows)
            && exists(kLive) == Check::Yes ? 3 : 2;
    log_(VISE_LOG_INFO, rows_ == 3 ? "Movil nativo (experimental): tres filas, la tercera cambia sola" : "Movil nativo (experimental): dos filas fijas; el juego no confirma la tercera");
    return Check::Yes;
}

bool NativePhone::arm(double now) {
    shown_rows_ = rows_;
    live_text_.clear();
    live_ = false;
    next_show_ = now;
    presses_ = {};
    armed_ = true; // desde aquí, restore() devuelve lo que se haya llegado a tomar
    bool ok = true;
    for (size_t i = 0; ok && i < selects_.size(); ++i) ok = selects_[i] = ui_.phone_select_watch(ui_.ctx, kSelect[i], 1) == VISE_OK;
    if (ok && shown_rows_ == 3) {
        live_held_ = ui_.phone_label_watch(ui_.ctx, kLive, 1) == VISE_OK;
        // 2: la primera fila de complementos sin su encabezado. Si aún no existe, VISE la pone al construirse la pantalla.
        ok = live_held_ && ui_.phone_label_rows(ui_.ctx, kLive, 2) == VISE_OK;
    }
    for (size_t i = 0; ok && i < texts_.size(); ++i) ok = texts_[i] = ui_.text_override(ui_.ctx, kText[i], words_.row[i].c_str()) == VISE_OK;
    if (ok) { arm_.ok(); return true; }
    restore();
    arm_.fail(now, 0.5, 30);
    if (arm_.fails == 3) log_(VISE_LOG_WARN, "Movil nativo: VISE no dejo preparar la pantalla; se abre el menu completo");
    if (arm_.fails >= 3 && rows_ == 3) rows_ = 2; // quizá sea la fila que cambia
    return false;
}

void NativePhone::restore() {
    if (!armed_) return;
    armed_ = false;
    int bad = 0;
    if (live_held_) {
        if (touched_ && ui_.phone_label_show(ui_.ctx, kLive, kLive) == VISE_ERR_INTERNAL) ++bad; // UNAVAILABLE: esa pantalla ya no existe
        if (ui_.phone_label_rows(ui_.ctx, kLive, 0) == VISE_ERR_INTERNAL) ++bad;
        ui_.phone_label_watch(ui_.ctx, kLive, 0); // suelta también las filas, si quedara alguna
        for (uint32_t k : kOwn) ui_.text_clear(ui_.ctx, k);
    }
    for (size_t i = 0; i < texts_.size(); ++i)
        if (texts_[i]) { const auto st = ui_.text_clear(ui_.ctx, kText[i]); bad += st != VISE_OK && st != VISE_ERR_NOT_FOUND; }
    for (size_t i = 0; i < selects_.size(); ++i)
        if (selects_[i]) { const auto st = ui_.phone_select_watch(ui_.ctx, kSelect[i], 0); bad += st != VISE_OK && st != VISE_ERR_NOT_FOUND; }
    live_held_ = live_ = touched_ = false;
    texts_ = {};
    selects_ = {};
    opened_at_ = -1;
    slot_ = -1;
    if (bad && !told_) { told_ = true; log_(VISE_LOG_WARN, "Movil nativo: VISE no confirmo que todo volviera a su sitio; guarda y saca el movil"); }
}

void NativePhone::drop() {
    restore();
    id_ = 0;
    presses_ = {};
}

void NativePhone::show_live(double now) {
    if (now < next_show_ || words_.row[2].empty()) return;
    next_show_ = now + 0.1;
    if (words_.row[2] != live_text_) {
        if (ui_.text_set(ui_.ctx, kOwn[key_ ^ 1], words_.row[2].c_str()) != VISE_OK) return;
        key_ ^= 1;
        live_text_ = words_.row[2];
    }
    // Se repite: si la pantalla se ha vuelto a construir, el juego ha puesto otra vez su texto. Sin cambios, VISE no escribe.
    const bool ok = ui_.phone_label_show(ui_.ctx, kLive, kOwn[key_]) == VISE_OK;
    touched_ = touched_ || ok;
    if (ok && !live_ && ui_.phone_label_rows(ui_.ctx, kLive, 2) != VISE_OK) rows_ = 2; // la fila existe, pero no se puede enseñar
    live_ = ok && rows_ == 3;
    if (!live_ && opened_at_ >= 0 && now - opened_at_ > 3) {
        rows_ = 2;
        opened_at_ = -1;
        log_(VISE_LOG_WARN, "Movil nativo: la tercera fila no respondio; desde la proxima vez, dos filas");
    }
}

void NativePhone::poll(double now) {
    if (!id_) return;
    vise_gameui_phone_state_v1 st{};
    st.size = sizeof st;
    // Con el menú completo encima, VISE da como foco nuestra ocupación, que lleva el mismo número.
    const bool ours = ui_.phone_screen_state(ui_.ctx, &st) == VISE_OK && st.home_active && st.focused_app_id == id_
                   && st.focused_app_kind != VISE_GAMEUI_PHONE_FOCUS_STOCK_APP && (!armed_ || st.focused_slot == slot_);
    if (!ours) { restore(); return; }
    if (!armed_) {
        if (words_.row[0].empty() || words_.row[1].empty() || arm_.resting(now) || !arm(now)) return;
        slot_ = st.focused_slot;
    }
    for (size_t i = 0; i < presses_.size(); ++i) {
        uint32_t n = 0;
        if (ui_.phone_select_poll(ui_.ctx, kSelect[i], &n) == VISE_OK) presses_[i] += n;
    }
    if (shown_rows_ == 3 && live_held_) show_live(now);
}

uint64_t NativePhone::fills() const {
    vise_gameui_phone_state_v1 st{};
    st.size = sizeof st;
    return ui_.phone_screen_state(ui_.ctx, &st) == VISE_OK ? st.home_fill_generation : 0;
}

bool NativePhone::launched(double now) {
    if (!armed_) return false;
    opened_at_ = now;
    return true;
}

PhoneScreen NativePhone::take_state() {
    PhoneScreen s;
    if (!id_) return s;
    s.rows = armed_ ? shown_rows_ : rows_;
    s.up = armed_;
    s.live = live_;
    for (size_t i = 0; i < presses_.size(); ++i) s.pressed[i] = armed_ ? int(std::min(presses_[i], 8u)) : 0;
    presses_ = {};
    return s;
}

} // namespace va
