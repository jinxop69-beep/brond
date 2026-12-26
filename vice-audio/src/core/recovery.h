#pragma once
#include <filesystem>
#include <fstream>

namespace va {

// Cortacircuitos: tras varios errores seguidos el mod se aparta un rato y vuelve a intentarlo.
// Al cuarto corte se apaga hasta reiniciar.
class Breaker {
public:
    // true: el circuito acaba de abrirse y hay que dejar el juego como estaba.
    bool fail(double now) {
        if (now - first_ > 10) { first_ = now; count_ = 0; }
        if (++count_ < 4) return false;
        static constexpr double wait[] = {10, 30, 120};
        count_ = 0;
        until_ = trips_ < 3 ? now + wait[trips_] : 1e300;
        ++trips_;
        return true;
    }
    bool open(double now) const { return now < until_; }
    bool dead() const { return until_ >= 1e300; }
    int trips() const { return trips_; }

private:
    double first_ = -1e9, until_ = -1e9;
    int count_ = 0, trips_ = 0;
};

// Detecta cierres inesperados poco después de arrancar. El archivo se crea al cargar y se borra
// cuando el mod lleva un minuto estable o al cerrar bien. Dos fallos seguidos: arranque seguro.
class StartGuard {
public:
    explicit StartGuard(std::filesystem::path file) : file_(std::move(file)) {
        int n = 0;
        { std::ifstream in(file_); if (in) { in >> n; if (!in || n < 0 || n > 9) n = 1; } }
        safe_ = n >= 2;
        std::ofstream(file_, std::ios::trunc) << (safe_ ? 1 : n + 1);
    }
    bool safe_mode() const { return safe_; }
    void stable() const { std::error_code ec; std::filesystem::remove(file_, ec); }

private:
    std::filesystem::path file_;
    bool safe_ = false;
};

} // namespace va
