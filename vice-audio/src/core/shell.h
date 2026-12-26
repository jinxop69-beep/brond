#pragma once
// Piezas que no saben de música. Son el punto de encaje para Vice Experience: otra aplicación del móvil implementa
// PhoneApp, otro módulo anuncia con Notices y cualquiera consulta la situación del personaje en context.h.
#include "core/view.h"
#include <utility>

namespace va {

// Una aplicación del móvil: recibe pulsaciones y describe lo que se ve. No dibuja, no conoce Windows ni el juego.
class PhoneApp {
public:
    virtual ~PhoneApp() = default;
    virtual const char* name() const = 0;
    virtual void open(double now) = 0;
    virtual void close() = 0;
    virtual bool input(const Input& in, double now) = 0; // false: el jugador ha salido con "atrás"
    virtual void render(View& v, double now) = 0;
    virtual bool typing(double now) const { (void)now; return false; } // escribiendo con el teclado físico
    virtual bool wants_text() const { return false; }  // hay un campo de texto en pantalla
};

// Avisos breves, de uno en uno y sin repetir el que se está viendo.
class Notices {
public:
    void push(std::string text) { // "Título\nDetalle"
        if (text == next_ || (text == shown_ && now_ - shown_at_ < 4)) return;
        next_ = std::move(text);
    }
    bool pending() const { return !next_.empty(); }
    const std::string& take(double now) { // pasa a ser el que se ve
        shown_ = std::exchange(next_, {});
        shown_at_ = now_ = now;
        return shown_;
    }
    void tick(double now) { now_ = now; }
    bool recent(double seconds) const { return now_ - shown_at_ < seconds; }
    const std::string& text() const { return shown_; }
    void clear() { shown_.clear(); }

private:
    std::string next_, shown_;
    double shown_at_ = -100, now_ = 0;
};

} // namespace va
