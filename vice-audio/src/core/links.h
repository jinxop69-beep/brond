#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace va {

// Acceso directo a algo de Spotify que el jugador ha copiado con "Compartir > Copiar enlace". Abrirlo es lo mismo que
// pulsar ese enlace: lo atiende la aplicación oficial. Aquí solo se guardan el enlace y el nombre que ponga el jugador.
struct Link {
    std::string kind; // playlist, album, artist o track
    std::string id;   // 22 letras y cifras
    std::string name;
    std::string uri() const { return "spotify:" + kind + ":" + id; }
    const char* what() const;
};
constexpr size_t kMaxLinks = 60;

// Solo acepta direcciones de Spotify bien formadas; cualquier otra cosa se descarta.
std::optional<Link> parse_link(std::string_view text);
std::string search_uri(std::string_view query);
std::vector<Link> load_links(const std::filesystem::path& file);
bool save_links(const std::filesystem::path& file, const std::vector<Link>& all);

} // namespace va
