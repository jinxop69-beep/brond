#pragma once
#include <cstdint>
#include <string_view>

namespace va {
constexpr uint32_t joaat(std::string_view s) {
    uint32_t h = 0;
    for (char c : s) { h += uint8_t(c >= 'A' && c <= 'Z' ? c + 32 : c); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}
} // namespace va
