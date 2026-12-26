#pragma once
#include <string>

namespace va {
// Recorre los módulos cargados y devuelve el otro mod de radio activo, o vacío.
// Puede tardar unos milisegundos: no llamar desde el fotograma.
std::string find_other_radio_mod();
} // namespace va
