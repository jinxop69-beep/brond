#include "core/interop.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace va {

void copy_text(char* out, size_t size, std::string_view t) {
    size_t n = std::min(t.size(), size - 1);
    if (n < t.size()) while (n && (uint8_t(t[n]) & 0xC0) == 0x80) --n;
    std::memcpy(out, t.data(), n);
    std::memset(out + n, 0, size - n);
}

void Interop::open(bool share, bool control) {
    std::lock_guard l(mu_);
    open_ = true;
    share_ = share;
    control_ = control;
    state_ = {};
    state_.volume = -1;
    at_ = Clock::now();
}

void Interop::close() {
    std::lock_guard l(mu_);
    open_ = false;
    orders_.clear();
    quiet_.clear();
    host_.reset();
}

void Interop::publish(const vice_music_state_v1& s) {
    std::lock_guard l(mu_);
    state_ = s;
    at_ = Clock::now();
}

std::optional<Interop::Order> Interop::take() {
    std::lock_guard l(mu_);
    if (orders_.empty()) return std::nullopt;
    const Order o = orders_.front();
    orders_.pop_front();
    return o;
}

void Interop::expire() {
    const auto now = Clock::now();
    std::erase_if(quiet_, [&](const Lease& q) { return q.until <= now; });
    if (host_ && host_->until <= now) host_.reset();
}

float Interop::quiet_level() {
    std::lock_guard l(mu_);
    if (quiet_.empty()) return 1;
    expire();
    float v = 1;
    for (auto& q : quiet_) v = std::min(v, q.level);
    return v;
}

bool Interop::hosted() {
    std::lock_guard l(mu_);
    if (host_) expire();
    return host_.has_value();
}

int32_t Interop::gate(const char* client, std::string& who) const {
    if (!open_) return VICE_MUSIC_NOT_RUNNING;
    if (!control_) return VICE_MUSIC_DENIED;
    if (!client) return VICE_MUSIC_BAD_ARGUMENT;
    size_t n = 0;
    for (; n < 32 && client[n]; ++n) if (client[n] < 32 || client[n] > 126) return VICE_MUSIC_BAD_ARGUMENT;
    if (n == 0 || n == 32) return VICE_MUSIC_BAD_ARGUMENT;
    who.assign(client, n);
    return VICE_MUSIC_OK;
}

int32_t Interop::state(vice_music_state_v1* out) noexcept {
    if (!out || out->size < sizeof *out) return VICE_MUSIC_BAD_ARGUMENT;
    try {
        std::lock_guard l(mu_);
        if (!open_) return VICE_MUSIC_NOT_RUNNING;
        if (!share_) return VICE_MUSIC_DENIED;
        const uint32_t size = out->size;
        *out = state_;
        out->size = size;
        const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - at_).count();
        out->age_ms = uint32_t(std::clamp<long long>(age, 0, UINT32_MAX));
        if (age > 1500) out->flags |= VICE_MUSIC_GAME_STOPPED;
        if (!control_) out->can = 0;
        return VICE_MUSIC_OK;
    } catch (...) { return VICE_MUSIC_BUSY; }
}

int32_t Interop::command(const char* client, uint32_t c, double v) noexcept {
    try {
        std::lock_guard l(mu_);
        std::string who;
        if (const int32_t r = gate(client, who)) return r;
        if (c > VICE_MUSIC_CLOSE_UI) return VICE_MUSIC_BAD_ARGUMENT;
        const bool flag = c == VICE_MUSIC_SET_STATION || c == VICE_MUSIC_SET_SOURCE;
        if ((flag && v != 0 && v != 1) || (c == VICE_MUSIC_SET_VOLUME && !(v >= 0 && v <= 1)) || (c == VICE_MUSIC_SEEK && !(v >= 0 && v <= 1e6)))
            return VICE_MUSIC_BAD_ARGUMENT;
        if (Clock::now() - at_ > std::chrono::milliseconds(1500)) return VICE_MUSIC_UNAVAILABLE; // juego en pausa: no se guarda para luego
        if (!(state_.can >> c & 1)) return VICE_MUSIC_UNAVAILABLE;
        if (orders_.size() >= 16) return VICE_MUSIC_BUSY;
        orders_.push_back({c, v});
        return VICE_MUSIC_OK;
    } catch (...) { return VICE_MUSIC_BUSY; }
}

int32_t Interop::quiet(const char* client, float level, uint32_t ms) noexcept {
    try {
        std::lock_guard l(mu_);
        std::string who;
        if (const int32_t r = gate(client, who)) return r;
        if (!(level >= 0 && level <= 1)) return VICE_MUSIC_BAD_ARGUMENT;
        expire();
        std::erase_if(quiet_, [&](const Lease& q) { return q.who == who; });
        if (!ms) return VICE_MUSIC_OK;
        if (quiet_.size() >= 16) return VICE_MUSIC_BUSY;
        quiet_.push_back({std::move(who), level, Clock::now() + std::chrono::milliseconds(std::min(ms, kMaxQuiet))});
        return VICE_MUSIC_OK;
    } catch (...) { return VICE_MUSIC_BUSY; }
}

int32_t Interop::host_ui(const char* client, uint32_t ms) noexcept {
    try {
        std::lock_guard l(mu_);
        std::string who;
        if (const int32_t r = gate(client, who)) return r;
        expire();
        if (host_ && host_->who != who) return VICE_MUSIC_BUSY; // ya la muestra otro
        if (!ms) host_.reset();
        else host_ = Lease{std::move(who), 1, Clock::now() + std::chrono::milliseconds(std::min(ms, kMaxHost))};
        return VICE_MUSIC_OK;
    } catch (...) { return VICE_MUSIC_BUSY; }
}

} // namespace va
