#pragma once
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace va {

// Cortacircuitos del fotograma. Se abre con 4 errores consecutivos, o con 8 en 10 s aunque entre
// medias alguno saliera bien; los aislados no cuentan. El mod se aparta y vuelve a intentarlo.
// Al cuarto corte se apaga hasta reiniciar, salvo que entre cortes pasen 10 minutos sin problemas.
class Breaker {
public:
    // true: el circuito acaba de abrirse y hay que dejar el juego como estaba.
    bool fail(double now) {
        if (now - last_ > 10) consecutive_ = 0;
        last_ = now;
        if (now - first_ > 10) { first_ = now; count_ = 0; }
        ++count_;
        if (++consecutive_ < 4 && count_ < 8) return false;
        static constexpr double wait[] = {10, 30, 120};
        if (now - until_ > 600) trips_ = 0;
        count_ = consecutive_ = 0;
        until_ = trips_ < 3 ? now + wait[trips_] : 1e300;
        ++trips_;
        return true;
    }
    void ok() { consecutive_ = 0; }
    bool open(double now) const { return now < until_; }
    bool dead() const { return until_ >= 1e300; }
    int trips() const { return trips_; }

private:
    double first_ = -1e9, last_ = -1e9, until_ = -1e9;
    int count_ = 0, consecutive_ = 0, trips_ = 0;
};

// Espera creciente entre reintentos. Dos fallos sueltos se repiten pronto; desde el tercero
// consecutivo se considera una avería y la espera se dobla hasta 30 s.
class Backoff {
public:
    void ok() { fails_ = 0; }
    void fail() { fails_ = std::min(fails_ + 1, 20); }
    bool persistent() const { return fails_ >= 3; }
    double delay() const { return !persistent() ? 0.3 : std::min(30.0, double(1 << std::min(fails_ - 3, 5))); }

private:
    int fails_ = 0;
};

// Ejecuta f en otro hilo y espera como mucho limit. false: sigue en marcha y f debe poseer todo lo que usa.
inline bool run_bounded(std::function<void()> f, std::chrono::milliseconds limit) {
    struct State { std::mutex m; std::condition_variable cv; bool done = false; };
    auto s = std::make_shared<State>();
    std::thread t([s, f = std::move(f)]() mutable {
        try { f(); } catch (...) {}
        f = nullptr; // lo capturado también se destruye dentro del plazo
        std::lock_guard l(s->m);
        s->done = true;
        s->cv.notify_all();
    });
    std::unique_lock l(s->m);
    const bool done = s->cv.wait_for(l, limit, [&] { return s->done; });
    l.unlock();
    done ? t.join() : t.detach();
    return done;
}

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
