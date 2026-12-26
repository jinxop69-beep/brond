#include "core/links.h"
#include "core/text.h"
#include <algorithm>
#include <fstream>

namespace va {
namespace {
constexpr const char* kKinds[][2] = {{"playlist", "Playlist"}, {"album", "Álbum"}, {"artist", "Artista"}, {"track", "Canción"}};
bool word(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool eat(std::string_view& s, std::string_view head) {
    if (s.substr(0, head.size()) != head) return false;
    s.remove_prefix(head.size());
    return true;
}
} // namespace

const char* Link::what() const {
    for (auto& k : kKinds) if (kind == k[0]) return k[1];
    return "";
}

std::optional<Link> parse_link(std::string_view text) {
    if (text.size() > 2000) return std::nullopt;
    const std::string t = trim(text);
    std::string_view s = t;
    char sep = '/';
    if (eat(s, "spotify:")) sep = ':';
    else if (eat(s, "https://open.spotify.com/")) {
        if (eat(s, "intl-")) { // https://open.spotify.com/intl-es/album/...
            const size_t at = s.find('/');
            if (at == std::string_view::npos || at > 5) return std::nullopt;
            s.remove_prefix(at + 1);
        }
    } else return std::nullopt;
    for (auto& k : kKinds) {
        std::string_view r = s;
        if (!eat(r, k[0]) || r.empty() || r[0] != sep) continue;
        r.remove_prefix(1);
        const auto n = size_t(std::find_if_not(r.begin(), r.end(), word) - r.begin());
        if (n != 22 || (n < r.size() && r[n] != '?' && r[n] != '#' && r[n] != '/')) return std::nullopt;
        return Link{k[0], std::string(r.substr(0, n)), {}};
    }
    return std::nullopt;
}

std::string search_uri(std::string_view query) {
    std::string out = "spotify:search:";
    char b[4];
    for (unsigned char c : query.substr(0, 100)) {
        if (word(char(c))) out += char(c);
        else { std::snprintf(b, sizeof b, "%%%02X", c); out += b; }
    }
    return out;
}

std::vector<Link> load_links(const std::filesystem::path& file) {
    std::vector<Link> all;
    std::ifstream in(file, std::ios::binary);
    std::string line;
    while (all.size() < kMaxLinks && std::getline(in, line) && line.size() < 4000) { // enlace, espacio y nombre
        if (line.substr(0, 3) == "\xEF\xBB\xBF") line.erase(0, 3);
        const std::string t = trim(line);
        const size_t at = t.find_first_of(" \t");
        auto l = parse_link(std::string_view(t).substr(0, at));
        if (!l) continue;
        l->name = at == std::string::npos ? "" : sanitize_utf8(trim(std::string_view(t).substr(at)), 60);
        if (l->name.empty()) l->name = l->what();
        if (std::none_of(all.begin(), all.end(), [&](const Link& o) { return o.uri() == l->uri(); })) all.push_back(std::move(*l));
    }
    return all;
}

bool save_links(const std::filesystem::path& file, const std::vector<Link>& all) {
    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        o << "# Accesos a Spotify de Vice Music: enlace y nombre, uno por linea\n";
        for (auto& l : all) o << l.uri() << ' ' << l.name << '\n';
        o.flush();
        if (!o) return false;
    }
    return replace_file(tmp, file);
}

} // namespace va
