#pragma once
#include "core/acoustics.h"
#include <atomic>
#include <cstring>
#include <memory>

namespace va {

constexpr uint32_t kRate = 48000;

// Cola estéreo de un productor y un consumidor, sin bloqueos.
class Ring {
public:
    explicit Ring(size_t frames_pow2) : mask_(frames_pow2 - 1), data_(new float[frames_pow2 * 2]()) {}
    size_t readable() const {
        // Primero r_: desde un tercer hilo, el orden inverso podía dar un número negativo enorme.
        const size_t r = r_.load(std::memory_order_acquire);
        return std::min(w_.load(std::memory_order_acquire) - r, mask_ + 1);
    }
    size_t writable() const { return mask_ + 1 - readable(); }
    size_t write(const float* src, size_t frames) {
        const size_t w = w_.load(std::memory_order_relaxed), n = std::min(frames, writable());
        for (size_t i = 0; i < n; ++i) std::memcpy(&data_[((w + i) & mask_) * 2], src + i * 2, 8);
        w_.store(w + n, std::memory_order_release);
        return n;
    }
    size_t read(float* dst, size_t frames) {
        const size_t r = r_.load(std::memory_order_relaxed), n = std::min(frames, w_.load(std::memory_order_acquire) - r);
        for (size_t i = 0; i < n; ++i) std::memcpy(dst + i * 2, &data_[((r + i) & mask_) * 2], 8);
        r_.store(r + n, std::memory_order_release);
        return n;
    }

private:
    size_t mask_;
    std::unique_ptr<float[]> data_;
    alignas(64) std::atomic<size_t> w_{0};
    alignas(64) std::atomic<size_t> r_{0};
};

// Procesa en el hilo de audio: ganancia, paso bajo de 12 dB/oct, panorama y anchura, todo suavizado.
class SpatialProcessor {
public:
    void set_target(const AcousticTarget& t) { // cualquier hilo
        gain_.store(clamp01(t.gain), std::memory_order_relaxed);
        const auto safe = [](float v, float lo, float hi, float def) { return std::isfinite(v) ? std::clamp(v, lo, hi) : def; };
        cutoff_.store(safe(t.cutoff_hz, 60, 20000, 20000), std::memory_order_relaxed);
        pan_.store(safe(t.pan, -1, 1, 0), std::memory_order_relaxed);
        smooth_.store(safe(t.smooth, 0.02f, 1, 0.06f), std::memory_order_relaxed);
        width_.store(clamp01(t.width), std::memory_order_relaxed);
        bass_.store(clamp01(t.bass), std::memory_order_relaxed);
    }
    void process(float* io, size_t frames, float master);
    float current_gain() const { return level_.load(std::memory_order_relaxed); }

private:
    std::atomic<float> gain_{0}, cutoff_{20000}, pan_{0}, width_{1}, smooth_{0.06f}, bass_{1}, level_{0};
    // Solo hilo de audio:
    float g_ = 0, log_fc_ = 9.9034876f, pan_now_ = 0, width_now_ = 1, last_l_ = 0, last_r_ = 0;
    float bass_now_ = 1, low_[2] = {0, 0};
    float ic1_[2] = {0, 0}, ic2_[2] = {0, 0};
};

} // namespace va
