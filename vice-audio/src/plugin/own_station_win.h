#pragma once
#include "plugin/own_station.h"
#include <atomic>
#include <memory>

namespace va {

// Búsqueda de los patrones en el juego cargado. Tarda, así que se hace en el hilo de guardado.
struct RadioScan {
    std::atomic<bool> done{false};
    RadioCode code;
    std::string trouble; // vacío: encontrado
};
void scan_radio(RadioScan& out, uint64_t image, uint64_t size) noexcept;
OwnStation::Env own_station_env(std::function<void(const std::string&)> log);

} // namespace va
