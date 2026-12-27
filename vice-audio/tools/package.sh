#!/bin/bash
# Reúne el paquete instalable: tools/package.sh <carpeta de compilación Windows> <salida>
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd); build=$1; out=$2/ViceAudio
rm -rf "$out"; mkdir -p "$out"
find "$build" -name ViceAudio.asi -exec cp {} "$out/" \; -quit
find "$build" -name vice-audio-lab.exe -exec cp {} "$out/" \; -quit
cp "$root"/installer/*.ps1 "$root"/installer/*.cmd "$out/"
cp "$root/docs/GUIA.md" "$out/LEEME.md"
cp "$root/CHANGELOG.md" "$out/CAMBIOS.md"
cp "$root/docs/PRUEBAS.md" "$root/docs/ESTADO.md" "$root/docs/COMPILAR.md" "$root/docs/RENDIMIENTO.md" "$root/docs/COMPARATIVA.md" "$root/docs/COMPARATIVA-WESTPLAY-ETSNowPlaying.md" "$root/docs/INFORME-SONIDO-ESPACIAL.md" "$root/docs/VIABILIDAD.md" "$root/docs/INFORME-MOONSHOT.md" "$root/docs/API.md" "$root/docs/INFORME-CORRECCIONES-0.6.1.md" "$root/docs/INFORME-0.6.2.md" "$root/docs/INFORME-0.6.3.md" "$root/docs/INFORME-0.6.4.md" "$root/include/vice_music_api.h" "$out/"
(cd "$root/third_party" && sha256sum --check --quiet SHA256SUMS.txt) # dependencias intactas
{
  echo "Vice Audio incluye codigo de terceros con estas licencias."
  for f in "VISE (SDK, y lectura del vestuario basada en su menu)|vise-sdk/LICENSE" "ViceHook (disposicion de la radio y patrones de codigo de la emisora propia)|vicehook/LICENSE" "miniaudio|miniaudio/LICENSE" "C++/WinRT|cppwinrt/LICENSE"; do
    printf '\n===== %s =====\n' "${f%%|*}"; cat "$root/third_party/${f##*|}"
  done
  printf '\n===== stb_vorbis (Sean Barrett) =====\n'; sed -n '/^This software is available under 2 licenses/,$p' "$root/third_party/miniaudio/stb_vorbis.c" | sed '/^\*\//d'
  m=/usr/share/doc/mingw-w64-common/copyright
  if grep -qa "mingw" "$out/ViceAudio.asi" && [ -f "$m" ]; then
    printf '\n===== Entorno de ejecucion mingw-w64 (enlazado) =====\nlibgcc y libstdc++: GPL-3 con GCC Runtime Library Exception.\n\n'; cat "$m"
  fi
} > "$out/LICENCIAS.txt"
(cd "$out" && find . -type f ! -name SHA256SUMS.txt -printf '%P\0' | sort -z | xargs -0 sha256sum -- | sed 's/ \*/  /' > SHA256SUMS.txt)
ls -la "$out"
