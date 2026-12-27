#pragma once
#include <cstdint>

namespace va {

// Qué ha elegido el jugador en la rueda, a partir de lo único que deja leer el juego: la emisora sintonizada y si dice
// que la radio está encendida. Ninguna de las dos basta por sí sola: apagada, el juego puede conservar la emisora o
// callarla, y el aviso de "encendida" puede llegar tarde. Nada se descarta por llegar en mal momento sin decir por qué.
class RadioDial {
public:
    enum class Kind { Other, Own, Carrier }; // Own: la emisora de Vice Music, que no emite nada; Carrier: una original que hace de interruptor
    enum class Event {
        None,
        Picked, // el jugador ha elegido Vice Music
        Found,  // al llegar ya estaba puesta la emisora propia
        Left,   // ha elegido otra o ha apagado la radio
    };
    struct Seen {
        bool here = false;     // se puede saber qué suena
        bool entered = false;  // acaba de cambiar de sitio: lo que haya no es una elección
        bool fresh = false;    // hace menos de 4 s que subió o arrancó: el juego enciende la radio por su cuenta
        bool restored = false; // el propio mod acaba de devolver la radio
        bool on = false;
        uint32_t dial = 0;     // 0: apagada o desconocida
        Kind kind = Kind::Other;
    };

    void reset() { have_ = moving_ = false; dial_ = last_ = 0; why_ = ""; }

    Event step(const Seen& s, double now) {
        why_ = "";
        if (!s.here || s.entered) reset();
        if (!s.here) return Event::None;
        if (s.entered) entered_at_ = now;
        if (!moving_ || s.dial != next_dial_ || s.on != next_on_) { moving_ = true; next_dial_ = s.dial; next_on_ = s.on; since_ = now; }
        if (have_ && s.dial == dial_ && s.on == on_) return Event::None;
        const bool only_off = have_ && !s.on && (s.dial == dial_ || !s.dial);
        if (now - since_ < (only_off ? 1.5 : 0.5)) return Event::None; // pasar por encima no elige, y al bajar del coche calla un instante

        const bool first = !have_;
        if (first && !s.dial && now - entered_at_ < 4) return Event::None; // aún no se sabe qué hay
        const uint32_t from = dial_, last = last_;
        const bool was_on = on_, was_own = own_;
        have_ = true; dial_ = s.dial; on_ = s.on; own_ = s.kind == Kind::Own;
        if (s.dial) last_ = s.dial;

        if (s.kind == Kind::Own) {
            if (first) return s.on ? found(now) : no("la emisora propia esta puesta, pero el juego dice que la radio esta apagada");
            if (s.dial != from && (from || s.on)) return pick(now);
            if (s.on && !was_on) return s.fresh ? found(now) : pick(now);
            if (!s.on && was_on && now - picked_at_ < 3) return no("el juego da la radio por apagada nada mas elegirla; se sigue");
            return !s.on && was_on ? Event::Left : Event::None;
        }
        if (s.kind == Kind::Carrier) {
            if (first) return no("ya estaba puesta al llegar: no la ha elegido el jugador");
            if (from && s.dial != from) return pick(now); // de una emisora a esta: solo lo hace el jugador
            if (!s.on) return no("la emisora elegida esta puesta, pero el juego dice que la radio esta apagada");
            if (was_on && s.dial == from) return Event::None;
            if (s.restored) return no("la acaba de devolver Vice Audio, no el jugador");
            if (s.fresh) return no("el juego enciende la radio al subir; si la has elegido tu, elige otra y vuelve");
            return pick(now);
        }
        if (first) return Event::None;
        if (was_own) return s.dial || s.on || now - picked_at_ >= 3 ? Event::Left : no("el juego se queda sin emisora nada mas elegirla; se sigue");
        // Con la original apagada por el mod, el juego puede callar cuál es: cuenta la última conocida.
        if (s.dial && last && s.dial != last && (from || !s.fresh)) return Event::Left;
        return Event::None;
    }

    // Está cambiando de emisora ahora mismo: hasta que se decida no se le apaga la radio.
    bool changing(uint32_t dial, bool on, bool carrier) const { return have_ && (dial != dial_ || on != on_) && (own_ || carrier || (dial && last_ && dial != last_)); }
    const char* why() const { return why_; } // por qué no se ha hecho caso; "" si no hay nada que explicar

private:
    Event pick(double now) { picked_at_ = now; return Event::Picked; }
    Event found(double now) { picked_at_ = now; return Event::Found; }
    Event no(const char* w) { why_ = w; return Event::None; }

    bool have_ = false, moving_ = false, on_ = false, own_ = false, next_on_ = false;
    uint32_t dial_ = 0, last_ = 0, next_dial_ = 0;
    double since_ = 0, entered_at_ = -100, picked_at_ = -100;
    const char* why_ = "";
};

} // namespace va
