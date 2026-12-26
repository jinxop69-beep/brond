#pragma once
#include "core/text.h"
#include <string>
#include <vector>

namespace va {

// Nombre del mod de radio al que pertenece un módulo cargado, o vacío. Acepta la copia que hace VISE
// al recargar (.vise-hot/<nombre>.<n>.<proceso>.asi). Exige que esté en una carpeta de complementos:
// un archivo con el mismo nombre en otro sitio no cuenta.
inline std::string radio_mod_of(const std::string& path) {
    std::string p = lower_ascii(path);
    for (char& c : p) if (c == '\\') c = '/';
    const auto slash = p.rfind('/');
    if (slash == std::string::npos || slash == 0) return {};
    std::string file = p.substr(slash + 1), dir = p.substr(0, slash);
    if (file.size() < 5 || (file.compare(file.size() - 4, 4, ".asi") != 0 && file.compare(file.size() - 4, 4, ".dll") != 0)) return {};
    const std::string ext = file.substr(file.size() - 4);
    file.resize(file.size() - 4);
    const auto ends = [&](std::string_view e) { return dir.size() >= e.size() && dir.compare(dir.size() - e.size(), e.size(), e) == 0; };
    if (ends("/.vise-hot")) {
        for (int i = 0; i < 2; ++i) {
            const auto dot = file.rfind('.');
            if (dot == std::string::npos || dot + 1 == file.size() || file.find_first_not_of("0123456789", dot + 1) != std::string::npos) return {};
            file.resize(dot);
        }
    } else if (!ends("/plugins") && !ends("/mods")) return {};
    if (ext == ".asi")
        for (const char* n : {"spotify_radio", "gta6-custom-radio", "gta6-fm", "viceradio", "thebigradviovise", "spotifyradiovise"})
            if (file == n) return file + ext;
    // TheBigRadVIo para ViceHook, con el nombre actual y el antiguo. No exporta ningún punto de entrada.
    if (ext == ".dll")
        for (const char* n : {"zthebigradvio", "zspotifyradiotrial"})
            if (file == n) return file + ext;
    return {};
}

// Un conflicto se confirma al verlo en dos revisiones seguidas y se levanta igual.
class ConflictTracker {
public:
    // Resultado de una revisión: el mod encontrado o vacío. true si cambia el conflicto confirmado.
    bool update(const std::string& found) {
        same_ = found == last_ ? same_ + 1 : 1;
        last_ = found;
        if (same_ < 2 || found == confirmed_) return false;
        confirmed_ = found;
        return true;
    }
    const std::string& confirmed() const { return confirmed_; }
    bool suspect() const { return !last_.empty() && confirmed_.empty(); }

private:
    std::string last_, confirmed_;
    int same_ = 0;
};

} // namespace va
