# Pruebas

## Resumen

| Dónde | Qué demuestra |
|---|---|
| Automáticas | El código funciona frente a un anfitrión VISE **simulado** |
| Dentro de GTA VI | **Ninguna realizada todavía** |

El mundo simulado responde como dice la documentación de VISE. Si una función se comporta de otra forma en el juego, estas pruebas no lo detectan.

## Automáticas

Ejecutadas el 26 de diciembre de 2026 sobre 0.3.0.

| Prueba | Linux | Wine 9 | Windows (GitHub Actions, MSVC) |
|---|---|---|---|
| Núcleo: unas 1640 comprobaciones | Pasa | Pasa | Pasa |
| Lo mismo con detectores de memoria (ASan, UBSan) y de concurrencia (TSan) | Pasa | – | – |
| Adaptador de VISE, 11 129 comprobaciones: argumentos, errores, cargas, vestuario, radio a pie y móvil | Pasa | Pasa | Pasa |
| Menú y Vice Music dentro de pantalla, de 320×240 a 5120×1440 | Pasa | Pasa | Pasa |
| Actualizar de 0.2.1 a 0.3.0, volver y regresar, con los paquetes reales | PowerShell 7 | – | – |
| `.asi` cargado tres veces seguidas, 61 comprobaciones | – | Pasa | Pasa |
| **Controles multimedia reales de Windows**, 18 comprobaciones | – | No disponibles | Pasa |
| Sonido real por WASAPI, grabado y medido | – | Pasa | Sin tarjeta de sonido |
| Instalador, 46 comprobaciones | PowerShell 7 | – | PowerShell 5.1 |
| Nativas contra la tabla de VISE | 38 de 38 | – | – |
| Dos compilaciones en carpetas distintas dan el mismo archivo | – | – | Pasa |

El número de comprobaciones del núcleo varía un poco: algunas se repiten según el tiempo que tarden los hilos, y Windows no permite mover un archivo abierto.

### Pruebas nuevas de 0.3.0

| Función | Cómo se prueba |
|---|---|
| Detectar los auriculares | Vestuario simulado con 700 prendas y dos personajes: puestos, quitados, recién comprados, sin inventario y con datos incompletos |
| Decidir por dónde suena | Las 120 combinaciones de situación, auriculares, salida y natación |
| Del coche a los oídos | La canción no se reinicia, no hay chasquidos y queda centrada |
| Órdenes duplicadas | 20 cambios seguidos entre coche y auriculares: ninguna orden a Spotify |
| Pausa manual | Se quitan los auriculares, se los pone y nada: sigue en pausa |
| Radio original a pie y en coche | Cada una se devuelve en su sitio, también tras recargar el `.asi` |
| Vice Music | Todos los controles, 3000 pulsaciones al azar, cierre al guardar el móvil, cinemática y carga; en el `.asi`, posición exacta sobre un móvil simulado |
| Carátulas | MP3 y FLAC correctos, 1500 dañados e imágenes de tamaño absurdo; en Windows, la miniatura entregada por el sistema |
| LMB independiente | Carpeta indicada, Descargas, preferencia de GPU y Modo Juego; LMB sin VISE |
| Conflictos | TheBigRadVIo en tres carpetas distintas |

### Pruebas de las correcciones de 0.2.1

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

**Fuzzing** (archivos dañados al azar, con detector de memoria). En 0.3.0 cada archivo pasa además por la lectura de etiquetas y carátula:

| Formato | Archivos en 0.3.0 | Archivos en 0.2.1 | Fallos |
|---|---|---|---|
| OGG | 5864 | 13 379 | 0 |
| FLAC | 2643 | 5441 | 0 |
| MP3 | 1798 | 3588 | 0 |
| WAV | 2647 | 5238 | 0 |

**Sonido grabado en Wine** (tonos de 200 Hz y 4 kHz; amplitud a 200 Hz). El resultado es idéntico con 0.2.1 y 0.3.0. La tabla de la 0.2.1 mezclaba dos formas de medir; esta la corrige:

| Situación | Izquierda | Derecha | 4 kHz respecto a 200 Hz |
|---|---|---|---|
| Dentro | 0,240 | 0,240 | 100 % |
| Fuera a 6 m, coche a la derecha, cerrado | 0,014 | 0,044 | 1 % |
| Igual, puerta delantera abierta | 0,025 | 0,075 | 30 % |
| A 100 m | 0 | 0 | – |

El coste está en `RENDIMIENTO.md`.

**Sin probar en ninguna parte:** el juego, sus auriculares y su móvil, la aplicación real de Spotify, un mando físico, los avisos nativos, la rueda, y la convivencia con Ray Reconstruction y XeSS FG.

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
| D | Menú abierto; repítelo con Vice Music | | | | | |
| E | 15 segundos después de cerrarlo | | | | | |

Repite A al final. Si B, C o E se alejan de A más que las dos medidas de A entre sí, hay un coste real. Si solo empeora D, usa `window = false`. Observa también si VRR se comporta distinto en D.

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
| 23 | Con auriculares puestos y música en el coche, baja | La canción sigue. En Ajustes: "Auto: puestos" |
| 24 | Quítatelos en el armario o el menú de ropa, y póntelos | Se pausa a los 2 segundos; vuelve sola |
| 25 | Camina, corre, haz ejercicio y ve en bicicleta | No se corta |
| 26 | Nada unos segundos y sal | Calla y vuelve |
| 27 | Cambia entre Jason y Lucía, con y sin auriculares | Suena solo con quien los lleve |
| 28 | A pie, elige en la rueda la emisora asignada y después otra | Se enciende Vice Audio; con la otra, se apaga |
| 29 | Si el paso 23 falla: Auriculares, "Puestos" | La música te acompaña |
| 30 | Con el móvil en la mano, F6 o LB + cruceta abajo | Vice Music cubre la pantalla del móvil y el juego no reacciona a la cruceta |
| 31 | Prueba cada fila, la carátula y B | Todo responde; B vuelve al móvil |
| 32 | Solo si aceptas el riesgo y con partida copiada: "Icono en el móvil" | Aparece Vice Music en el móvil |
| 33 | 30 minutos de juego | Sin cortes ni caídas de FPS |
| 34 | `Version-Anterior.cmd` dos veces | Vuelve a la anterior y regresa a la 0.3.0 |
| 35 | `Restaurar.cmd` y después `Desinstalar.cmd` | `vise.ini` y `plugins` como antes; todas las emisoras suenan |

Si algo falla, envía el registro de VISE, `vice-audio.ini` y el número del paso.
