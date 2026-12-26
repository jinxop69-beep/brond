#pragma once
#include "core/types.h"
#include <filesystem>

namespace va {
constexpr size_t kMaxCover = 4 << 20;
struct CoverSize { int w = 0, h = 0; };
// Medidas de un JPEG o PNG leyendo solo su cabecera; {0,0} si no lo es o no es razonable (más de 4096 de lado).
// Nada que no pase por aquí llega al decodificador de imágenes.
CoverSize cover_size(const uint8_t* d, size_t n);
Cover make_cover(std::vector<uint8_t> bytes); // nulo si no vale
// Carátula incrustada (ID3 APIC, FLAC PICTURE) o cover/folder/front.(jpg|jpeg|png) de la misma carpeta. Nunca lanza.
Cover read_cover(const std::filesystem::path& track) noexcept;
} // namespace va
