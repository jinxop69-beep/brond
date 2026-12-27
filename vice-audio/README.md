# Vice Audio

Emisora personalizada para el modo historia de GTA VI. Es un complemento `.asi` para [VISE](https://github.com/letilav0/VISE), pensado para el port LMB (Larp More Better).

> **Estado: prototipo 0.6.4.** La 0.6.0 se ha abierto dentro del juego, en una prueba breve de un usuario; lo nuevo desde entonces todavía no. Qué está comprobado y qué no: [docs/PRUEBAS.md](docs/PRUEBAS.md).

- **Vice Music**: aplicación con búsqueda, biblioteca, playlists, favoritos, historial y cola, sobre el móvil del personaje o en la esquina de la pantalla.
- **Música local** (MP3, FLAC, WAV, OGG) con orden aleatorio, repetición y fundidos.
- **Salida a elegir**: automática, auriculares, vehículo o altavoz del teléfono. La canción sigue del coche a la calle.
- **Memoria por vehículo y personaje**: tu coche recupera Vice Music; los ajenos conservan su radio.
- **Según la situación**: en conversaciones, misiones, combates o cargas, la música sigue, baja o calla.
- **Audio espacial**: el sonido sale del coche, con distancia, dirección, puertas, ventanillas y techo.
- **Spotify**, desde su aplicación oficial: control, volumen, distancia y dirección con el mezclador de Windows. Su audio no se captura ni se procesa.
- **Rueda de emisoras**: emisora propia "Vice Music", añadida a las originales. Elegirla pone Spotify; cambiar, lo pausa. Sin probar aún en el juego.
- **Interfaz en una ventana externa**: no engancha DirectX, para no interferir con DLSS Ray Reconstruction ni XeSS Frame Generation.
- **Interfaz para otros mods**, opcional y documentada.
- Sin telemetría, sin red, sin credenciales, sin tocar archivos del juego ni partidas.

| Documento | Contenido |
|---|---|
| [docs/GUIA.md](docs/GUIA.md) | Instalar, usar, configurar, desinstalar |
| [docs/ESTADO.md](docs/ESTADO.md) | Funciones verificadas, experimentales y pendientes |
| [docs/INFORME-0.6.4.md](docs/INFORME-0.6.4.md) | Qué cambia en la 0.6.4: la rueda de emisoras, el registro de diagnóstico y el reproductor en la pantalla del móvil |
| [docs/INFORME-0.6.3.md](docs/INFORME-0.6.3.md) | Qué cambia en la 0.6.3: llamadas, controles, G-SYNC, emisora propia y acústica |
| [docs/INFORME-0.6.2.md](docs/INFORME-0.6.2.md) | Qué cambia en la 0.6.2, qué permite VISE y qué le falta |
| [docs/INFORME-CORRECCIONES-0.6.1.md](docs/INFORME-CORRECCIONES-0.6.1.md) | Qué corrige la 0.6.1 y cómo se ha comprobado |
| [docs/INFORME-MOONSHOT.md](docs/INFORME-MOONSHOT.md) | LMB 0.9: qué cambia, dónde poner VISE y estado de la corrección #1051 |
| [docs/API.md](docs/API.md) | Cómo usar Vice Music desde otro mod |
| [CHANGELOG.md](CHANGELOG.md) | Cambios de cada versión |
| [docs/PRUEBAS.md](docs/PRUEBAS.md) | Resultados automáticos y protocolo para probar en el juego |
| [docs/RENDIMIENTO.md](docs/RENDIMIENTO.md) | Coste medido y decisiones para Frame Generation |
| [docs/INFORME-SONIDO-ESPACIAL.md](docs/INFORME-SONIDO-ESPACIAL.md) | Qué efectos tiene cada fuente y cómo |
| [docs/COMPARATIVA-WESTPLAY-ETSNowPlaying.md](docs/COMPARATIVA-WESTPLAY-ETSNowPlaying.md) | Comparación con otros reproductores para juegos |
| [docs/COMPARATIVA.md](docs/COMPARATIVA.md) | Comparación con TheBigRadVIo |
| [docs/COMPILAR.md](docs/COMPILAR.md) | Compilación reproducible |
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

Paquete instalable, desde Git Bash: `tools/package.sh build dist`. Para obtener los mismos bytes: [docs/COMPILAR.md](docs/COMPILAR.md).
