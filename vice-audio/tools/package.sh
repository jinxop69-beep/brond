#!/bin/bash
# Reúne el paquete instalable: tools/package.sh <carpeta de compilación Windows> <salida>
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd); build=$1; out=$2/ViceAudio
rm -rf "$out"; mkdir -p "$out"
find "$build" -name ViceAudio.asi -exec cp {} "$out/" \; -quit
find "$build" -name vice-audio-lab.exe -exec cp {} "$out/" \; -quit
cp "$root"/installer/*.ps1 "$root"/installer/*.cmd "$out/"
cp "$root/docs/GUIA.md" "$out/LEEME.md"
{
  echo "Vice Audio incluye codigo de terceros con estas licencias."
  for f in "VISE SDK|vise-sdk/LICENSE" "miniaudio|miniaudio/LICENSE" "C++/WinRT|cppwinrt/LICENSE"; do
    printf '\n===== %s =====\n' "${f%%|*}"; cat "$root/third_party/${f##*|}"
  done
  printf '\n===== stb_vorbis (Sean Barrett) =====\n'; sed -n '/^This software is available under 2 licenses/,$p' "$root/third_party/miniaudio/stb_vorbis.c" | sed '/^\*\//d'
  m=/usr/share/doc/mingw-w64-common/copyright
  if grep -qa "mingw" "$out/ViceAudio.asi" && [ -f "$m" ]; then
    printf '\n===== Entorno de ejecucion mingw-w64 (enlazado) =====\nlibgcc y libstdc++: GPL-3 con GCC Runtime Library Exception.\n\n'; cat "$m"
  fi
} > "$out/LICENCIAS.txt"
(cd "$out" && sha256sum -- ViceAudio.asi vice-audio-lab.exe ViceAudio-Setup.ps1 Desinstalar.cmd LICENCIAS.txt | sed 's/ \*/  /' > SHA256SUMS.txt)
ls -la "$out"
