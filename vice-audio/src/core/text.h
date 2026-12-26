#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace va {
std::string trim(std::string_view s);
std::string lower_ascii(std::string_view s);
// Sustituye secuencias UTF-8 no válidas y caracteres de control; limita a max_bytes sin partir un carácter.
std::string sanitize_utf8(std::string_view s, size_t max_bytes = 240);
// Para buscar: sin mayúsculas ni acentos ("Océano" y "OCEANO" dan "oceano").
std::string fold(std::string_view s);
// Nombre de archivo válido en Windows a partir de lo que ha escrito el jugador; vacío si no queda nada.
std::string safe_file_name(std::string_view s);
std::string latin1_to_utf8(std::string_view s);
std::string utf16_to_utf8(std::string_view bytes, bool big_endian);
std::filesystem::path path_from_utf8(std::string_view s);
std::string path_to_utf8(const std::filesystem::path& p);
// Sustituye to por from de una vez. Reintenta hasta medio segundo si otro programa tiene abierto el destino.
// Si no lo consigue, borra from y conserva to. No llamar desde el hilo del juego.
bool replace_file(const std::filesystem::path& from, const std::filesystem::path& to);
} // namespace va
