# Compilación reproducible

Con las mismas herramientas, `ViceAudio.asi` y `vice-audio-lab.exe` salen idénticos byte a byte, en cualquier carpeta y fecha. Con otra versión del compilador funcionan igual, pero la suma cambia.

## Herramientas del paquete publicado

| Herramienta | Versión |
|---|---|
| Imagen de GitHub Actions | `windows-2025-vs2026`, 20261213.340.1 |
| Visual Studio | 2026 (18), herramientas C++ x64 |
| MSVC | 14.52.37025 (`cl` 19.52.37032) |
| Windows SDK | 10.0.26100.0 |
| CMake | 4.5.0 |

No se descarga nada durante la compilación. Las dependencias están en `third_party`, con sus sumas; C++/WinRT viene con el SDK de Windows.

## Pasos

Desde "x64 Native Tools Command Prompt", en la carpeta del código:

```
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Para fijar las herramientas si tienes varias versiones, añade a la primera orden `-T version=14.52` y `-DCMAKE_SYSTEM_VERSION=10.0.26100.0`.

Paquete instalable, desde Git Bash (comprueba antes las sumas de `third_party`):

```
tools/package.sh build dist
```

## Comprobar el resultado

```
certutil -hashfile build\Release\ViceAudio.asi SHA256
```

Debe dar:

```
e362152851c13484428cb35782ef31dde7f6916e9511dac646c055dcefbeaf43  ViceAudio.asi
ac6b9300f96c0769ba3a10f1aa5728c484933bb248563fbf9dbbf35b492ae064  vice-audio-lab.exe
```

Son las mismas sumas de `SHA256SUMS.txt`, dentro de `ViceAudio-0.6.1.zip`. Los `.zip` no se comparan entre sí: guardan la fecha de cada archivo.

## Pruebas adicionales en Windows

| Orden | Qué hace |
|---|---|
| `build\Release\va_asi_host.exe <ruta completa a ViceAudio.asi>` | Carga el `.asi` con un juego simulado. No toques el teclado durante 45 segundos |
| `build\Release\va_smtc_test.exe` | Prueba los controles multimedia de Windows con un reproductor propio. Cierra Spotify antes |
| `build\Release\va_mixer_test.exe` | Prueba el volumen por aplicación con un tono. Cierra Spotify antes |
| `powershell -File tests\installer_tests.ps1 dist\ViceAudio` | Prueba el instalador en una carpeta temporal |

## Linux: núcleo y detectores de errores

```
cmake -S . -B build-asan -DVA_SANITIZE=ON && cmake --build build-asan --parallel
cmake -S . -B build-tsan -DVA_TSAN=ON && cmake --build build-tsan --parallel
ctest --test-dir build-asan --output-on-failure
ctest --test-dir build-tsan --output-on-failure
```

El `.asi` también se compila con MinGW-w64 si se indica `-DVA_WINRT_INCLUDE=<carpeta que contiene winrt/>`. Sirve para probar en Wine; el paquete publicado usa MSVC.
