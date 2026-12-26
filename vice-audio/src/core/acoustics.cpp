#include "core/acoustics.h"

namespace va {

float cabin_openness(const Cabin& c) {
    if (c.open_body) return 1;
    // Cada abertura deja pasar una fracción de lo que aún queda retenido.
    float sealed = 1;
    for (int i = 0; i < 4; ++i) sealed *= 1 - 0.55f * std::sqrt(clamp01(c.door[size_t(i)]));
    sealed *= 1 - 0.30f * clamp01(c.door[5]); // el maletero deja pasar menos; el capó, nada
    for (int i = 0; i < std::clamp(c.open_windows, 0, 4); ++i) sealed *= 1 - 0.28f;
    sealed *= 1 - 0.90f * clamp01(c.roof);
    return clamp01(1 - sealed);
}

AcousticTarget interior(const Config&) { return {1, 20000, 0, 1}; }

AcousticTarget exterior(const Config& cfg, const Cabin& cabin, const Listener& l, const Vec3& source) {
    AcousticTarget t;
    if (!cfg.spatial) return t; // sin audio espacial el coche no se oye desde fuera
    const Vec3 d = source - l.pos;
    if (!d.finite() || !std::isfinite(l.yaw)) return t;
    const float dist = d.length();
    if (dist >= cfg.max_distance) return t;

    const float open = cfg.use_doors_windows ? cabin_openness(cabin) : 0.5f;
    // Ley inversa con una ventana que llega exactamente a cero en max_distance.
    const float inv = cfg.min_distance / std::max(dist, cfg.min_distance);
    const float x = clamp01((dist - cfg.min_distance) / (cfg.max_distance - cfg.min_distance));
    const float window = (1 - x * x) * (1 - x * x);
    t.gain = inv * window * lerp(cfg.closed_gain, cfg.open_gain, open);

    // Interpolación logarítmica: el oído percibe octavas. El aire absorbe agudos con la distancia.
    const float hz = cfg.closed_cutoff_hz * std::pow(cfg.open_cutoff_hz / cfg.closed_cutoff_hz, open);
    t.cutoff_hz = std::max(100.0f, hz * (1 - 0.6f * x));

    const float flat = std::sqrt(d.x * d.x + d.y * d.y);
    if (flat > 0.05f) {
        const float right = (d.x * std::cos(l.yaw) + d.y * std::sin(l.yaw)) / flat;
        t.pan = right * 0.7f * clamp01(flat / 2.0f);
    }
    t.width = 0.35f * clamp01(1 - dist / 12);
    return t;
}

} // namespace va
