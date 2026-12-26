#pragma once
#include "core/config.h"
#include "game/adapter.h"

namespace va {

// ¿Lleva auriculares el personaje?
// Automático: manda el vestuario del juego; si no se puede leer, o no conoce el modelo, sirve de indicio que la
// radio del juego suene a pie, porque solo suena por unos auriculares. Manual: manda el jugador.
class EarsTracker {
public:
    bool step(const GameState& s, EarsMode mode, bool activity, double now) {
        if (s.character && s.character != who_) { // otra persona, otros oídos
            if (who_) { worn_ = hint_ = false; off_since_ = hint_since_ = -1; }
            who_ = s.character;
        }
        if (s.in_vehicle) { hint_ = false; hint_since_ = -1; }
        else if (!hint_) { // al bajar, la radio del coche puede tardar un instante en apagarse
            if (!s.game_radio_on) hint_since_ = -1;
            else if (hint_since_ < 0) hint_since_ = now;
            else if (now - hint_since_ >= 1) hint_ = true;
        }
        if (s.worn == 1) { worn_ = true; off_since_ = -1; }
        else if (s.worn == 0 && worn_) { // cambiarse de ropa o empezar un ejercicio los quita un momento
            if (off_since_ < 0) off_since_ = now;
            if (now - off_since_ >= (activity ? 4 : 1.5)) { worn_ = hint_ = false; hint_since_ = off_since_ = -1; }
        }
        return on_ = mode == EarsMode::Auto ? worn_ || hint_ : mode == EarsMode::On;
    }
    bool on() const { return on_; }
    bool guessed() const { return !worn_ && hint_; } // no se sabrá cuándo se los quita

private:
    uint32_t who_ = 0;
    bool worn_ = false, hint_ = false, on_ = false;
    double off_since_ = -1, hint_since_ = -1;
};

// Situación del personaje. Paused no llega por aquí: en pausa el juego no llama al mod, y son los hilos de audio
// y de Spotify los que lo notan por la falta de latido.
enum class Context { Loading, Switching, Cutscene, Mission, Vehicle, Ears, Activity, Swimming, OnFoot, Paused };
// Por dónde se oye la emisora.
enum class Route { Silent, Cabin, Ears, World };

class ContextMachine {
public:
    // away: la interrupción ya dura lo bastante para no ser un parpadeo.
    Context step(const GameState& s, bool ears, bool away, bool mission, double now) {
        const bool swim = swim_.step(s.swimming, now, 1.5, 1.5), act = activity_.step(s.activity, now, 1, 2);
        if (away) {
            if (s.why != Block::None) why_ = s.why;
            else if (!s.ready) why_ = Block::Loading;
            return ctx_ = why_ == Block::Switch ? Context::Switching : why_ == Block::Cutscene ? Context::Cutscene : Context::Loading;
        }
        if (!s.ready || s.blocked) return ctx_; // parpadeo: sigue la situación anterior
        if (mission) return ctx_ = Context::Mission;
        if (s.in_vehicle) return ctx_ = Context::Vehicle;
        if (swim) return ctx_ = Context::Swimming;
        if (!ears) return ctx_ = Context::OnFoot;
        return ctx_ = act ? Context::Activity : Context::Ears;
    }
    bool activity() const { return activity_.on; }
    Context now() const { return ctx_; }

private:
    struct Latch { // cambia solo si lo nuevo se mantiene
        bool on = false;
        double since = -1;
        bool step(bool v, double now, double in, double out) {
            if (v == on) since = -1;
            else if (since < 0) since = now;
            else if (now - since >= (v ? in : out)) { on = v; since = -1; }
            return on;
        }
    } swim_, activity_;
    Block why_ = Block::Loading;
    Context ctx_ = Context::Loading;
};

inline Route route_of(Context c, const Config& cfg, bool ears) {
    switch (c) {
    case Context::Vehicle: return Route::Cabin;
    case Context::Ears: case Context::Activity: return Route::Ears;
    case Context::Swimming:
        if (ears) return cfg.swim_pause ? Route::Silent : Route::Ears;
        [[fallthrough]];
    case Context::OnFoot: return cfg.exit_mode == ExitMode::Follow ? Route::Ears : cfg.exit_mode == ExitMode::World ? Route::World : Route::Silent;
    default: return Route::Silent;
    }
}

inline const char* context_name(Context c) {
    static constexpr const char* n[] = {"Cargando", "Cambio de personaje", "Cinemática", "Misión", "En el coche", "Con auriculares", "Con auriculares, en una actividad", "Nadando", "A pie", "En pausa"};
    return n[int(c)];
}

} // namespace va
