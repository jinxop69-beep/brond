#pragma once
#include "game/adapter.h"

namespace va {

// Lleva la cuenta de si la radio original está apagada por culpa nuestra y la devuelve.
// Solo devuelve lo que quitó: si el jugador la tenía apagada, sigue apagada; en cuanto vuelve a
// sonar, o el jugador la toca, deja de intervenir.
class RadioGuard {
public:
    bool owed() const { return state_ != Free; } // la apagó el mod y aún no ha vuelto
    bool returning() const { return state_ == Returning; }

    void silenced() { state_ = Held; }
    void released() { state_ = Free; }              // el jugador ha decidido por su cuenta
    void take_back() { if (state_ == Returning) state_ = Held; }
    void give_back(double now) {
        if (state_ != Held) return;
        state_ = Returning;
        tries_ = 0;
        next_ = now;
        fit_ = true;
    }
    // Una vez por consulta. true: hay que pedir al juego que la encienda.
    // here: el jugador está donde se apagó (en un coche con radio o con los auriculares).
    bool step(const GameState& s, bool here, double now) {
        if (state_ != Returning) return false;
        // En otro sitio, en una carga o con la radio en manos de la misión se espera.
        if (!s.ready || s.blocked || s.scripted_radio || !here) { fit_ = false; return false; }
        if (s.game_radio_on) { state_ = Free; return false; }
        if (!fit_) { fit_ = true; next_ = now + 1; } // al subir, el juego suele encenderla él mismo
        if (now < next_) return false;
        if (tries_ >= 4) { state_ = Free; return false; } // no obedece: no se insiste para siempre
        next_ = now + 0.5 * double(1 << tries_);
        ++tries_;
        return true;
    }

private:
    enum { Free, Held, Returning } state_ = Free;
    int tries_ = 0;
    double next_ = 0;
    bool fit_ = true;
};

} // namespace va
