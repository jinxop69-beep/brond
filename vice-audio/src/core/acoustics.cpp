#include "core/acoustics.h"

namespace va {
namespace {
struct Opening { float nx, ny, x, y; }; // normal y posición aproximada en metros, ejes del coche
constexpr Opening kSide[4] = {{-1, 0, -0.9f, 0.4f}, {1, 0, 0.9f, 0.4f}, {-1, 0, -0.9f, -0.6f}, {1, 0, 0.9f, -0.6f}};
constexpr Opening kBoot = {0, -1, 0, -2.0f};

// 1 de frente a la abertura, 0,4 por detrás; sin orientación, el valor frontal.
float facing(const Opening& o, float tx, float ty) {
    if (tx == 0 && ty == 0) return 1;
    return 0.7f + 0.3f * std::clamp(o.nx * tx + o.ny * ty, -1.0f, 1.0f);
}
// Raíz: los primeros grados de apertura son los que más se notan.
float door_leak(const Cabin& c, size_t i) { return 0.55f * std::sqrt(clamp01(c.door[i])); }
} // namespace

float cabin_openness(const Cabin& c, float tx, float ty) {
    if (c.open_body) return 1;
    // Cada abertura deja pasar una fracción de lo que aún queda retenido.
    float sealed = 1;
    for (size_t i = 0; i < 4; ++i) {
        const float f = facing(kSide[i], tx, ty);
        sealed *= 1 - door_leak(c, i) * f;
        sealed *= 1 - 0.28f * clamp01(c.window[i]) * f;
    }
    sealed *= 1 - 0.30f * clamp01(c.door[5]) * facing(kBoot, tx, ty); // el maletero deja pasar menos; el capó, nada
    sealed *= 1 - 0.90f * clamp01(c.roof);
    return clamp01(1 - sealed);
}

float cabin_openness_inside(const Cabin& c) {
    if (c.open_body) return 1;
    float sealed = 1;
    for (size_t i = 0; i < 4; ++i) {
        const float near = i < 2 ? 1.0f : 0.65f;
        sealed *= 1 - door_leak(c, i) * near;
        sealed *= 1 - 0.28f * clamp01(c.window[i]) * near;
    }
    sealed *= 1 - 0.12f * clamp01(c.door[5]); // detrás de los asientos
    sealed *= 1 - 0.90f * clamp01(c.roof);
    return clamp01(1 - sealed);
}

const Cabin& CabinSmoother::step(const Cabin& to, const Handle& car, double now) {
    const double dt = now - at_;
    if (at_ < 0 || !(car == car_) || to.open_body != c_.open_body || dt > 1 || dt < 0) c_ = to; // otro coche o sin noticias: tal cual
    else {
        const float k = 1 - std::exp(-float(dt) / kTau);
        const auto go = [&](float& v, float t) { v += (t - v) * k; if (std::fabs(t - v) < 0.002f) v = t; };
        for (size_t i = 0; i < c_.door.size(); ++i) go(c_.door[i], to.door[i]);
        for (size_t i = 0; i < c_.window.size(); ++i) go(c_.window[i], to.window[i]);
        go(c_.roof, to.roof);
        go(c_.speed, to.speed);
    }
    car_ = car;
    at_ = now;
    return c_;
}

float wind(const Cabin& c) { return std::isfinite(c.speed) ? clamp01((c.speed - 8) / 27) * cabin_openness_inside(c) : 0; }

AcousticTarget interior(const Config& cfg, const Cabin& cabin) {
    AcousticTarget t = headphones();
    if (!cfg.spatial || !cfg.cabin_sound) return t;
    const float open = cabin_openness_inside(cabin);
    const float air = wind(cabin);
    t.gain = 1 - 0.25f * open - 0.15f * air;  // hasta 2,5 dB menos parado y 4,5 dB menos deprisa
    t.bass = 1 - 0.45f * open - 0.2f * air;   // unos 5 dB menos de graves con todo abierto; 9 deprisa
    t.smooth = 0.12f;
    return t;
}

AcousticTarget exterior(const Config& cfg, const Cabin& cabin, const Listener& l, const Vec3& source, const Vec3& forward, bool walls, bool room) {
    AcousticTarget t;
    if (!cfg.spatial) return t; // sin audio espacial el coche no se oye desde fuera
    Vec3 d = source - l.pos;
    if (!d.finite() || !std::isfinite(l.yaw)) return t;
    const float dist = d.length();
    if (dist >= cfg.max_distance) return t;

    // Oyente en ejes del coche. Un vector de morro casi vertical (coche volcado) no orienta nada.
    float tx = 0, ty = 0;
    const float fl = std::sqrt(forward.x * forward.x + forward.y * forward.y);
    const bool oriented = forward.finite() && fl > 0.2f;
    const float fx = oriented ? forward.x / fl : 0, fy = oriented ? forward.y / fl : 0;
    const float away = std::sqrt(d.x * d.x + d.y * d.y);
    if (oriented && away > 0.3f) {
        tx = (-d.x * fy + d.y * fx) / away; // derecha del coche = (fy, -fx)
        ty = (-d.x * fx - d.y * fy) / away;
    }

    const bool body = cfg.use_doors_windows;
    const float open = body ? cabin_openness(cabin, tx, ty) : 0.5f;
    if (body && oriented && !cabin.open_body) { // el sonido parece salir de la abertura, no del centro
        float sx = 0, sy = 0, sum = 0.25f;
        auto add = [&](const Opening& o, float leak) { sx += o.x * leak; sy += o.y * leak; sum += leak; };
        for (size_t i = 0; i < 4; ++i) add(kSide[i], door_leak(cabin, i) + 0.28f * clamp01(cabin.window[i]));
        add(kBoot, 0.30f * clamp01(cabin.door[5]));
        sx /= sum; sy /= sum;
        d.x += sx * fy + sy * fx;
        d.y += -sx * fx + sy * fy;
    }

    // Ley inversa con una ventana que llega exactamente a cero en max_distance.
    const float inv = cfg.min_distance / std::max(dist, cfg.min_distance);
    const float x = clamp01((dist - cfg.min_distance) / (cfg.max_distance - cfg.min_distance));
    const float window = (1 - x * x) * (1 - x * x);
    t.gain = inv * window * lerp(cfg.closed_gain, cfg.open_gain, open);

    // Interpolación logarítmica: el oído percibe octavas. El aire absorbe agudos con la distancia.
    float hz = cfg.closed_cutoff_hz * std::pow(cfg.open_cutoff_hz / cfg.closed_cutoff_hz, open) * (1 - 0.6f * x);

    const float flat = std::sqrt(d.x * d.x + d.y * d.y);
    if (flat > 0.05f) {
        const float c = std::cos(l.yaw), s = std::sin(l.yaw), near = clamp01(flat / 2.0f);
        t.pan = (d.x * c + d.y * s) / flat * 0.7f * near;
        // Detrás de la cámara pierde algo de brillo: con dos altavoces es la única pista de "atrás".
        const float ahead = (-d.x * s + d.y * c) / flat;
        hz *= 1 - 0.25f * near * clamp01(-ahead);
    }
    if (walls) { hz *= 0.35f; t.gain *= 0.5f; } // una pared se come sobre todo los agudos
    t.cutoff_hz = std::clamp(hz, 100.0f, 20000.0f);
    t.width = 0.35f * clamp01(1 - dist / 12);
    if (room && cfg.room_echo) t.echo = 0.5f;
    return t;
}

AcousticTarget underwater(AcousticTarget t) {
    t.cutoff_hz = std::min(t.cutoff_hz, 650.0f);
    t.gain *= 0.7f;
    t.smooth = 0.15f;
    return t;
}

} // namespace va
