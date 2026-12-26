#include "audio/dsp.h"

namespace va {

void SpatialProcessor::process(float* io, size_t frames, float master) {
    constexpr size_t kBlock = 32;
    // 60 ms en marcha: ni chasquidos ni sensación de retardo. Más largo al entrar y salir del coche.
    const float a = 1 - std::exp(-float(kBlock) / (smooth_.load(std::memory_order_relaxed) * kRate));
    const float tg = gain_.load(std::memory_order_relaxed) * clamp01(master);
    const float tfc = std::log(cutoff_.load(std::memory_order_relaxed));
    const float tbass = bass_.load(std::memory_order_relaxed);
    constexpr float kLow = 0.0194f; // un polo en 150 Hz a 48 kHz
    const float tpan = pan_.load(std::memory_order_relaxed), tw = width_.load(std::memory_order_relaxed);

    for (size_t at = 0; at < frames; at += kBlock) {
        const size_t n = std::min(kBlock, frames - at);
        const float k = n == kBlock ? a : 1 - std::pow(1 - a, float(n) / kBlock);
        g_ += (tg - g_) * k;
        if (tg == 0 && g_ < 1e-5f) g_ = 0;
        log_fc_ += (tfc - log_fc_) * k;
        pan_now_ += (tpan - pan_now_) * k;
        width_now_ += (tw - width_now_) * k;
        bass_now_ += (tbass - bass_now_) * k;
        const float cut = 1 - bass_now_ < 1e-4f ? 0 : 1 - bass_now_;

        // Potencia constante, normalizada a ganancia 1 en el centro y limitada para no saturar.
        const float ang = (pan_now_ + 1) * 0.78539816f;
        const float l = g_ * std::min(1.0f, std::cos(ang) * 1.41421356f), r = g_ * std::min(1.0f, std::sin(ang) * 1.41421356f);
        const float dl = (l - last_l_) / float(n), dr = (r - last_r_) / float(n);

        const float fc = std::exp(log_fc_);
        const bool filter = fc < 18000;
        // Filtro de estado variable TPT: estable aunque el corte cambie en marcha.
        const float g = std::tan(3.14159265f * std::min(fc, 19000.0f) / kRate);
        const float a1 = 1 / (1 + g * (g + 1.41421356f)), a2 = g * a1, a3 = g * a2;

        for (size_t i = 0; i < n; ++i) {
            float* s = io + (at + i) * 2;
            const float mid = (s[0] + s[1]) * 0.5f, side = (s[0] - s[1]) * 0.5f * width_now_;
            float in[2] = {mid + side, mid - side};
            for (int c = 0; c < 2; ++c) {
                low_[c] += (in[c] - low_[c]) * kLow + 1e-20f;
                in[c] -= low_[c] * cut;
            }
            for (int c = 0; c < 2; ++c) { // corre siempre para no dar un salto al activarse
                const float v3 = in[c] - ic2_[c];
                const float v1 = a1 * ic1_[c] + a2 * v3, v2 = ic2_[c] + a2 * ic1_[c] + a3 * v3;
                ic1_[c] = 2 * v1 - ic1_[c] + 1e-20f; // evita denormales
                ic2_[c] = 2 * v2 - ic2_[c] + 1e-20f;
                if (filter) in[c] = v2;
            }
            last_l_ += dl;
            last_r_ += dr;
            s[0] = std::clamp(in[0] * last_l_, -1.0f, 1.0f);
            s[1] = std::clamp(in[1] * last_r_, -1.0f, 1.0f);
        }
        last_l_ = l;
        last_r_ = r;
    }
    if (!std::isfinite(low_[0] + low_[1])) low_[0] = low_[1] = 0;
    if (!std::isfinite(ic1_[0] + ic1_[1] + ic2_[0] + ic2_[1])) ic1_[0] = ic1_[1] = ic2_[0] = ic2_[1] = 0;
    level_.store(g_, std::memory_order_relaxed);
}

} // namespace va
