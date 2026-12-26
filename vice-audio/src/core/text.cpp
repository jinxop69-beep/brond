#include "core/text.h"
#include <chrono>
#include <thread>

namespace va {

std::string trim(std::string_view s) {
    const char* ws = " \t\r\n";
    auto a = s.find_first_not_of(ws);
    if (a == std::string_view::npos) return {};
    return std::string(s.substr(a, s.find_last_not_of(ws) - a + 1));
}

std::string lower_ascii(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return out;
}

static void put(std::string& out, uint32_t c) {
    if (c < 0x80) out += char(c);
    else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    else { out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 63)); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
}

std::string sanitize_utf8(std::string_view s, size_t max_bytes) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        unsigned char b = s[i];
        uint32_t c = 0xFFFD;
        size_t n = 1;
        if (b < 0x80) c = b;
        else {
            size_t need = b >= 0xF0 && b < 0xF5 ? 3 : b >= 0xE0 && b < 0xF0 ? 2 : b >= 0xC2 && b < 0xE0 ? 1 : 0;
            if (need && i + need < s.size() + 0u) {
                uint32_t v = b & (0x3F >> need);
                size_t k = 1;
                for (; k <= need && (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80; ++k) v = v << 6 | (s[i + k] & 63);
                static constexpr uint32_t min[] = {0, 0x80, 0x800, 0x10000};
                if (k > need && v >= min[need] && v <= 0x10FFFF && !(v >= 0xD800 && v < 0xE000)) { c = v; n = need + 1; }
            }
        }
        i += n;
        if (c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0)) c = ' ';
        std::string one;
        put(one, c);
        if (out.size() + one.size() > max_bytes) break;
        out += one;
    }
    return trim(out);
}

std::string latin1_to_utf8(std::string_view s) {
    std::string out;
    for (unsigned char c : s) {
        if (!c) break;
        put(out, c);
    }
    return out;
}

std::string utf16_to_utf8(std::string_view b, bool be) {
    std::string out;
    auto unit = [&](size_t i) { return uint32_t(uint8_t(b[i + (be ? 0 : 1)])) << 8 | uint8_t(b[i + (be ? 1 : 0)]); };
    for (size_t i = 0; i + 1 < b.size(); i += 2) {
        uint32_t c = unit(i);
        if (!c) break;
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < b.size()) {
            uint32_t d = unit(i + 2);
            if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i += 2; }
        }
        if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;
        put(out, c);
    }
    return out;
}

std::filesystem::path path_from_utf8(std::string_view s) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

std::string path_to_utf8(const std::filesystem::path& p) {
    try {
        auto u = p.u8string();
        return std::string(reinterpret_cast<const char*>(u.data()), u.size());
    } catch (...) { // nombre NTFS con sustitutos UTF-16 sueltos
        return "?";
    }
}


bool replace_file(const std::filesystem::path& from, const std::filesystem::path& to) {
    std::error_code ec;
    for (int i = 0; i < 10; ++i) {
        std::filesystem::rename(from, to, ec);
        if (!ec) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::filesystem::remove(from, ec);
    return false;
}
} // namespace va
