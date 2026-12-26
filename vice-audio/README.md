# Vice Audio

Emisora personalizada para el modo historia de GTA VI. Es un complemento `.asi` para [VISE](https://github.com/letilav0/VISE), pensado para el port LMB (Larp More Better).

> **Estado: prototipo 0.1.0, sin probar dentro del juego.** Todo lo automatizable está probado; nada se ha ejecutado con GTA VI. Qué está comprobado y qué no: [docs/PRUEBAS.md](docs/PRUEBAS.md).

- **Música local** (MP3, FLAC, WAV, OGG) con lista, orden aleatorio, fundidos, título y artista.
- **Audio espacial**: el sonido sale del coche, con distancia, dirección, puertas, ventanillas y techo.
- **Spotify** como mando a distancia de la aplicación oficial. Su audio no se captura ni se procesa.
- **Menú propio** en una ventana externa: no engancha DirectX, para no interferir con DLSS Ray Reconstruction ni XeSS Frame Generation.
- Sin telemetría, sin red, sin credenciales, sin tocar archivos del juego ni partidas.

| Documento | Contenido |
|---|---|
| [docs/GUIA.md](docs/GUIA.md) | Instalar, usar, configurar, desinstalar |
| [docs/PRUEBAS.md](docs/PRUEBAS.md) | Resultados automáticos y protocolo para probar en el juego |
| [docs/VIABILIDAD.md](docs/VIABILIDAD.md) | Análisis de SDK, licencias, LMB y decisiones |
| [docs/ARQUITECTURA.md](docs/ARQUITECTURA.md) | Módulos, hilos y cómo adaptarlo a otra versión |

## Compilar

Windows (Visual Studio 2022 con C++ y SDK de Windows):

```
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Linux (solo núcleo y pruebas): `cmake -S . -B build && cmake --build build && ctest --test-dir build`

Paquete instalable, desde Git Bash: `tools/package.sh build dist`
