#include "core/library.h"
#include "core/text.h"
#include <cstring>
#include <charconv>
#include <fstream>
#include <map>
#include <numeric>
#include <utility>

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

int track_number(std::string_view s) { // "3", "03/12"
    int n = 0;
    std::from_chars(s.data(), s.data() + s.size(), n);
    return n > 0 && n < 10000 ? n : 0;
}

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
        const bool title = id == "TIT2" || id == "TT2", artist = id == "TPE1" || id == "TP1", album = id == "TALB" || id == "TAL", number = id == "TRCK" || id == "TRK";
        if ((title || artist || album || number) && size < 65536) {
            std::string body(size, '\0');
            if (!in.read(body.data(), size)) break;
            if (number) t.number = track_number(id3_text(body));
            else (title ? t.title : artist ? t.artist : t.album) = id3_text(body);
        }
        if (!t.title.empty() && !t.artist.empty() && !t.album.empty() && t.number) break;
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
        if (k == "tracknumber" && !t.number) t.number = track_number(kv.substr(eq + 1));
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

// Clave para comparar rutas: normalizada y, en Windows, sin distinguir mayúsculas ASCII.
static std::string path_key(const fs::path& p) {
    std::string s = path_to_utf8(p.lexically_normal());
    std::replace(s.begin(), s.end(), '\\', '/');
#ifdef _WIN32
    s = lower_ascii(s);
#endif
    return s;
}

static int64_t stamp_of(const fs::path& p) {
    std::error_code a, b;
    const auto t = fs::last_write_time(p, a);
    const auto n = fs::file_size(p, b);
    return a || b ? 0 : int64_t(t.time_since_epoch().count()) ^ int64_t(uint64_t(n) << 40 | uint64_t(n) >> 24);
}

static Track make_track(fs::path p, const Library* before) {
    Track t;
    t.stamp = stamp_of(p);
    const size_t old = before ? before->find(p) : kNone;
    if (old != kNone && t.stamp && before->tracks[old].stamp == t.stamp) {
        t.info = before->tracks[old].info;
        t.words = before->tracks[old].words;
    } else {
        t.info = read_tags(p);
        t.words = fold(t.info.title) + '\n' + fold(t.info.artist) + '\n' + fold(t.info.album);
    }
    t.path = std::move(p);
    return t;
}

std::vector<Track> scan_library(const fs::path& dir, const std::atomic<bool>& cancel, const Library* before, size_t max_tracks) {
    std::vector<Track> out;
    try {
        std::vector<fs::path> files;
        std::error_code ec;
        fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
        while (!ec && it != end && files.size() < max_tracks && !cancel) {
            std::error_code e2;
            if (it->is_regular_file(e2) && !it->is_symlink(e2) && is_supported_audio(it->path())) files.push_back(it->path());
            it.increment(ec);
        }
        std::sort(files.begin(), files.end());
        out.reserve(files.size());
        for (auto& f : files) {
            if (cancel) break;
            out.push_back(make_track(std::move(f), before));
        }
    } catch (...) {
    }
    return out;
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
        std::string plain = l; // un tabulador es válido, aunque no se pueda mostrar
        for (char& c : plain) if (uint8_t(c) < 32 || c == 127) c = ' ';
        if (sanitize_utf8(plain, plain.size() * 3) != plain) l = latin1_to_utf8(l); // .m3u antiguo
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

bool m3u_create(const fs::path& file) {
    try {
        std::error_code ec;
        return !fs::exists(file, ec) && write_lines(file, {"#EXTM3U"});
    } catch (...) { return false; }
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

bool m3u_move(const fs::path& file, const fs::path& track, int dir) {
    try {
        std::error_code ec;
        if (fs::file_size(file, ec) > kMaxList || ec) return false;
        // Cada canción se mueve con las líneas de comentario que la preceden.
        struct Block { std::vector<std::string> lines; std::string key; };
        std::vector<Block> blocks;
        std::vector<std::string> head, open;
        for (auto& l : read_lines(file)) {
            const auto p = entry_path(l, file, file);
            if (p.empty() && blocks.empty() && open.empty() && l.compare(0, 8, "#EXTINF:") != 0) { head.push_back(std::move(l)); continue; }
            open.push_back(std::move(l));
            if (!p.empty()) blocks.push_back({std::exchange(open, {}), path_key(p)});
        }
        const std::string key = path_key(track);
        const auto at = std::find_if(blocks.begin(), blocks.end(), [&](auto& b) { return b.key == key; });
        if (at == blocks.end() || (dir < 0 ? at == blocks.begin() : at + 1 == blocks.end())) return false;
        std::iter_swap(at, dir < 0 ? at - 1 : at + 1);
        for (auto& b : blocks) std::move(b.lines.begin(), b.lines.end(), std::back_inserter(head));
        std::move(open.begin(), open.end(), std::back_inserter(head));
        return write_lines(file, head);
    } catch (...) { return false; }
}

fs::path free_list_name(const fs::path& dir) {
    std::error_code ec;
    for (int i = 1; i < 1000; ++i)
        if (auto p = dir / ("Lista " + std::to_string(i) + ".m3u8"); !fs::exists(p, ec)) return p;
    return {};
}

// ---- Library ----------------------------------------------------------------------------------

size_t Library::find(const fs::path& p) const {
    const auto it = index.find(path_key(p));
    return it == index.end() ? kNone : it->second;
}

const TrackList* Library::list(std::string_view name) const {
    for (auto& l : lists) if (l.name == name) return &l;
    return nullptr;
}

static const Group* group(const Library& l, std::string_view key) {
    for (auto* v : {&l.artists, &l.albums})
        for (auto& g : *v) if (g.key == key) return &g;
    return nullptr;
}

const std::vector<size_t>* Library::resolve(std::string_view key) const {
    if (const TrackList* l = list(key)) return &l->items;
    const Group* g = group(*this, key); // ninguna lista puede llamarse así: Windows no admite ":" en un nombre
    return g ? &g->items : nullptr;
}

std::string Library::title_of(std::string_view key) const {
    const Group* g = list(key) ? nullptr : group(*this, key);
    return g ? g->name : std::string(key);
}

const TrackList* Library::favorites() const {
    for (auto& l : lists) if (is_favorites(l)) return &l;
    return nullptr;
}

bool is_favorites(const TrackList& l) { return l.editable && lower_ascii(path_to_utf8(l.file.stem())) == "favoritos"; }

void Library::refresh_favorites() {
    favorite.assign(tracks.size(), false);
    for (auto& l : lists) if (is_favorites(l)) for (size_t i : l.items) favorite[i] = true;
}

static void build_groups(Library& lib) {
    std::vector<size_t> by_title(lib.tracks.size());
    std::iota(by_title.begin(), by_title.end(), size_t{0});
    const auto sorted = [&](auto cmp, std::vector<size_t>& v) { std::stable_sort(v.begin(), v.end(), [&](size_t a, size_t b) { return cmp(lib.tracks[a], lib.tracks[b]); }); };
    sorted([](const Track& a, const Track& b) { return a.words < b.words; }, by_title);
    std::map<std::string, Group> artists, albums; // ordenados por su nombre sin acentos
    for (size_t i : by_title) {
        const Track& t = lib.tracks[i];
        if (!t.info.artist.empty()) {
            Group& g = artists[fold(t.info.artist)];
            if (g.items.empty()) { g.name = t.info.artist; g.words = fold(g.name); g.key = "artista:" + t.info.artist; }
            g.items.push_back(i);
        }
        if (!t.info.album.empty()) { // por carpeta: un recopilatorio es un solo disco y dos "Grandes éxitos" no se mezclan
            const std::string dir = path_key(t.path.parent_path());
            Group& g = albums[fold(t.info.album) + '\n' + dir];
            if (g.items.empty()) {
                g.name = t.info.album;
                g.words = fold(g.name);
                g.key = "album:" + t.info.album + '\t' + path_to_utf8(t.path.parent_path().lexically_relative(lib.dir));
                g.detail = t.info.artist;
            } else if (g.detail != t.info.artist) g.detail = "Varios artistas";
            g.items.push_back(i);
        }
    }
    std::erase_if(by_title, [own = lib.lists[0].items.size()](size_t i) { return i >= own; }); // las de fuera de la carpeta, solo en sus listas
    lib.lists[0].items = std::move(by_title);
    for (auto& [k, g] : artists) { g.detail = std::to_string(g.items.size()) + (g.items.size() == 1 ? " canción" : " canciones"); lib.artists.push_back(std::move(g)); }
    for (auto& [k, g] : albums) {
        sorted([](const Track& a, const Track& b) { return a.info.number != b.info.number ? a.info.number < b.info.number : a.path < b.path; }, g.items);
        lib.albums.push_back(std::move(g));
    }
}

Hits search_library(LibraryPtr lib, std::string_view query, size_t limit) {
    Hits h;
    h.query = query;
    h.lib = lib;
    std::vector<std::string> words;
    const std::string q = fold(sanitize_utf8(query));
    for (size_t at = 0; at < q.size();) {
        const size_t e = std::min(q.find(' ', at), q.size());
        if (e > at) words.push_back(q.substr(at, e - at));
        at = e + 1;
    }
    if (words.empty() || !lib) return h;
    // 3: empieza como la búsqueda; 2: una palabra empieza así; 1: aparece; 0: no está.
    const auto score = [&](const std::string& text) {
        int s = text.compare(0, q.size(), q) == 0 ? 3 : 2;
        for (auto& w : words) {
            size_t at = text.find(w);
            if (at == std::string::npos) return 0;
            while (at != std::string::npos && at && text[at - 1] != ' ' && text[at - 1] != '\n' && text[at - 1] != '(') at = text.find(w, at + 1);
            if (at == std::string::npos) s = 1;
        }
        return s;
    };
    const auto pick = [&](size_t n, auto text, size_t max) {
        std::vector<size_t> by[3], out;
        for (size_t i = 0; i < n; ++i) if (const int s = score(text(i))) if (by[3 - s].size() < max) by[3 - s].push_back(i);
        for (auto& v : by) for (size_t i : v) if (out.size() < max) out.push_back(i);
        return out;
    };
    auto all = lib->lists[0].items; // por título
    for (size_t i = all.size(); i < lib->tracks.size(); ++i) all.push_back(i);
    h.songs = pick(all.size(), [&](size_t i) -> const std::string& { return lib->tracks[all[i]].words; }, limit);
    for (size_t& i : h.songs) i = all[i];
    h.artists = pick(lib->artists.size(), [&](size_t i) -> const std::string& { return lib->artists[i].words; }, 6);
    h.albums = pick(lib->albums.size(), [&](size_t i) -> const std::string& { return lib->albums[i].words; }, 6);
    h.lists = pick(lib->lists.size(), [&](size_t i) { return i ? fold(lib->lists[i].name) : std::string(); }, 6);
    return h;
}

Library load_library(const fs::path& dir, const std::atomic<bool>& cancel, const Library* before) {
    Library lib;
    lib.dir = dir;
    lib.epoch = before ? before->epoch + 1 : 1;
    lib.tracks = scan_library(dir, cancel, before);
    auto& index = lib.index;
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
                    lib.tracks.push_back(make_track(p, before));
                    lib.tracks.back().id = it->second;
                }
                l.items.push_back(it->second);
            }
            lib.lists.push_back(std::move(l));
        }
    } catch (...) {
    }
    build_groups(lib);
    lib.refresh_favorites();
    return lib;
}

// ---- Memoria entre partidas -------------------------------------------------------------------

static std::pair<std::string, std::string> cut(const std::string& l) {
    const size_t t = l.find('\t');
    return t == std::string::npos ? std::pair{l, std::string{}} : std::pair{l.substr(0, t), l.substr(t + 1)};
}

std::vector<Played> read_history(const fs::path& file) {
    std::vector<Played> out;
    try {
        for (auto& l : read_lines(file)) {
            const auto [when, path] = cut(l);
            Played p;
            if (path.empty() || std::from_chars(when.data(), when.data() + when.size(), p.when).ec != std::errc()) continue;
            p.path = path_from_utf8(path);
            out.push_back(std::move(p));
            if (out.size() >= kMaxHistory) break;
        }
    } catch (...) {
    }
    return out;
}

bool write_history(const fs::path& file, const std::vector<Played>& h) {
    std::vector<std::string> l;
    for (auto& p : h) l.push_back(std::to_string(p.when) + '\t' + path_to_utf8(p.path));
    return write_lines(file, l);
}

Session read_session(const fs::path& file) {
    Session s;
    try {
        for (auto& l : read_lines(file)) {
            const auto [k, v] = cut(l);
            if (k == "cancion") s.song = path_from_utf8(v);
            else if (k == "segundo") { int n = 0; std::from_chars(v.data(), v.data() + v.size(), n); s.position = std::clamp(n, 0, 360000); }
            else if (k == "cola" && s.queue.size() < 200) s.queue.push_back(path_from_utf8(v));
        }
    } catch (...) {
    }
    return s;
}

bool write_session(const fs::path& file, const Session& s) {
    std::vector<std::string> l{"cancion\t" + path_to_utf8(s.song), "segundo\t" + std::to_string(int(s.position))};
    for (auto& p : s.queue) l.push_back("cola\t" + path_to_utf8(p));
    return write_lines(file, l);
}

// ---- Playlist ---------------------------------------------------------------------------------

void Playlist::set(std::vector<size_t> items, size_t keep) {
    const size_t old = pos_;
    items_ = std::move(items);
    const auto it = keep == kNone ? items_.end() : std::find(items_.begin(), items_.end(), keep);
    rebuild(it == items_.end() ? kNone : size_t(it - items_.begin()));
    gap_ = keep != kNone && it == items_.end() && !items_.empty();
    if (gap_ && !shuffle_) pos_ = std::min(old, items_.size() - 1);
}

void Playlist::set_shuffle(bool on) {
    if (on == shuffle_) return;
    shuffle_ = on;
    rebuild(order_.empty() ? kNone : order_[pos_]);
}

void Playlist::rebuild(size_t keep) {
    order_.resize(items_.size());
    std::iota(order_.begin(), order_.end(), size_t{0});
    pos_ = 0;
    if (shuffle_) std::shuffle(order_.begin(), order_.end(), rng_);
    if (keep < order_.size()) {
        if (shuffle_) std::iter_swap(order_.begin(), std::find(order_.begin(), order_.end(), keep)); // la actual pasa a ser la primera
        else pos_ = keep;
    }
}

bool Playlist::next(bool wrap) {
    if (order_.empty()) return false;
    if (std::exchange(gap_, false)) return true;
    if (pos_ + 1 < order_.size()) { ++pos_; return true; }
    if (!wrap) return false;
    const size_t last = order_.back();
    pos_ = 0;
    if (shuffle_ && order_.size() > 1) {
        std::shuffle(order_.begin(), order_.end(), rng_);
        if (order_[0] == last) std::swap(order_[0], order_.back()); // sin repetir seguida
    }
    return true;
}

void Playlist::prev() {
    gap_ = false;
    if (!order_.empty()) pos_ = pos_ ? pos_ - 1 : order_.size() - 1;
}

bool Playlist::jump(size_t id) {
    const auto it = std::find(items_.begin(), items_.end(), id);
    if (it == items_.end()) return false;
    gap_ = false;
    rebuild(size_t(it - items_.begin()));
    return true;
}

std::vector<size_t> Playlist::upcoming(size_t n, bool wrap) const {
    std::vector<size_t> out;
    for (size_t i = pos_ + (gap_ ? 0 : 1); out.size() < n && i < order_.size(); ++i) out.push_back(items_[order_[i]]);
    if (wrap && !shuffle_) for (size_t i = 0; out.size() < n && i < pos_; ++i) out.push_back(items_[order_[i]]);
    return out;
}

} // namespace va
