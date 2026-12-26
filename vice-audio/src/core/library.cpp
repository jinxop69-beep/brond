#include "core/library.h"
#include "core/text.h"
#include <cstring>
#include <map>
#include <fstream>
#include <numeric>
#include <unordered_map>

namespace va {
namespace fs = std::filesystem;

bool is_supported_audio(const fs::path& p) {
    const std::string e = lower_ascii(path_to_utf8(p.extension()));
    return e == ".mp3" || e == ".flac" || e == ".wav" || e == ".ogg";
}

namespace {
constexpr size_t kMaxHeader = 1 << 20; // un megabyte basta: las carátulas se saltan

uint32_t be32(const char* p) { auto u = reinterpret_cast<const uint8_t*>(p); return uint32_t(u[0]) << 24 | u[1] << 16 | u[2] << 8 | u[3]; }
uint32_t be24(const char* p) { auto u = reinterpret_cast<const uint8_t*>(p); return uint32_t(u[0]) << 16 | u[1] << 8 | u[2]; }
uint32_t le32(const char* p) { auto u = reinterpret_cast<const uint8_t*>(p); return uint32_t(u[3]) << 24 | u[2] << 16 | u[1] << 8 | u[0]; }
uint32_t syncsafe(const char* p) { auto u = reinterpret_cast<const uint8_t*>(p); return uint32_t(u[0] & 127) << 21 | (u[1] & 127) << 14 | (u[2] & 127) << 7 | (u[3] & 127); }

std::string id3_text(std::string_view f) {
    if (f.empty()) return {};
    const char enc = f[0];
    f.remove_prefix(1);
    std::string s;
    if (enc == 0) s = latin1_to_utf8(f);
    else if (enc == 1) {
        bool be = f.size() >= 2 && uint8_t(f[0]) == 0xFE && uint8_t(f[1]) == 0xFF;
        if (f.size() >= 2 && (be || (uint8_t(f[0]) == 0xFF && uint8_t(f[1]) == 0xFE))) f.remove_prefix(2);
        s = utf16_to_utf8(f, be);
    } else if (enc == 2) s = utf16_to_utf8(f, true);
    else s = std::string(f.substr(0, f.find('\0')));
    return sanitize_utf8(s);
}

void parse_id3v2(std::ifstream& in, TrackInfo& t) {
    char h[10];
    in.seekg(0);
    if (!in.read(h, 10) || std::memcmp(h, "ID3", 3) != 0) { in.clear(); return; }
    const int ver = h[3];
    if (ver < 2 || ver > 4) return;
    const uint64_t end = 10ull + syncsafe(h + 6);
    uint64_t at = 10;
    if ((h[5] & 0x40) && ver >= 3) { // cabecera extendida
        char x[4];
        if (!in.read(x, 4)) return;
        at += ver == 4 ? std::max<uint32_t>(syncsafe(x), 6) : 4ull + be32(x);
    }
    const size_t hs = ver == 2 ? 6 : 10;
    for (int n = 0; n < 512 && at + hs <= end; ++n) { // salta por tamaño: no lee carátulas
        in.clear();
        in.seekg(std::streamoff(at));
        if (!in.read(h, std::streamsize(hs)) || h[0] == 0) break;
        const uint32_t size = ver == 2 ? be24(h + 3) : ver == 4 ? syncsafe(h + 4) : be32(h + 4);
        if (size == 0 || at + hs + size > end) break;
        const std::string_view id(h, ver == 2 ? 3 : 4);
        const bool title = id == "TIT2" || id == "TT2", artist = id == "TPE1" || id == "TP1", album = id == "TALB" || id == "TAL";
        if ((title || artist || album) && size < 65536) {
            std::string body(size, '\0');
            if (!in.read(body.data(), size)) break;
            (title ? t.title : artist ? t.artist : t.album) = id3_text(body);
        }
        if (!t.title.empty() && !t.artist.empty() && !t.album.empty()) break;
        at += hs + size;
    }
}

void parse_id3v1(std::ifstream& in, TrackInfo& t) {
    char b[128];
    in.clear();
    in.seekg(-128, std::ios::end);
    if (!in.read(b, 128) || std::memcmp(b, "TAG", 3) != 0) return;
    if (t.title.empty()) t.title = sanitize_utf8(latin1_to_utf8({b + 3, 30}));
    if (t.artist.empty()) t.artist = sanitize_utf8(latin1_to_utf8({b + 33, 30}));
    if (t.album.empty()) t.album = sanitize_utf8(latin1_to_utf8({b + 63, 30}));
}

void vorbis_comment(std::string_view d, TrackInfo& t) {
    if (d.size() < 8) return;
    size_t at = 4 + size_t(le32(d.data()));
    if (at > d.size() || d.size() - at < 4) return;
    uint32_t count = le32(d.data() + at);
    at += 4;
    for (uint32_t i = 0; i < count && i < 1024 && d.size() - at >= 4; ++i) {
        const size_t n = le32(d.data() + at);
        at += 4;
        if (n > d.size() - at) return;
        const std::string_view kv = d.substr(at, n);
        at += n;
        const auto eq = kv.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string k = lower_ascii(kv.substr(0, eq));
        if (k == "title" && t.title.empty()) t.title = sanitize_utf8(kv.substr(eq + 1));
        if (k == "album" && t.album.empty()) t.album = sanitize_utf8(kv.substr(eq + 1));
        if (k == "artist" && t.artist.empty()) t.artist = sanitize_utf8(kv.substr(eq + 1));
    }
}

void parse_flac(std::ifstream& in, TrackInfo& t) {
    char h[4];
    in.clear();
    in.seekg(0);
    if (!in.read(h, 4) || std::memcmp(h, "fLaC", 4) != 0) return;
    for (int n = 0; n < 128 && in.read(h, 4); ++n) {
        const uint32_t size = be24(h + 1);
        if ((h[0] & 127) == 4 && size <= kMaxHeader) {
            std::string d(size, '\0');
            if (in.read(d.data(), size)) vorbis_comment(d, t);
            return;
        }
        if (h[0] & 0x80) return;
        in.seekg(size, std::ios::cur);
    }
}

void parse_ogg(std::ifstream& in, TrackInfo& t) {
    in.clear();
    in.seekg(0);
    std::string packet;
    int packets = 0;
    char h[27], seg[255];
    // El segundo paquete es el de comentarios; puede ocupar varias páginas.
    for (int page = 0; page < 64 && in.read(h, 27) && std::memcmp(h, "OggS", 4) == 0; ++page) {
        const int n = uint8_t(h[26]);
        if (!in.read(seg, n)) return;
        for (int i = 0; i < n; ++i) {
            const size_t len = uint8_t(seg[i]), old = packet.size();
            packet.resize(old + len);
            if (len && !in.read(packet.data() + old, std::streamsize(len))) return;
            if (len == 255) continue;
            if (++packets == 2) {
                if (packet.size() > 7 && packet.compare(0, 7, "\x03vorbis") == 0) vorbis_comment(std::string_view(packet).substr(7), t);
                return;
            }
            packet.clear();
        }
        if (packet.size() > kMaxHeader) return;
    }
}
} // namespace

TrackInfo read_tags(const fs::path& p) noexcept {
    TrackInfo t;
    try {
        std::ifstream in(p, std::ios::binary);
        const std::string e = lower_ascii(path_to_utf8(p.extension()));
        if (in) {
            if (e == ".mp3") { parse_id3v2(in, t); if (t.title.empty()) parse_id3v1(in, t); }
            else if (e == ".flac") parse_flac(in, t);
            else if (e == ".ogg") parse_ogg(in, t);
        }
        if (t.title.empty()) { // "Artista - Título.ext"
            std::string s = path_to_utf8(p.stem());
            if (auto d = s.find(" - "); d != std::string::npos) {
                if (t.artist.empty()) t.artist = sanitize_utf8(std::string_view(s).substr(0, d));
                s = s.substr(d + 3);
            }
            t.title = sanitize_utf8(s);
        }
    } catch (...) {
    }
    return t;
}

// Muestras totales según la última página del contenedor.
static double ogg_duration(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::string b(4096, '\0');
    in.read(b.data(), std::streamsize(b.size()));
    b.resize(size_t(in.gcount()));
    const size_t id = b.find("\x01vorbis");
    if (id == std::string::npos || id + 16 > b.size()) return 0;
    const uint32_t rate = le32(b.data() + id + 12);
    in.clear();
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg(), from = std::max<std::streamoff>(0, size - 65536 - 27);
    in.seekg(from);
    b.assign(size_t(size - from), '\0');
    if (!rate || !in.read(b.data(), std::streamsize(b.size()))) return 0;
    const size_t last = b.rfind("OggS");
    if (last == std::string::npos || last + 14 > b.size()) return 0;
    const uint64_t n = uint64_t(le32(b.data() + last + 10)) << 32 | le32(b.data() + last + 6);
    return n > uint64_t(rate) * 360000 ? 0 : double(n) / rate;
}

double estimate_duration(const fs::path& p) noexcept {
    try {
        if (lower_ascii(path_to_utf8(p.extension())) == ".ogg") return ogg_duration(p);
        if (lower_ascii(path_to_utf8(p.extension())) != ".mp3") return 0;
        std::ifstream in(p, std::ios::binary);
        char h[10];
        uint64_t start = 0;
        if (!in.read(h, 10)) return 0;
        if (std::memcmp(h, "ID3", 3) == 0) start = 10ull + syncsafe(h + 6) + (h[5] & 0x10 ? 10 : 0);
        std::error_code ec;
        const uint64_t total = fs::file_size(p, ec);
        if (ec || start >= total) return 0;
        std::string b(8192, '\0');
        in.seekg(std::streamoff(start));
        in.read(b.data(), std::streamsize(b.size()));
        b.resize(size_t(in.gcount()));
        static constexpr int br1[] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
        static constexpr int br2[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
        static constexpr int sr[] = {44100, 48000, 32000};
        for (size_t i = 0; i + 200 < b.size(); ++i) {
            const uint8_t x = uint8_t(b[i + 1]), y = uint8_t(b[i + 2]);
            const int ver = x >> 3 & 3, bi = y >> 4, si = y >> 2 & 3; // ver: 3=MPEG1 2=MPEG2 0=MPEG2.5
            if (uint8_t(b[i]) != 0xFF || (x & 0xE0) != 0xE0 || ver == 1 || (x >> 1 & 3) != 1 || bi == 0 || bi == 15 || si == 3) continue;
            const int rate = sr[si] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
            const int kbps = (ver == 3 ? br1 : br2)[bi], samples = ver == 3 ? 1152 : 576;
            const bool mono = uint8_t(b[i + 3]) >> 6 == 3;
            const size_t xing = i + 4 + (ver == 3 ? (mono ? 17 : 32) : (mono ? 9 : 17));
            const std::string_view tag(b.data() + xing, 4);
            if ((tag == "Xing" || tag == "Info") && (b[xing + 7] & 1)) return double(be32(b.data() + xing + 8)) * samples / rate;
            return double(total - start - i) * 8 / (kbps * 1000.0);
        }
    } catch (...) {
    }
    return 0;
}

std::vector<Track> scan_library(const fs::path& dir, const std::atomic<bool>& cancel, size_t max_tracks) {
    std::vector<Track> out;
    try {
        std::error_code ec;
        fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
        while (!ec && it != end && out.size() < max_tracks && !cancel) {
            std::error_code e2;
            if (it->is_regular_file(e2) && !it->is_symlink(e2) && is_supported_audio(it->path())) out.push_back({it->path(), {}});
            it.increment(ec);
        }
        std::sort(out.begin(), out.end(), [](const Track& a, const Track& b) { return a.path < b.path; });
        for (auto& t : out) {
            if (cancel) break;
            t.info = read_tags(t.path);
        }
    } catch (...) {
    }
    return out;
}

// Clave para comparar rutas: normalizada y, en Windows, sin distinguir mayúsculas ASCII.
static std::string path_key(const fs::path& p) {
    std::string s = path_to_utf8(p.lexically_normal());
    std::replace(s.begin(), s.end(), '\\', '/');
#ifdef _WIN32
    s = lower_ascii(s);
#endif
    return s;
}

constexpr size_t kMaxList = 4 << 20; // 4 MB: unas 40 000 canciones

static std::vector<std::string> read_lines(const fs::path& file) {
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    std::vector<std::string> out;
    if (ec || size > kMaxList) return out;
    std::ifstream in(file, std::ios::binary);
    std::string s(size_t(size), '\0');
    in.read(s.data(), std::streamsize(s.size()));
    s.resize(size_t(in.gcount()));
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);
    for (size_t at = 0; at < s.size();) {
        const size_t nl = std::min(s.find('\n', at), s.size());
        std::string l = s.substr(at, nl - at);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (sanitize_utf8(l, l.size() * 3) != l) l = latin1_to_utf8(l); // .m3u antiguo
        out.push_back(std::move(l));
        at = nl + 1;
    }
    return out;
}

static bool write_lines(const fs::path& file, const std::vector<std::string>& lines) {
    fs::path tmp = file;
    tmp += ".tmp";
    std::error_code ec;
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        for (auto& l : lines) o << l << "\r\n";
        o.flush();
        if (!o) { o.close(); fs::remove(tmp, ec); return false; }
    }
    return replace_file(tmp, file);
}

static fs::path entry_path(const std::string& raw, const fs::path& file, const fs::path& root) {
    std::string l = trim(raw);
    if (l.empty() || l[0] == '#' || l.find("://") != std::string::npos) return {};
#ifndef _WIN32
    std::replace(l.begin(), l.end(), '\\', '/');
#endif
    fs::path p = path_from_utf8(l);
    if (!p.is_absolute()) p = file.parent_path() / p;
    // Abrir una ruta de red envía credenciales de Windows a ese equipo: solo si la música ya está ahí.
    const std::string r = path_key(p.root_name()), own = path_key(root.root_name());
    const auto net = [](const std::string& x) { return x.compare(0, 2, "\\\\") == 0 || x.compare(0, 2, "//") == 0; };
    if ((net(l) || net(r)) && (!net(own) || r != own)) return {};
    return is_supported_audio(p) ? p.lexically_normal() : fs::path{};
}

std::vector<fs::path> read_m3u(const fs::path& file, const fs::path& root) {
    std::vector<fs::path> out;
    for (auto& l : read_lines(file)) {
        if (out.size() >= 20000) break;
        try {
            if (auto p = entry_path(l, file, root); !p.empty()) out.push_back(std::move(p));
        } catch (...) { // una línea ilegible no invalida la lista
        }
    }
    return out;
}

bool m3u_add(const fs::path& file, const Track& t) {
    try {
        std::error_code ec;
        std::vector<std::string> lines;
        if (fs::exists(file, ec)) {
            if (fs::file_size(file, ec) > kMaxList || ec) return false; // demasiado grande: no se reescribe a medias
            lines = read_lines(file);
        } else lines.push_back("#EXTM3U");
        fs::path rel = t.path.lexically_relative(file.parent_path());
        if (rel.empty() || *rel.begin() == "..") rel = t.path;
        lines.push_back("#EXTINF:-1," + (t.info.artist.empty() ? "" : t.info.artist + " - ") + t.info.title);
        lines.push_back(path_to_utf8(rel));
        return write_lines(file, lines);
    } catch (...) { return false; }
}

bool m3u_remove(const fs::path& file, const fs::path& track) {
    try {
        const std::string key = path_key(track);
        std::vector<std::string> out;
        bool found = false;
        for (auto& l : read_lines(file)) {
            const auto p = entry_path(l, file, file);
            if (!p.empty() && path_key(p) == key) {
                found = true;
                if (!out.empty() && out.back().compare(0, 8, "#EXTINF:") == 0) out.pop_back();
            } else out.push_back(std::move(l));
        }
        return found && write_lines(file, out);
    } catch (...) { return false; }
}

fs::path free_list_name(const fs::path& dir) {
    std::error_code ec;
    for (int i = 1; i < 1000; ++i)
        if (auto p = dir / ("Lista " + std::to_string(i) + ".m3u8"); !fs::exists(p, ec)) return p;
    return {};
}

Library load_library(const fs::path& dir, const std::atomic<bool>& cancel) {
    Library lib;
    lib.tracks = scan_library(dir, cancel);
    std::unordered_map<std::string, size_t> index;
    TrackList all;
    all.name = "Toda la música";
    std::map<std::string, std::vector<size_t>> folders;
    for (size_t i = 0; i < lib.tracks.size(); ++i) {
        lib.tracks[i].id = i;
        index.emplace(path_key(lib.tracks[i].path), i);
        all.items.push_back(i);
        const auto rel = lib.tracks[i].path.lexically_relative(dir);
        if (std::distance(rel.begin(), rel.end()) > 1) folders[path_to_utf8(*rel.begin())].push_back(i);
    }
    lib.lists.push_back(std::move(all));
    for (auto& [n, v] : folders) lib.lists.push_back({sanitize_utf8(n, 120), {}, std::move(v), false});
    try {
        std::error_code ec;
        std::vector<fs::path> files;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end && files.size() < 200; it.increment(ec)) {
            const std::string e = lower_ascii(path_to_utf8(it->path().extension()));
            std::error_code e2;
            if ((e == ".m3u" || e == ".m3u8") && it->is_regular_file(e2) && !it->is_symlink(e2)) files.push_back(it->path());
        }
        std::sort(files.begin(), files.end());
        for (auto& f : files) {
            if (cancel) break;
            TrackList l;
            l.name = sanitize_utf8(path_to_utf8(f.stem()), 120);
            while (std::any_of(lib.lists.begin(), lib.lists.end(), [&](auto& x) { return x.name == l.name; })) l.name += " (lista)";
            l.file = f;
            l.editable = lower_ascii(path_to_utf8(f.extension())) == ".m3u8";
            for (auto& p : read_m3u(f, dir)) {
                if (cancel) break;
                auto [it, fresh] = index.emplace(path_key(p), lib.tracks.size());
                if (fresh) { // canción propia fuera de la carpeta de música
                    std::error_code e2;
                    if (!fs::is_regular_file(p, e2)) { index.erase(it); continue; }
                    lib.tracks.push_back({p, read_tags(p), lib.tracks.size()});
                }
                l.items.push_back(it->second);
            }
            lib.lists.push_back(std::move(l));
        }
    } catch (...) {
    }
    return lib;
}

void Playlist::set_tracks(std::vector<Track> tracks) {
    const Track* cur = current();
    size_t keep = SIZE_MAX;
    if (cur)
        for (size_t i = 0; i < tracks.size(); ++i)
            if (tracks[i].path == cur->path) { keep = i; break; }
    tracks_ = std::move(tracks);
    rebuild(keep);
}

void Playlist::set_shuffle(bool on) {
    if (on == shuffle_) return;
    shuffle_ = on;
    rebuild(order_.empty() ? SIZE_MAX : order_[pos_]);
}

void Playlist::rebuild(size_t keep) {
    order_.resize(tracks_.size());
    std::iota(order_.begin(), order_.end(), size_t{0});
    pos_ = 0;
    if (shuffle_) std::shuffle(order_.begin(), order_.end(), rng_);
    if (keep < order_.size()) {
        auto it = std::find(order_.begin(), order_.end(), keep);
        if (shuffle_) std::iter_swap(order_.begin(), it); // la actual pasa a ser la primera
        else pos_ = size_t(it - order_.begin());
    }
}

const Track* Playlist::current() const { return order_.empty() ? nullptr : &tracks_[order_[pos_]]; }

const Track* Playlist::next() {
    if (order_.empty()) return nullptr;
    if (++pos_ >= order_.size()) {
        const size_t last = order_.back();
        pos_ = 0;
        if (shuffle_ && order_.size() > 1) {
            std::shuffle(order_.begin(), order_.end(), rng_);
            if (order_[0] == last) std::swap(order_[0], order_.back()); // sin repetir seguida
        }
    }
    return current();
}

const Track* Playlist::prev() {
    if (order_.empty()) return nullptr;
    pos_ = pos_ ? pos_ - 1 : order_.size() - 1;
    return current();
}

} // namespace va
