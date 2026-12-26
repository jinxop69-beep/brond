# Pruebas

## Resumen

| Dónde | Qué demuestra |
|---|---|
| Automáticas | El código funciona frente a un anfitrión VISE **simulado** |
| Dentro de GTA VI | **Ninguna realizada todavía** |

El mundo simulado responde como dice la documentación de VISE. Si una función se comporta de otra forma en el juego, estas pruebas no lo detectan.

## Automáticas

Ejecutadas el 26 de diciembre de 2026 sobre 0.2.1.

| Prueba | Linux | Wine 9 | Windows (GitHub Actions, MSVC) |
|---|---|---|---|
| Núcleo: 664 comprobaciones en Linux, 663 en Wine | Pasa | Pasa | Pasa |
| Lo mismo con detectores de memoria (ASan, UBSan) y de concurrencia (TSan) | Pasa | – | – |
| Adaptador de VISE, 630 comprobaciones: argumentos, errores, versión no admitida, cargas | Pasa | Pasa | Pasa |
| Menú dentro de pantalla de 800×600 a 3840×2160 | Pasa | Pasa | Pasa |
| `.asi` cargado tres veces seguidas, 53 comprobaciones | – | Pasa | Pasa |
| **Controles multimedia reales de Windows**, 16 comprobaciones | – | No disponibles | Pasa |
| Sonido real por WASAPI, grabado y medido | – | Pasa | Sin tarjeta de sonido |
| Instalador, 35 comprobaciones | PowerShell 7 | – | PowerShell 5.1 |
| Nativas contra la tabla de VISE | 29 de 29 | – | – |
| Dos compilaciones en carpetas distintas dan el mismo archivo | – | – | Pasa |

El número de comprobaciones del núcleo varía un poco: algunas se repiten según el tiempo que tarden los hilos, y Windows no permite mover un archivo abierto.

### Pruebas nuevas por corrección

| Corrección | Cómo se prueba |
|---|---|
| Spotify en cargas, cinemáticas y cambios de personaje | Simulación fotograma a fotograma, con parpadeos de estado |
| El juego deja de responder | Se detienen los fotogramas y se comprueba que la música se pausa, también con los controles reales de Windows |
| Pausas del usuario | En Spotify, en el menú y justo antes de una cinemática; después se fuerzan cargas y cambios de coche |
| Cierre y reapertura | Reproductor simulado y, en Windows, un proceso real que se cierra y se abre |
| Carreras entre órdenes y lecturas | Objetivos aleatorios contra un reproductor lento, con TSan |
| Fallos aislados, averías y servicio colgado | Reproductor que lanza errores o no contesta; el cierre no espera |
| Conflictos | Todos los caminos de encendido, rutas parecidas que no deben avisar y un segundo complemento cargado de verdad |
| Radio original | Apagar a pie, en carga, en misión, tras errores, en modo seguro y al recargar; radio que no obedece; radio que el jugador tenía apagada |
| Cierre | Ninguna nativa durante el cierre y tiempo medido |
| Volver a la versión anterior | Desde 0.2.0, con fallo a mitad y con la copia alterada |

La prueba del `.asi`, ejecutada con el archivo de la 0.2.0, falla en 6 puntos: no hereda la radio pendiente, no detecta el segundo mod y se deja encender. Con la 0.2.1 pasa entera.

La prueba con los controles de Windows usa un reproductor mudo propio que se presenta como `Spotify.exe`. **Demuestra que las órdenes llegan y se obedecen por la vía oficial de Windows, no cómo responde la aplicación de Spotify.**

**Fuzzing** (archivos dañados al azar, con detector de memoria). Los decodificadores no han cambiado desde 0.2.0:

| Formato | Archivos en 0.2.1 | Archivos en 0.2.0 | Fallos |
|---|---|---|---|
| OGG | 13 379 | 42 349 | 0 |
| FLAC | 5441 | 5035 | 0 |
| MP3 | 3588 | 3943 | 0 |
| WAV | 5238 | 5286 | 0 |

**Sonido grabado en Wine** (tonos de 200 Hz y 4 kHz):

| Situación | Izquierda | Derecha | 4 kHz respecto a 200 Hz |
|---|---|---|---|
| Dentro | 0,240 | 0,240 | 100 % |
| Fuera a 6 m, coche a la derecha, cerrado | 0,010 | 0,031 | 1 % |
| Igual, puerta delantera abierta | 0,018 | 0,055 | 30 % |
| A 100 m | 0 | 0 | – |

A 144 Hz un fotograma dura 6,9 ms. **Coste, medido fuera del juego:**

| Medida | Valor |
|---|---|
| Audio, incluida la decodificación | 0,4 % de un núcleo (Linux) |
| Tarea de audio de 10 ms | 7 µs de media, 63 µs el peor |
| Trabajo por fotograma en Windows, 3 ejecuciones de 1474 fotogramas | Entre 8 y 31 µs de media; 0,5 ms el peor |
| Lo mismo con 0.2.0 y 0.2.1, en Wine | 119 y 123 µs de media: sin diferencia apreciable. Wine es más lento que Windows |
| Llamadas nativas por fotograma | 7 en el peor caso |
| Memoria del motor de audio | 7 MB en total (proceso de prueba en Linux) |

El mod no usa DirectX. No se ha medido la VRAM que Windows pueda dedicar a componer la ventana del menú.

**Sin probar en ninguna parte:** el juego, la aplicación real de Spotify, un mando físico, los avisos nativos, la rueda, y la convivencia con Ray Reconstruction y XeSS FG.

## Guía para probarlo en tu equipo

Hazlo en orden y para en el primer fallo. Usa una partida de prueba.

### Preparación

1. En LMB: DLSS Ray Reconstruction, Beer RR, Ray Tracing Crisp, XeSS FG 2x, 2560×1440 a 144 Hz.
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
| 16 | Spotify sonando: viaje rápido, cambio de personaje, cinemática y menú de pausa | Se pausa en unos 2 segundos como máximo y vuelve sola |
| 17 | Pausa en la propia aplicación y repite el paso 16 | Sigue en pausa hasta que tú la reanudes |
| 18 | Cierra Spotify conduciendo y ábrelo de nuevo | Vuelve a sonar |
| 19 | Con la radio original sonando: F3, baja del coche, F3, sube | La radio original vuelve al poco de subir |
| 20 | Apaga la radio original en la rueda; F3 dos veces | Sigue apagada |
| 21 | Instala a la vez otro mod de radio y pulsa F3 | Aviso con el nombre del otro mod; Vice Audio no se enciende |
| 22 | Sal y vuelve a entrar | Ajustes conservados; cierre sin errores |
| 23 | 30 minutos de juego | Sin cortes ni caídas de FPS |
| 24 | `Version-Anterior.cmd` dos veces | Vuelve a la anterior y regresa a la 0.2.1 |
| 25 | `Restaurar.cmd` y después `Desinstalar.cmd` | `vise.ini` y `plugins` como antes; todas las emisoras suenan |

Si algo falla, envía el registro de VISE, `vice-audio.ini` y el número del paso.
