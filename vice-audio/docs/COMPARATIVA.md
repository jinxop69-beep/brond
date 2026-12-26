# Vice Audio 0.5.0 frente a TheBigRadVIo 2.2.2

Comparación hecha el 26 de diciembre de 2026 leyendo el código y la documentación de [TheBigRadVIo](https://github.com/SixEyedVixen/TheBigRadVIo-Mod) (`6e78a92`, GPL-3.0 o posterior). No se ha ejecutado ninguno de los dos en el juego. No se ha copiado código suyo.

**En una frase:** TheBigRadVIo ofrece más funciones y mejor integración en la rueda, a cambio de capturar el audio de Spotify y modificar recursos del juego. Vice Audio hace menos, pero no toca nada de eso.

| | Vice Audio | TheBigRadVIo |
|---|---|---|
| Emisora en la rueda | Una original hace de interruptor; se ven su nombre e icono | Sustituye WKTT, con nombre, icono, canción y artista propios |
| Archivos y recursos del juego | No los modifica | Modifica recursos y los restaura al desinstalar |
| Audio de Spotify | No pasa por el mod: suena en su aplicación | Lo captura y lo reproduce él, con el original casi en silencio |
| Audio espacial | Completo con música local; con Spotify, distancia y lado | Completo, también con Spotify y YouTube Music |
| Volumen de Spotify desde el juego | Sí, por el mezclador de Windows | Sí |
| Fuentes | Música local y Spotify | Además, YouTube Music |
| Formatos locales | MP3, FLAC, WAV, OGG | Además M4A, AAC, WMA; iguala el volumen entre canciones |
| Auriculares del personaje | Los detecta en su vestuario; también a mano | A mano (Ctrl+Mayús+H) y al sintonizar a pie |
| Quitarse los auriculares | Pausa sola | No comprueba la prenda |
| Coche, a pie, nadar, actividad, misión, carga | Una máquina de estados para todo | Reglas para coche, a pie, altavoz portátil y pausa |
| Móvil del personaje | Vice Music sobre la pantalla del móvil, con búsqueda, playlists, favoritos, historial y cola | No |
| Radio en coches del tráfico, altavoz portátil | No | Sí |
| Carátula | Local y la que Spotify da a Windows | En una tarjeta de escritorio |
| Mando | XInput | XInput, DualSense y DualShock |
| Otros mods de radio | Los detecta y se bloquea | – |
| Internet | Nunca | Busca actualizaciones una vez al día (se puede desactivar) |
| Procesos aparte | Ninguno | Dos auxiliares y un icono en la bandeja |
| Windows | 10 1809 o posterior | Compilación 20348 o posterior para Spotify y YouTube |
| Cargador | VISE | ViceHook o VISE |
| Versión de LMB que cita | 0.9.0 | 0.6.3 |
| Uso real | Sin probar en el juego | Publicado y con versiones corregidas a partir de avisos de usuarios |

## Cuál elegir

- **TheBigRadVIo**, si quieres todos los efectos espaciales con Spotify o ver la canción en la rueda, y aceptas la captura.
- **Vice Audio**, si prefieres no capturar Spotify ni tocar recursos, o quieres que la música siga a tus auriculares.

**No instales los dos.** Vice Audio detecta `zTheBigRadVIo.dll`, `TheBigRadVIoVise.asi` y sus nombres antiguos, y no se enciende mientras estén cargados.
