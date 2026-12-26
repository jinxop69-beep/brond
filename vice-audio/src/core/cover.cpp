#include "core/cover.h"
#include "core/text.h"
#include <cstring>
#include <fstream>

namespace va {
namespace fs = std::filesystem;
namespace {
uint32_t be(const uint8_t* p, int n) { uint32_t v = 0; for (int i = 0; i < n; ++i) v = v << 8 | p[i]; return v; }
uint32_t syncsafe(const uint8_t* p) { return uint32_t(p[0] & 127) << 21 | (p[1] & 127) << 14 | (p[2] & 127) << 7 | (p[3] & 127); }

bool read_at(std::ifstream& in, uint64_t at, uint8_t* out, size_t n) {
    in.clear();
    in.seekg(std::streamoff(at));
    return bool(in.read(reinterpret_cast<char*>(out), std::streamsize(n)));
}

// Descripción de APIC terminada en cero: un byte en Latin-1 y UTF-8, dos en UTF-16.
size_t skip_text(const std::vector<uint8_t>& d, size_t at, int enc) {
    if (enc == 1 || enc == 2) {
        for (; at + 1 < d.size(); at += 2) if (!d[at] && !d[at + 1]) return at + 2;
    } else for (; at < d.size(); ++at) if (!d[at]) return at + 1;
    return d.size();
}

Cover from_id3(std::ifstream& in) {
    uint8_t h[10];
    if (!read_at(in, 0, h, 10) || std::memcmp(h, "ID3", 3) != 0) return nullptr;
    const int ver = h[3];
    if (ver < 2 || ver > 4 || (h[5] & 0x80)) return nullptr; // con "unsynchronisation" los bytes no son los de la imagen
    const uint64_t end = 10ull + syncsafe(h + 6);
    uint64_t at = 10;
    if ((h[5] & 0x40) && ver >= 3) {
        if (!read_at(in, 10, h, 4)) return nullptr;
        at += ver == 4 ? std::max<uint32_t>(syncsafe(h), 6) : 4ull + be(h, 4);
    }
    const size_t hs = ver == 2 ? 6 : 10;
    Cover any;
    for (int n = 0; n < 512 && at + hs <= end; ++n) {
        if (!read_at(in, at, h, hs) || !h[0]) break;
        const uint32_t size = ver == 2 ? be(h + 3, 3) : ver == 4 ? syncsafe(h + 4) : be(h + 4, 4);
        if (!size || at + hs + size > end) break;
        const bool plain = ver == 2 || !(h[9] & 0xFF); // ni comprimida ni cifrada
        if (plain && size <= kMaxCover + 1024 && std::memcmp(h, ver == 2 ? "PIC" : "APIC", ver == 2 ? 3 : 4) == 0) {
            std::vector<uint8_t> d(size);
            if (!read_at(in, at + hs, d.data(), size)) break;
            size_t p = ver == 2 ? 4 : skip_text(d, 1, 0); // formato o tipo MIME
            if (p < d.size()) {
                const bool front = d[p] == 3;
                p = skip_text(d, p + 1, d[0]);
                if (auto c = make_cover({d.begin() + std::ptrdiff_t(p), d.end()})) {
                    if (front) return c;
                    if (!any) any = std::move(c);
                }
            }
        }
        at += hs + size;
    }
    return any;
}

Cover from_flac(std::ifstream& in) {
    uint8_t h[4];
    if (!read_at(in, 0, h, 4) || std::memcmp(h, "fLaC", 4) != 0) return nullptr;
    uint64_t at = 4;
    Cover any;
    for (int n = 0; n < 128 && read_at(in, at, h, 4); ++n) {
        const uint32_t size = be(h + 1, 3);
        const bool last = h[0] & 0x80;
        if ((h[0] & 127) == 6 && size >= 32 && size <= kMaxCover + 4096) {
            std::vector<uint8_t> d(size);
            if (!read_at(in, at + 4, d.data(), size)) break;
            size_t p = 4;
            bool ok = true;
            for (int i = 0; i < 2 && ok; ++i) { // tipo MIME y descripción
                ok = p + 4 <= d.size() && be(&d[p], 4) <= d.size() - p - 4;
                if (ok) p += 4 + be(&d[p], 4);
            }
            if (ok && p + 20 <= d.size()) {
                const uint32_t len = be(&d[p + 16], 4);
                p += 20;
                if (len <= d.size() - p)
                    if (auto c = make_cover({d.begin() + std::ptrdiff_t(p), d.begin() + std::ptrdiff_t(p + len)})) {
                        if (be(d.data(), 4) == 3) return c;
                        if (!any) any = std::move(c);
                    }
            }
        }
        if (last) break;
        at += 4ull + size;
    }
    return any;
}
} // namespace

CoverSize cover_size(const uint8_t* d, size_t n) {
    CoverSize s;
    if (n >= 24 && std::memcmp(d, "\x89PNG\r\n\x1a\n", 8) == 0 && std::memcmp(d + 12, "IHDR", 4) == 0) s = {int(be(d + 16, 4) & 0x7FFFFFFF), int(be(d + 20, 4) & 0x7FFFFFFF)};
    else if (n >= 4 && d[0] == 0xFF && d[1] == 0xD8)
        for (size_t p = 2; p + 9 < n && d[p] == 0xFF;) {
            const uint8_t m = d[p + 1];
            if (m == 0xFF) { ++p; continue; }
            if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) { s = {int(be(d + p + 7, 2)), int(be(d + p + 5, 2))}; break; }
            p += 2 + std::max<uint32_t>(be(d + p + 2, 2), 2);
        }
    return s.w > 0 && s.h > 0 && s.w <= 4096 && s.h <= 4096 ? s : CoverSize{};
}

Cover make_cover(std::vector<uint8_t> b) {
    if (b.size() > kMaxCover || !cover_size(b.data(), b.size()).w) return nullptr;
    return std::make_shared<const std::vector<uint8_t>>(std::move(b));
}

Cover read_cover(const fs::path& track) noexcept {
    try {
        {
            std::ifstream in(track, std::ios::binary);
            const std::string e = lower_ascii(path_to_utf8(track.extension()));
            Cover c = !in ? nullptr : e == ".mp3" ? from_id3(in) : e == ".flac" ? from_flac(in) : nullptr;
            if (c) return c;
        }
        for (const char* n : {"cover", "folder", "front"})
            for (const char* e : {".jpg", ".jpeg", ".png"}) {
                const fs::path f = track.parent_path() / (std::string(n) + e);
                std::error_code ec;
                const auto size = fs::file_size(f, ec);
                if (ec || size == 0 || size > kMaxCover) continue;
                std::vector<uint8_t> b(static_cast<size_t>(size));
                std::ifstream in(f, std::ios::binary);
                if (in && read_at(in, 0, b.data(), b.size()))
                    if (auto c = make_cover(std::move(b))) return c;
            }
    } catch (...) {
    }
    return nullptr;
}
} // namespace va
