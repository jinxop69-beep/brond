#pragma once
// Lo que otros mods pueden ver y pedir. Ellos llaman desde cualquier hilo; App lo atiende en el suyo.
#ifndef VICE_MUSIC_NO_CLIENT
#define VICE_MUSIC_NO_CLIENT
#endif
#include <vice_music_api.h>
#include <chrono>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace va {

class Interop {
public:
    struct Order { uint32_t command; double value; };
    static constexpr uint32_t kMaxQuiet = 30000, kMaxHost = 10000;

    // Vice Music
    void open(bool share, bool control);
    void close(); // a partir de aquí todo responde NOT_RUNNING
    void publish(const vice_music_state_v1& s);
    std::optional<Order> take();
    float quiet_level();
    bool hosted();

    // Otros mods
    int32_t state(vice_music_state_v1* out) noexcept;
    int32_t command(const char* client, uint32_t command, double value) noexcept;
    int32_t quiet(const char* client, float level, uint32_t ms) noexcept;
    int32_t host_ui(const char* client, uint32_t ms) noexcept;

private:
    using Clock = std::chrono::steady_clock;
    struct Lease { std::string who; float level; Clock::time_point until; };
    int32_t gate(const char* client, std::string& who) const; // con el cerrojo puesto
    void expire();

    std::mutex mu_;
    bool open_ = false, share_ = false, control_ = false;
    vice_music_state_v1 state_{};
    Clock::time_point at_{};
    std::deque<Order> orders_;
    std::vector<Lease> quiet_;
    std::optional<Lease> host_;
};

// Copia un texto UTF-8 sin partir un carácter y siempre con el cero final.
void copy_text(char* out, size_t size, std::string_view text);

} // namespace va
