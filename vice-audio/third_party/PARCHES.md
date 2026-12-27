# Dependencias

`SHA256SUMS.txt` contiene la suma de cada archivo. `tools/package.sh` se detiene si alguna no coincide.

| Componente | Versión | Estado |
|---|---|---|
| VISE SDK | 1.0.1 (`7dfdc11`) | Idéntico al original |
| miniaudio | 0.11.26 | Idéntico al original |
| stb_vorbis | 1.22 | **Modificado** |
| C++/WinRT | Cabeceras del SDK de Windows o de MinGW | No se incluye, solo su licencia |
| ViceHook | 0.35.0 (`296720a`) | No se incluye. `src/plugin/own_station.cpp` está escrito a partir de su `radio.cpp` y dos de sus patrones; aquí va su licencia MIT |

## Cambios en stb_vorbis

Marcados en el código con "VICE AUDIO". El fuzzing de 0.1.0 encontró un cierre con archivos dañados.

1. La memoria se entrega a cero y con un máximo de 256 MB por bloque. Antes, un archivo rechazado a mitad liberaba punteros sin inicializar.
2. Los bloques temporales se anotan y se liberan al cerrar. Antes se perdían con archivos rechazados.
3. No se leen los comentarios del archivo: su tamaño no se validaba y Vice Audio lee las etiquetas aparte.
4. Se comprueba el desbordamiento al calcular el tamaño de las tablas.

miniaudio se compila con `-fwrapv` en GCC y Clang, porque su decodificador FLAC desborda enteros con signo en archivos dañados. MSVC ya se comporta así.
