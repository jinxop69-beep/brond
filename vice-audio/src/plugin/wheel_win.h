#pragma once
#include <cstdint>
#include <string>

namespace va {

// Emisora propia, añadida a las del juego sin sustituir ninguna, mediante la API pública de ViceHook (MIT): radioStationAdd.
// VISE no tiene nada equivalente. Solo se usa si el jugador ya tiene ViceHook junto a VISE y lo pide en la configuración.
// Vice Audio no escribe en la memoria del juego: lo hace ViceHook, que comprueba antes la versión.
class WheelStation {
public:
    explicit WheelStation(const std::string& name);
    ~WheelStation(); // después, ViceHook no vuelve a ejecutar nada de este módulo
    WheelStation(const WheelStation&) = delete;
    // Cada pocos segundos hasta que esté. Devuelve una línea para el registro cuando algo cambia, o nullptr.
    const char* poll(double now);
    uint32_t station() const; // su identificador en la rueda; 0 = aún no

private:
    double next_ = 0;
    int looks_ = 0, told_ = 0;
};

} // namespace va
