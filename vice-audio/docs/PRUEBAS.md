# Pruebas

## Resumen

| Dónde | Qué demuestra |
|---|---|
| Automáticas | El código funciona frente a un anfitrión VISE **simulado** |
| Dentro de GTA VI | Una prueba breve de un usuario con la 0.6.0: se abre, detecta Spotify y suena al bajar del coche. **Nada de lo nuevo desde la 0.6.2** |

El mundo simulado responde como dice la documentación de VISE. Si una función se comporta de otra forma en el juego, estas pruebas no lo detectan.

## Automáticas

Ejecutadas el 27 de diciembre de 2026 sobre 0.6.4, salvo donde se indica.

| Prueba | Linux | Wine 9 | Windows (GitHub Actions, MSVC) |
|---|---|---|---|
| Núcleo: unas 5400 comprobaciones | Pasa | Pasa | Pasa |
| Lo mismo con detectores de memoria (ASan, UBSan) y de concurrencia (TSan) | Pasa | – | – |
| Adaptador de VISE simulado, 13 874 comprobaciones | Pasa | Pasa | Pasa |
| Interfaz dentro de pantalla, de 320×240 a 5120×1440 | Pasa | Pasa | Pasa |
| `.asi` cargado tres veces seguidas, unas 100 comprobaciones | – | Pasa | Pasa |
| **Controles multimedia reales de Windows**, 24 comprobaciones | – | No disponibles | Pasa |
| **Mezclador de volumen real de Windows**, 20 comprobaciones | – | Sin tarjeta de sonido | Pasa, con un cable de audio virtual |
| Sonido real por WASAPI, grabado y medido | – | Pasa | Sin tarjeta de sonido |
| Instalador, con carpetas de antes y de Moonshot, unas 60 comprobaciones | PowerShell 7 | – | PowerShell 5.1 |
| Actualizar de 0.6.3 a 0.6.4, volver y regresar, con los paquetes | PowerShell 7 | – | – |
| Nativas contra la tabla de VISE | 50 de 50 | – | – |
| Sumas de las dependencias | Pasa | – | – |
| Dos compilaciones en carpetas distintas dan el mismo archivo | – | – | Pasa |

El número de comprobaciones varía un poco: algunas se repiten según el tiempo que tarden los hilos.

### Pruebas nuevas de 0.6.4

| Función | Cómo se prueba |
|---|---|
| Móvil nativo, recorrido completo | Un móvil simulado con las reglas de VISE: icono, foco, pantalla, pulsaciones y texto en vivo |
| Restaurar | Tras cada salida se comprueba que no queda ningún texto, pulsación ni fila nuestros, y que Ajustes muestra lo suyo |
| Cuando algo falta | Sin cada uno de los textos, sin lector de pulsaciones, con Ajustes ocupada por otro mod, con un VISE anterior, con la tercera fila muda o rechazada |
| Qué hace cada fila | Con música local y Spotify; opciones que desaparecen si no se pueden usar |
| `.asi` real | Abre la pantalla, pausa, cambia de opción sin que aparezca ninguna ventana, y se descarga con ella abierta |

| Emisora propia | Memoria de radio simulada: se añade al final sin mover ni quitar ninguna, no se duplica al recargar, se repone si el juego rehace la lista, y se quita si no la enseña. Con nueve formas inesperadas no se escribe nada |
| Elegirla en la rueda | 16 combinaciones: propia u original, en coche o a pie, con el juego conservando o callando la emisora, y diciendo o no que la radio está encendida |
| `.asi` real | Busca los patrones en un juego de mentira, llama a sus funciones, añade la emisora, la enciende y la apaga, y se recarga |

### Pruebas nuevas de 0.6.3

| Función | Cómo se prueba |
|---|---|
| Llamadas | VISE falla una vez, a ratos y mucho tiempo, antes y durante una llamada; se vuelve a detectar siempre. Con el código de la 0.6.2 fallaban 60 comprobaciones |
| Otras consultas opcionales | Fallan y se recuperan, sin preguntar en cada fotograma |
| Bajar y volver | Llamada, conversación y las dos a la vez, con música local y Spotify; pausa a mitad; ajustes antiguos |
| Disparos | Cada acción de disparo y golpe, con mando, teclado y escribiendo; moverse y conducir, libres. En el `.asi`, mantener pulsada la tecla que cierra |
| Acústica | Delante frente a detrás, y Spotify frente a la señal local filtrada |
| Emisora propia | Un ViceHook simulado. Retirado en 0.6.4: ahora la añade Vice Audio |

### Pruebas nuevas de 0.6.2

| Función | Cómo se prueba |
|---|---|
| Volver al coche | La radio del juego se enciende a los 0,5, 3, 6 y 12 s de subir. Con el código anterior fallaba |
| Pausas | Spotify obedece con 0,1 a 1,5 s de retraso y se vuelve en cualquier momento. Con el código anterior fallaban 24 casos |
| Pausa del jugador | Se mantiene al alejarse, volver y subir, también si la hace justo después de una pausa del mod. Este último fallo lo encontró Windows con su sistema multimedia real |
| Salida | Las cuatro, con música local y Spotify: guardar el móvil, andar, subir y bajar sin cambiar de canción ni dar órdenes a Spotify |
| Controles | Qué acciones se retienen con mando, con teclado y al escribir; cerrada, ninguna |
| Aislamiento del coche | Cada abertura, la velocidad, y abrir todo de golpe sin saltos de volumen |
| Memoria por vehículo | Coche propio, ajeno y robado, los dos personajes, pausa, misión, reinicio y ajustes dañados. Además, 1.500 acciones al azar con Spotify simulado: nunca a la vez con la radio original ni con la música de una misión |
| Rueda | Lista de emisoras, y una llamada como la nuestra añadida por otro mod |
| Icono | Rechazo, reintento y comprobación de que aparece |
| Mando | Toque y mantener |

### Pruebas nuevas de 0.6.1

Tu volumen de Spotify cuando Windows rechaza la vuelta y el juego se cierra de golpe. Casos y resultados, antes y después, en `INFORME-CORRECCIONES-0.6.1.md`.

### Pruebas nuevas de 0.6.0

| Función | Cómo se prueba |
|---|---|
| Volumen de Spotify | Windows rechaza cambios, falla una salida de varias, desaparece otra, no se puede escribir la nota, y falla al cerrar. Con el código de 0.5.0 fallaban 12 de las 18 comprobaciones; ahora pasan todas |
| Interfaz para otros mods | Argumentos no válidos, permisos, caducidad, órdenes repetidas, juego en pausa, cuatro mods a la vez con TSan, y uso después de cerrar |
| Interfaz, con el `.asi` | Un cliente escrito en C se conecta, abre y cierra Vice Music y retiene el módulo mientras se descarga |
| Dos copias | La segunda no arranca y la primera sigue |
| Móvil no disponible | VISE responde con error: la fila lo dice y no actúa |
| Moonshot | VISE solo en `bin`, en los dos sitios, traer los datos, fallo a mitad, volver a 0.5.0 y juego abierto |

### Auditoría de lo que ya existía

| Parte | Cómo se ha repasado | Resultado |
|---|---|---|
| Controles multimedia | Simulada, y con los controles reales de Windows y un reproductor de prueba | Sin fallos |
| Auriculares | Simulada: vestuario, indicios, Jason y Lucía | Sin fallos |
| Radio del vehículo | Simulada: apagar, devolver, misiones, recargas | Sin fallos |
| Aplicación del móvil | Simulada: cada página, miles de pulsaciones | Un botón sin efecto con LMB 0.9.1; corregido |
| Transiciones | Simulada: 2 horas de cambios al azar | Sin fallos |
| Sonido espacial local | Medida en la señal, y grabada en Wine | Sin fallos ni cambios |
| Volumen de Spotify | Simulada, provocando fallos; y en el mezclador real, sin ellos | Cinco errores; corregidos |

Dos pruebas fallaron a veces durante el repaso, y en ambas el error era de la prueba. Una miraba la cola a mitad de llenarse; la otra seguía la canción donde la dejó la ejecución anterior, y a veces el aviso de canción nueva salía justo al mirar la ventana. Lo reproduje fijando el segundo de inicio y ahora empieza siempre desde cero.

### Pruebas nuevas de 0.5.0

| Función | Cómo se prueba |
|---|---|
| Volumen de Spotify en Windows | Un programa propio llamado `Spotify.exe` emite un tono; se mide la salida al alejarse y girar, y se comprueba que otro programa no cambia |
| Devolver el volumen | Usuario que mueve el mezclador, juego parado, cierre de golpe, Spotify cerrado y servicio de audio averiado |
| Spotify en el mundo | Salir, alejarse, volver, puertas, paredes, cargas breves, pausa manual, situaciones y pérdida de conexión |
| Accesos | Enlaces válidos, falsificados y con órdenes escondidas; portapapeles vacío; Spotify sin instalar |
| Atajos | Combinaciones repetidas, incompletas y solapadas |
| Eco | Sin saturar, hasta el silencio, y con datos no válidos |
| Partida larga | 2 horas simuladas con cambios al azar de coche, personaje, misión, fuente y conexión; al final la radio y el volumen están en su sitio |
| Memoria | 6 horas simuladas a 144 fps, sin crecimiento |

No hay prueba de "sesión de Spotify caducada" porque el mod no inicia sesión: si Spotify la pierde, deja de aparecer en Windows, y eso sí se prueba.

Un aviso sobre Wine: la prueba del `.asi` perdió dos veces una pulsación simulada, una con la 0.4.0 y otra con la 0.5.0, y pasó al repetirla. En Windows no ha ocurrido. Ahora cada pulsación simulada dura más.

### Pruebas de 0.4.0

| Función | Cómo se prueba |
|---|---|
| Error de los auriculares | Radio a pie sonando y vestuario que dice "no": se quitan. Datos que caducan, indicios que no resucitan, Jason y Lucía por separado, animaciones y cambios de ropa |
| Situaciones | Todas las combinaciones de situación, ajuste, salida y auriculares; bajada y recuperación medidas en la señal |
| Lo experimental, apagado | Con los ajustes de fábrica no se consulta al juego |
| Biblioteca | Etiquetas, acentos, 2 discos con el mismo nombre, archivos cambiados, listas antiguas y con rutas peligrosas |
| Playlists | Crear, renombrar, ordenar y eliminar mientras suena, sin cortar la canción |
| Cola, repetir, avanzar, fundido 0 | Orden exacto de las canciones y ausencia de chasquidos |
| Memoria entre partidas | Reanuda en el segundo 33 tras cerrar y abrir |
| Concurrencia | Tres hilos con órdenes al azar, volviendo a buscar música y cerrando a mitad, con TSan |
| Vice Music | Cada página y botón; miles de pulsaciones al azar; escritura con teclado físico y en pantalla |
| Controles de Windows | Orden aleatorio, repetir y avanzar, además de lo anterior |

Pruebas que encontraron errores antes de publicar: un chasquido al saltar sin fundido, acentos dañados en listas con tabuladores, un estado de Spotify atrasado tras pausar y órdenes que esperaban demasiado con el equipo cargado. Los dos últimos aparecían solo a veces; ahora tienen una prueba propia.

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

**Fuzzing** (archivos dañados al azar, con detector de memoria). Cada archivo pasa por la lectura de etiquetas, carátula y sonido:

| Formato | Archivos en 0.6.0 | Fallos |
|---|---|---|
| OGG | 7356 | 0 |
| FLAC | 3314 | 0 |
| MP3 | 1996 | 0 |
| WAV | 3024 | 0 |

**Sonido grabado en Wine** (tonos de 200 Hz y 4 kHz; amplitud a 200 Hz). Medido en 0.5.0; el código que lo calcula no ha cambiado:

| Situación | Izquierda | Derecha | 4 kHz respecto a 200 Hz |
|---|---|---|---|
| Dentro | 0,240 | 0,240 | 100 % |
| Fuera a 6 m, coche a la derecha, cerrado | 0,014 | 0,044 | 1 % |
| Igual, puerta delantera abierta | 0,025 | 0,075 | 30 % |
| A 100 m | 0 | 0 | – |

El coste está en `RENDIMIENTO.md`.

**Sin probar en ninguna parte:** el juego, sus auriculares y su móvil, la aplicación real de Spotify, un mando físico, los avisos nativos, la rueda, y la convivencia con Ray Reconstruction y XeSS FG.

## Guía para probarlo en tu equipo

**Empieza por "La rueda de emisoras".** Los demás pasos nuevos de la 0.6.4 son del 32d al 32h y la sección "ViceHook con XeSS FG". Los de la 0.6.3, el 3b, 3c, 33b y la sección "G-SYNC y ventana".

Hazlo en orden y para en el primer fallo. Usa una partida de prueba.

### La rueda de emisoras (lo primero)

Usa una partida de prueba. Abre Spotify antes y dale a reproducir una vez. No abras Vice Music en toda la prueba.

| Nº | Paso | Resultado esperado |
|---|---|---|
| R1 | Entra en la partida, espera 15 segundos y sube a un coche | El juego sigue normal |
| R2 | Abre la rueda | "Vice Music" al final, con su icono. Cuenta las originales: tienen que estar todas, también WKTT |
| R3 | Elige Vice Music | En un segundo, suena Spotify |
| R4 | Elige otra emisora | Spotify se pausa y suena la otra |
| R5 | Vuelve a Vice Music | Sigue la misma canción donde estaba |
| R6 | Apaga la radio desde la rueda y vuelve a elegir Vice Music | Se pausa; se reanuda |
| R7 | Deja Vice Music sonando 3 minutos | El juego no salta a otra emisora por su cuenta |
| R8 | Baja del coche, aléjate, vuelve y sube | Baja con la distancia; al subir, sigue |
| R9 | A pie y con auriculares, repite R2 a R6 | Igual que en el coche |
| R10 | Mide FPS y mueve la cámara con y sin Vice Music sonando | Sin diferencia |
| R11 | Cierra el juego, ábrelo, carga la partida y guarda | Todo normal; las originales siguen |

**Falle o no, envía `ViceAudio\rueda.txt`**, que está junto a `vice-audio.ini`. Apunta la hora de cada paso. Se borra al volver a abrir el juego: cópialo antes.

Cómo leerlo:

| Línea | Qué significa |
|---|---|
| `Emisora propia: anadida como ...` | Se ha puesto en la lista del juego |
| `puesto 22 de 142, 23 visibles, nombre si, orden hecho` | El juego la ha aceptado entre las visibles |
| `no se anade, ...` | El motivo exacto por el que no se puso |
| `emisora=... radio=si/no` | Lo que responde el juego. Cambia cada vez que eliges otra |
| `elegida en la rueda` | Vice Music se ha dado cuenta |
| `no se enciende: ...` | Se ha dado cuenta, y el motivo por el que no arranca |
| `objetivo=sonar` con `suena=no` | La rueda funciona; el problema está en Spotify |

Si eliges Vice Music y no aparece ninguna línea nueva, el juego no informa del cambio.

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
| D | Vice Music abierta: en la esquina y sobre el móvil | | | | | |
| E | 15 segundos después de cerrarlo | | | | | |

Repite A al final. Si B, C o E se alejan de A más que las dos medidas de A entre sí, hay un coste real. Si solo empeora D, usa `window = false`. Observa también si VRR se comporta distinto en D.

### G-SYNC y ventana

Con PresentMon, mira la columna del modo de presentación, y el indicador de G-SYNC del panel de NVIDIA. VSync desactivado en LMB.

| Situación | Modo de presentación | ¿G-SYNC activo? | Latencia |
|---|---|---|---|
| Vice Music cerrada | | | |
| Abierta | | | |
| 15 segundos después de cerrarla | | | |
| Cambio de canción con "Avisos flotantes" en "Sí" y en "No" | | | |

"Independent Flip" es la vía directa. Si con ella abierta pone "Composed", Windows está componiendo: anota si G-SYNC se apaga o la imagen va a tirones. Al cerrarla debe volver.

### ViceHook con XeSS FG (opcional)

Sirve para saber si dibujar en el cristal del móvil es compatible con tu configuración. No necesita Vice Audio ni VISE, y conviene hacerlo **sin ellos**: el lanzador de LMB avisa de que ViceHook y VISE juntos pueden provocar cierres. Usa una partida de prueba.

1. Con XeSS FG 2x y G-SYNC activos, mide 60 segundos sin ViceHook, con el móvil en la mano.
2. Instala ViceHook 0.35.0 y mide otra vez, sin usar su dibujo.
3. Activa un ejemplo suyo que use `phoneScreenShow` y mide con el móvil a la vista.
4. Repite 3 con Ray Reconstruction apagado.
5. Quítalo y repite 1.

| Situación | FPS presentados y generados | Modo de presentación | ¿G-SYNC activo? | ¿Estela o parpadeo en el móvil? | ¿Cierres? |
|---|---|---|---|---|---|
| 1 | | | | | |
| 2 | | | | | |
| 3 | | | | | |
| 4 | | | | | |
| 5 | | | | | |

### Funciones

| Nº | Paso | Resultado esperado |
|---|---|---|
| 0 | Con LMB 0.9: VISE junto a `larp.exe`, abre y cierra el juego, y ejecuta `Comprobar.cmd` | `VISE cargo Vice Audio`. Si no, para aquí y envía `vise.log` |
| 1 | Arranca | En el registro de VISE: `[Vice Audio] Listo` |
| 2 | Sube a un coche y pulsa F3 | Calla la radio original y suena tu música |
| 2b | Sube a un coche ajeno y después vuelve al primero | En el ajeno suena su radio y Spotify calla. En el primero vuelve Vice Music |
| 2c | Reinicia el juego y sube a tu coche | Vuelve Vice Music |
| 2d | Una misión con música propia | Vice Music calla y vuelve. Si calla sin que haya música, anótalo |
| 3 | F6 y recorre las cinco secciones andando y conduciendo, con teclado y con mando | Te mueves con normalidad; los botones del menú no hacen nada en el juego. Si alguno sí, anota cuál |
| 3b | Con ella abierta y un arma en la mano, dispara: a pie y conduciendo, con ratón y con mando | No dispara; te mueves y conduces |
| 3c | Ciérrala con B, y luego con Retroceso, manteniendo el botón | El personaje no hace nada hasta que sueltas |
| 4 | Déjala abierta sin tocarla | Se oculta a los 12 segundos |
| 5 | En Buscar, pulsa Intro y escribe con el teclado; crea una playlist, añade y quita una canción | El personaje no se mueve al escribir; aparece el `.m3u8` en `music` |
| 6 | Sintoniza una emisora original | Vice Audio se apaga |
| 7 | Solo si no tienes la emisora propia: en Ajustes, elige una original; sintonízala, cambia a otra y vuelve | Se enciende sola; las demás suenan normales |
| 8 | Quita la asignación y sintonízala | Suena la emisora original |
| 9 | Baja del coche, rodéalo y aléjate | Dirección correcta; se apaga hacia los 45 m |
| 10 | Abre solo la puerta del conductor y rodea el coche | Más clara desde ese lado |
| 11 | Rompe una ventanilla | Más clara desde ese lado. Si es otro, anota cuál |
| 12 | Pausa, viaje rápido, cinemática, cambio de personaje, muerte | Silencio y vuelta correcta |
| 13 | Una misión con radio propia; luego "Misiones: Calla siempre" | Calla y vuelve al terminar |
| 13b | Mira el volumen de Spotify en el mezclador de Windows y apúntalo. Pon Spotify como fuente y baja del coche | Sigue sonando desde el coche y baja al alejarte |
| 13c | Rodea el coche con Spotify sonando | Se oye por el lado correcto |
| 13d | Aléjate hasta no oírla, vuelve, sube y espera 20 segundos | Se pausa y se reanuda sola, en el mismo punto |
| 13e | Apaga Vice Audio y mira el mezclador | El volumen que apuntaste |
| 13f | Con Spotify bajo, cierra el juego desde el Administrador de tareas; ejecuta `Restaurar.cmd` | El volumen que apuntaste. Hazlo con una partida de prueba |
| 13g | Añade un acceso y ábrelo; busca algo en Spotify | Se abre la aplicación en ese sitio. Si no, anota de qué tipo era |
| 13h | Entra en un garaje con música local y baja del coche | Resuena |
| 14 | Spotify: cerrado, abierto sin sonar y sonando | Sonando distingue los tres casos |
| 15 | Spotify: reproducir, pausar, siguiente, anterior, orden aleatorio, repetir y avanzar | Funciona; si falta un botón, anótalo |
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
| 28 | A pie, elige en la rueda Vice Music y después otra | Se enciende; con la otra, se apaga |
| 29 | Salida: Auriculares, sin llevarlos; guarda el móvil y camina. Después, Vehículo y Altavoz del teléfono | Te acompaña; se queda en el coche; suena floja |
| 30 | Con el móvil en la mano, F6 o LB + cruceta abajo | Vice Music cubre la pantalla del móvil y el juego no reacciona a la cruceta |
| 31 | Prueba cada sección, la carátula y B | Todo responde; B vuelve atrás y, al final, al móvil |
| 32 | Con VISE 1.1.0, saca el móvil | Aparece el icono de Vice Music y la abre |
| 32b | Con `own_station = off`, a pie y con auriculares, enciende la radio del juego; hazlo otra vez | Suena Vice Music; después, la original |
| 32c | Mantén LB + cruceta abajo medio segundo | Enciende o apaga, sin abrir el menú ni la rueda de personajes |
| 32d | Con una partida de prueba: Ajustes → "Móvil nativo (prueba)" en Sí. Guarda y saca el móvil, y pulsa el icono | Pantalla del propio móvil con "Siguiente canción" y "Cambiar opción", o con "Reproducir o pausar" y "Siguiente canción". Apunta cuál, si hay tercera fila y qué pone |
| 32e | Pulsa cada fila, y cada opción de la tercera, con música local y con Spotify | Hace lo que dice, y no cambian ni tu fondo ni tu tono |
| 32f | Sal con B y abre Ajustes desde su propio icono | Es la del juego, con sus palabras, y sus filas funcionan |
| 32g | Con la pantalla abierta: guarda el móvil, recibe una llamada, viaja, guarda y carga partida. Mira Ajustes cada vez | Siempre la del juego |
| 32h | Mira el indicador de Frame Generation y el de G-SYNC con la pantalla abierta | Igual que con el móvil en la mano sin ella |
| 33 | 30 minutos de juego | Sin cortes ni caídas de FPS |
| 33b | Recibe una llamada y habla en una misión con música; repite con Spotify | Baja y vuelve al terminar. Si no, ponlo en "Sigue" y dímelo |
| 33c | Con ventanillas abiertas, dentro del coche; después, entra en un edificio con el coche sonando fuera | Menos graves; después, más apagada |
| 33d | Sal del juego y vuelve a entrar | Misma canción, más o menos en el mismo segundo |
| 34 | `Version-Anterior.cmd` dos veces | Vuelve a la anterior y regresa a la 0.6.4 |
| 35 | `Restaurar.cmd` y después `Desinstalar.cmd` | `vise.ini` y `plugins` como antes; todas las emisoras suenan |

Si algo falla, envía el registro de VISE, `vice-audio.ini` y el número del paso.
