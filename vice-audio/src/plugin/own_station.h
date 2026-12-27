#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace va {

// Emisora propia al final de la rueda, sin quitar ninguna original. Ni VISE ni las nativas saben añadirla: VISE solo
// sustituye una. La disposición de los datos y los patrones de código proceden de ViceHook (src/radio.cpp y
// src/patterns.cpp, MIT; third_party/vicehook/LICENSE); el orden al final de la rueda, de la documentación de VISE (MIT).
//
// Es la única parte de Vice Audio que escribe en la memoria del juego, y solo en su lista de emisoras. No engancha
// funciones, no toca DirectX, no cambia archivos ni código del juego, y al cerrarlo no queda nada. Antes de escribir se
// comprueba que todo tiene la forma esperada; si algo no cuadra, no se escribe.
struct RadioCode { // funciones y datos del juego, encontrados por patrón
    uint8_t* const* manager = nullptr;            // dónde guarda el juego su gestor de radio
    void* (*alloc)(size_t) = nullptr;             // su reserva de memoria
    void (*build)(void*, const void*) = nullptr;  // construye una emisora a partir de su ficha
};

// Busca un patrón ("48 8B ? 05") en unos bytes y añade dónde aparece, contando desde base.
void find_bytes(const uint8_t* data, size_t size, const char* pattern, size_t base, std::vector<size_t>& out);
extern const char kManagerPattern[], kBuildPattern[];

class OwnStation {
public:
    struct Env {
        std::function<bool(const void*, void*, size_t)> read; // lectura que falla en vez de romper
        std::function<void*(size_t)> keep;                    // memoria que dura lo que el juego, a cero
        std::function<bool(const std::function<void()>&)> guarded; // ejecuta y dice si no hubo una excepción
        std::function<void(const std::string&)> log;
        std::function<void()> before{};                       // justo antes de la primera escritura
    };
    enum class State { Waiting, Added, Failed };

    OwnStation(Env env, RadioCode code) : env_(std::move(env)), code_(code) {}
    // Hilo de script, en cada fotograma. station: su identificador y el de su nombre en el juego; icon: 0 = prestado.
    State poll(double now, uint32_t station, uint64_t icon);
    State state() const { return state_; }
    bool crashed() const { return crashed_; } // hubo una excepción: no conviene intentar nada más con la radio
    uint32_t station() const { return state_ == State::Added ? station_ : 0; }

private:
    struct Radio;
    bool look(Radio& r);
    void add(uint32_t station, uint64_t icon);
    bool add_name(const Radio& r, uint64_t icon);
    void check(double now);
    void take_out();
    void wait(const char* why);
    void fail(const std::string& why);

    Env env_;
    RadioCode code_;
    State state_ = State::Waiting;
    uint32_t station_ = 0;
    uint64_t icon_ = 0;
    uint8_t *list_ = nullptr, *object_ = nullptr;
    uint32_t place_ = 0;
    uint64_t seen_ = ~0ull;
    double next_ = 0, added_at_ = 0;
    int again_ = 0;
    bool crashed_ = false;
    std::string told_;
};

} // namespace va
