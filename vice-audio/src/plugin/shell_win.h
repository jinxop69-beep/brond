#pragma once
#include <string>

namespace va {
// Texto del portapapeles, solo cuando el jugador lo pide. Vacío si no hay o lo tiene otro programa.
std::string clipboard_text();
// Abre una dirección spotify: con la aplicación que la tenga registrada. false si no hay ninguna.
bool open_in_spotify(const std::string& uri);
} // namespace va
