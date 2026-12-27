#pragma once
#include "core/config.h"
#include "game/adapter.h"

namespace va {

// ¿Lleva auriculares el personaje?
// Automático: manda siempre el vestuario del juego. Solo si no se puede leer sirve de indicio que la radio del
// juego suene a pie, porque solo suena por unos auriculares. Manual: manda el jugador.
// Lo confirmado se recuerda por separado para Jason y Lucía; los indicios se olvidan al cambiar de personaje.
class EarsTracker {
public:
    static constexpr double kForget = 180; // sin noticias del vestuario durante este tiempo, no se da nada por puesto

    bool step(const GameState& s, EarsMode mode, bool activity, double now) {
        if (s.character && s.character != who_) {
            Person& next = person(s.character);
            if (!who_) next = p_[0]; // hasta ahora no se sabía quién era: es la misma persona
            next.who = s.character;
            next.hint = false;
            next.off_since = next.hint_since = next.unknown_since = -1;
            who_ = s.character;
        }
        Person& p = person(who_);
        if (s.worn >= 0) { // dato confirmado: ningún indicio lo discute
            p.hint = false;
            p.hint_since = p.unknown_since = -1;
            if (s.worn) { p.worn = true; p.off_since = -1; }
            else if (p.worn) { // cambiarse de ropa o empezar un ejercicio los quita un momento
                if (p.off_since < 0) p.off_since = now;
                if (now - p.off_since >= (activity ? 4 : 1.5)) { p.worn = false; p.off_since = -1; }
            }
        } else {
            p.off_since = -1;
            if (p.unknown_since < 0) p.unknown_since = now;
            if (p.worn && now - p.unknown_since >= kForget) p.worn = false;
            if (s.in_vehicle) { p.hint = false; p.hint_since = -1; }
            else if (!p.hint) { // al bajar, la radio del coche puede tardar un instante en apagarse
                if (!s.game_radio_on) p.hint_since = -1;
                else if (p.hint_since < 0) p.hint_since = now;
                else if (now - p.hint_since >= 1) p.hint = true;
            }
        }
        guessed_ = !p.worn && p.hint;
        return on_ = mode == EarsMode::Auto ? p.worn || p.hint : mode == EarsMode::On;
    }
    bool on() const { return on_; }
    bool guessed() const { return guessed_; } // no se sabrá cuándo se los quita

private:
    struct Person {
        uint32_t who = 0;
        bool worn = false, hint = false;
        double off_since = -1, hint_since = -1, unknown_since = -1;
    };
    Person& person(uint32_t who) { // 0: aún sin identificar
        if (!who) return p_[0];
        for (int i : {1, 2}) if (p_[i].who == who || !p_[i].who) { p_[i].who = who; return p_[i]; }
        p_[2] = {};
        p_[2].who = who;
        return p_[2];
    }
    Person p_[3];
    uint32_t who_ = 0;
    bool on_ = false, guessed_ = false;
};

// Cambia solo si lo nuevo se mantiene.
struct Latch {
    bool on = false;
    double since = -1;
    bool step(bool v, double now, double in, double out) {
        if (v == on) since = -1;
        else if (since < 0) since = now;
        if (v != on && now - since >= (v ? in : out)) { on = v; since = -1; }
        return on;
    }
};

// Situación del personaje. Paused no llega por aquí: en pausa el juego no llama al mod, y son los hilos de audio
// y de Spotify los que lo notan por la falta de latido.
enum class Context { Loading, Switching, Cutscene, Mission, Vehicle, Ears, Activity, Swimming, OnFoot, Paused };
// Por dónde se oye la emisora.
enum class Route { Silent, Cabin, Ears, World, Phone };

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
    bool swimming() const { return swim_.on; }
    Context now() const { return ctx_; }

private:
    Latch swim_, activity_;
    Block why_ = Block::Loading;
    Context ctx_ = Context::Loading;
};

// Lo que ocurre a la vez que lo anterior: se puede estar en el coche, en combate y hablando.
class MomentTracker {
public:
    void step(const GameState& s, bool swimming, double now) {
        // Nadie ha comprobado estas consultas dentro del juego: una que se quede en "sí" deja de contar.
        talk_.step(watch(s.talking, talk_since_, 240, now), now, 0.1, 1.2);
        call_.step(watch(s.calling, call_since_, 600, now), now, 0.1, 1);
        combat_.step(s.combat, now, 0.3, 4);
        engine_.step(s.in_vehicle && s.engine_off, now, 1.5, 0.2); // al subir tarda un momento en arrancar
        swim_ = swimming;
        mission_ = s.mission == 1;
    }
    bool on(Moment m) const {
        switch (m) {
        case Moment::Swim: return swim_;
        case Moment::Talk: return talk_.on;
        case Moment::Call: return call_.on;
        case Moment::Combat: return combat_.on;
        case Moment::Engine: return engine_.on;
        default: return false; // carga, cinemática y cambio son la situación principal; el menú se nota por la falta de latido
        }
    }
    bool mission() const { return mission_; }

private:
    static bool watch(bool v, double& since, double limit, double now) {
        if (!v) { since = -1; return false; }
        if (since < 0) since = now;
        return now - since < limit;
    }
    Latch talk_, call_, combat_, engine_;
    double talk_since_ = -1, call_since_ = -1;
    bool swim_ = false, mission_ = false;
};

struct Mix {
    Route route = Route::Silent;
    float level = 1; // atenuación por conversaciones y demás
    bool operator==(const Mix&) const = default;
};

// last: por dónde se oía antes de la interrupción.
inline Mix mix_of(Context c, const Config& cfg, bool ears, const MomentTracker& m, Route last) {
    Mix x;
    const auto apply = [&](Rule r) {
        if (r == Rule::Mute) x.route = Route::Silent;
        else if (r == Rule::Duck) x.level = std::min(x.level, cfg.duck_level);
    };
    const auto through = [&](Moment k) { // el coche no se puede situar durante una interrupción: solo cabina y auriculares
        x.route = last == Route::World ? Route::Silent : last;
        apply(cfg.rule(k));
    };
    switch (c) {
    case Context::Vehicle: x.route = cfg.output == Output::Phone ? Route::Phone : Route::Cabin; break;
    case Context::Ears: case Context::Activity: x.route = Route::Ears; break;
    case Context::Swimming: case Context::OnFoot:
        if (ears) x.route = Route::Ears;
        else if (cfg.output == Output::Phone) x.route = c == Context::Swimming ? Route::Silent : Route::Phone;
        else if (cfg.output == Output::Car) x.route = cfg.exit_mode == ExitMode::Pause ? Route::Silent : Route::World;
        else x.route = cfg.exit_mode == ExitMode::Follow ? Route::Ears : cfg.exit_mode == ExitMode::World ? Route::World : Route::Silent;
        break;
    case Context::Loading: through(Moment::Loading); break;
    case Context::Switching: through(Moment::Switch); break;
    case Context::Cutscene: through(Moment::Cutscene); break;
    case Context::Mission: case Context::Paused: break;
    }
    for (Moment k : {Moment::Talk, Moment::Call, Moment::Combat})
        if (m.on(k)) apply(cfg.rule(k));
    if (m.on(Moment::Engine) && x.route == Route::Cabin) apply(cfg.rule(Moment::Engine));
    if (m.on(Moment::Swim) && ears && x.route == Route::Ears) apply(cfg.rule(Moment::Swim));
    if (m.mission() && cfg.missions == MissionMode::Duck) apply(Rule::Duck);
    return x;
}

inline const char* context_name(Context c) {
    static constexpr const char* n[] = {"Cargando", "Cambio de personaje", "Cinemática", "Misión", "En el coche", "Con auriculares", "Con auriculares, en una actividad", "Nadando", "A pie", "En pausa"};
    return n[int(c)];
}

} // namespace va
