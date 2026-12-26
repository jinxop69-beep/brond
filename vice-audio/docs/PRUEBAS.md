# Pruebas

## Resumen

| Dónde | Qué demuestra |
|---|---|
| Automáticas | El código funciona frente a un anfitrión VISE **simulado** |
| Dentro de GTA VI | **Ninguna realizada todavía** |

El mundo simulado responde como dice la documentación de VISE. Si una función se comporta de otra forma en el juego, estas pruebas no lo detectan.

## Automáticas

Ejecutadas el 26 de diciembre de 2026 sobre 0.2.0.

| Prueba | Linux | Wine 9 | Windows (GitHub Actions, MSVC) |
|---|---|---|---|
| Núcleo, 399 comprobaciones: ajustes, listas, acústica, motor, formatos, misiones, rueda, recuperación | Pasa | Pasa | Pasa |
| Lo mismo con detectores de memoria (ASan, UBSan) y de concurrencia (TSan) | Pasa | – | – |
| Adaptador de VISE, 624 comprobaciones: argumentos, errores, versión no admitida | Pasa | Pasa | Pasa |
| Menú dentro de pantalla de 800×600 a 3840×2160 | Pasa | Pasa | Pasa |
| Cargar el `.asi`, encender, menú, cerrar, descargar y recargar | – | Pasa | Pasa |
| Sonido real por WASAPI, grabado y medido | – | Pasa | Sin tarjeta de sonido |
| Instalador, 24 comprobaciones | PowerShell 7 | – | PowerShell 5.1 |
| Nativas contra la tabla de VISE | 27 de 27 | – | – |

En Wine y Windows el total del núcleo es algo menor: una prueba exige mover un archivo abierto, algo que Windows no permite.

**Fuzzing** (archivos dañados al azar, con detector de memoria):

| Formato | Archivos | Fallos |
|---|---|---|
| OGG | 42 349 | 0 |
| FLAC | 5035 | 0 |
| MP3 | 3943 | 0 |
| WAV | 5286 | 0 |

Con el decodificador de 0.1.0, la misma prueba de OGG termina en un fallo de memoria.

**Sonido grabado en Wine** (tonos de 200 Hz y 4 kHz):

| Situación | Izquierda | Derecha | 4 kHz respecto a 200 Hz |
|---|---|---|---|
| Dentro | 0,240 | 0,240 | 100 % |
| Fuera a 6 m, coche a la derecha, cerrado | 0,010 | 0,031 | 1 % |
| Igual, puerta delantera abierta | 0,018 | 0,055 | 30 % |
| A 100 m | 0 | 0 | – |

**Coste, medido fuera del juego:**

| Medida | Valor |
|---|---|
| Audio, incluida la decodificación | 0,4 % de un núcleo (Linux) |
| Tarea de audio de 10 ms | 7 µs de media, 75 µs el peor |
| Trabajo por fotograma | 19 µs de media, 0,25 ms el peor de 956 (Windows) |
| Llamadas nativas por fotograma | 7 en el peor caso |
| Memoria del motor de audio | 7 MB en total (proceso de prueba en Linux) |

El mod no usa DirectX. No se ha medido la VRAM que Windows pueda dedicar a componer la ventana del menú.

**Sin probar en ninguna parte:** el juego, Spotify con la aplicación real, un mando físico, los avisos nativos, la rueda, y la convivencia con Ray Reconstruction y XeSS FG.

## Guía para probarlo en tu equipo

Hazlo en orden y para en el primer fallo. Usa una partida de prueba.

### Preparación

1. En LMB: DLSS Ray Reconstruction, Beer RR, Ray Tracing Crisp, XeSS FG 2x, 2560×1440.
2. Con 12 GB de VRAM, cierra otras superposiciones (Discord, GeForce).
3. Elige un punto fijo: mismo lugar, hora, clima y coche. Espera 2 minutos antes de medir.
4. Mide 60 segundos con la misma herramienta cada vez, por ejemplo PresentMon o CapFrameX. Anota FPS medios, 1 % más bajo, latencia y VRAM.

### Rendimiento

| Nº | Situación | FPS | 1 % | Latencia | VRAM | ¿FG activo? |
|---|---|---|---|---|---|---|
| A | Sin Vice Audio | | | | | |
| B | Instalado, emisora apagada | | | | | |
| C | Música sonando | | | | | |
| D | Menú abierto | | | | | |
| E | 15 segundos después de cerrarlo | | | | | |

Repite A al final. Si B, C o E se alejan de A más que las dos medidas de A entre sí, hay un coste real. Si solo empeora D, usa `window = false`.

### Funciones

| Nº | Paso | Resultado esperado |
|---|---|---|
| 1 | Arranca | En el registro de VISE: `[Vice Audio] Listo` |
| 2 | Sube a un coche y pulsa F3 | Calla la radio original y suena tu música |
| 3 | F6 y recorre las tres páginas, con teclado y con mando (`LARP_TRAINER=1`) | El menú responde y el juego no |
| 4 | Deja el menú abierto sin tocarlo | Se cierra a los 12 segundos |
| 5 | Crea una lista, añade y quita una canción | Aparece `Lista 1.m3u8` en `music` |
| 6 | Sintoniza una emisora original | Vice Audio se apaga |
| 7 | Asigna una emisora de la rueda, cambia a otra y vuelve | Se enciende sola; las demás suenan normales |
| 8 | Quita la asignación y sintonízala | Suena la emisora original |
| 9 | Baja del coche, rodéalo y aléjate | Dirección correcta; se apaga hacia los 45 m |
| 10 | Abre solo la puerta del conductor y rodea el coche | Más clara desde ese lado |
| 11 | Rompe una ventanilla | Más clara desde ese lado. Si es otro, anota cuál |
| 12 | Pausa, viaje rápido, cinemática, cambio de personaje, muerte | Silencio y vuelta correcta |
| 13 | Una misión con radio propia; luego "Callar en misiones: Siempre" | Calla y vuelve al terminar |
| 14 | Spotify: cerrado, abierto sin sonar y sonando | El menú distingue los tres casos |
| 15 | Spotify: reproducir, pausar, siguiente, anterior | Funciona y muestra el título |
| 16 | Sal y vuelve a entrar | Ajustes conservados; cierre sin errores |
| 17 | 30 minutos de juego | Sin cortes ni caídas de FPS |
| 18 | `Restaurar.cmd` y después `Desinstalar.cmd` | `vise.ini` y `plugins` como antes; todas las emisoras suenan |

Si algo falla, envía el registro de VISE, `vice-audio.ini` y el número del paso.
