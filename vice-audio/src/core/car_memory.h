#pragma once
#include "core/config.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace va {

// Qué sonaba en cada vehículo para cada personaje. Mientras el vehículo existe se le reconoce sin duda por su
// identificador; entre partidas solo queda el modelo, y eso lo guarda Config::cars.
class CarMemory {
public:
    CarChoice find(const Handle& car, uint32_t who) const {
        for (auto& c : cars_) if (c.car == car && c.who == who) return c.choice;
        return CarChoice::None;
    }
    // false: ya se sabía.
    bool put(const Handle& car, uint32_t who, CarChoice choice) {
        for (auto& c : cars_) if (c.car == car && c.who == who) return std::exchange(c.choice, choice) != choice;
        if (cars_.size() >= 64) cars_.erase(cars_.begin());
        cars_.push_back({car, who, choice});
        return true;
    }

private:
    struct Car { Handle car; uint32_t who; CarChoice choice; };
    std::vector<Car> cars_;
};

inline CarChoice noted(const std::vector<CarNote>& notes, uint32_t who, uint64_t model) {
    for (auto& n : notes) if (n.who == who && n.model == model) return n.choice;
    return CarChoice::None;
}
// true: ha cambiado y hay que guardarlo.
inline bool note(std::vector<CarNote>& notes, uint32_t who, uint64_t model, CarChoice choice) {
    if (!who || !model) return false;
    for (auto& n : notes) if (n.who == who && n.model == model) return std::exchange(n.choice, choice) != choice;
    if (notes.size() >= kCarNotes) notes.erase(notes.begin());
    notes.push_back({who, model, choice});
    return true;
}

} // namespace va
