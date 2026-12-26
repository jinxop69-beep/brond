# Guía de uso

Vice Audio 0.6.0 es un prototipo que **todavía no se ha probado dentro del juego**. Haz copia de tus partidas antes de usar cualquier mod.

## Requisitos

- Windows 11 y LMB funcionando.
- VISE instalado en LMB (deben estar `vise_core.dll` y `xinput1_4.dll` junto a `larp.exe`). El instalador no lo descarga.
- **Con LMB 0.9 (Moonshot)**, `larp.exe` está en la carpeta principal de LMB, y VISE también debe estar ahí, no en `bin`. El lanzador de LMB 0.9.1 la pone en `bin` y así no se carga. Instálala con su `Install-VISE.cmd` en la carpeta principal. Detalles en `INFORME-MOONSHOT.md`.
- Versión 1.0.2.1 del juego. Con otra, el mod no se activa y lo anota en el registro de VISE.

## Instalar

1. Cierra el juego y extrae el paquete completo.
2. Opcional: comprueba el sonido sin el juego con `vice-audio-lab.exe "C:\ruta\a\tu\musica"`. Simula durante 32 segundos que sales del coche y te alejas.
3. Ejecuta `Instalar.cmd`. Busca LMB, venga o no de Americas Launcher. Si no lo encuentra, elige tú la carpeta donde está `larp-launcher.exe`.
4. Copia tu música en `plugins\ViceAudio\music`, dentro de la carpeta que indica al terminar. Admite subcarpetas. M4A y WMA no están soportados.

El instalador comprueba la suma SHA-256 de cada archivo antes de copiar. Si algo falla a mitad, deja todo como estaba.

**Si ya tienes una versión anterior**, ejecuta el `Instalar.cmd` nuevo sin desinstalar. Conserva tus ajustes, tu música y tus listas, y guarda la versión anterior.

| Archivo | Qué hace |
|---|---|
| `Comprobar.cmd` | Muestra el estado sin cambiar nada; avisa de otros mods de radio y, después de abrir el juego, dice si VISE cargó Vice Audio |
| `Version-Anterior.cmd` | Vuelve a la versión que tenías antes de actualizar. Repítelo para deshacerlo |
| `Restaurar.cmd` | Revierte `vise.ini`, devuelve los ajustes de Vice Audio a su valor inicial y, si quedó pendiente, el volumen de Spotify. No desinstala |
| `Desinstalar.cmd` | Lo quita todo |

## Controles

| Acción | Teclado | Mando |
|---|---|---|
| Abrir o cerrar Vice Music | F6 | LB + cruceta abajo |
| Encender o apagar la emisora | F3 | Desde Inicio o Ajustes |
| Moverse y cambiar valores | Flechas | Cruceta |
| Cambiar de sección | Re Pág y Av Pág | LB y RB |
| Aceptar | Intro | A |
| Volver | Retroceso | B |
| Opciones de la canción o la lista | Insert | X |
| Reproducir o pausar | Fin | Y |
| Ponerse o quitarse los auriculares, volumen, reproducir, abrir Buscar o Biblioteca | Sin tecla; se asignan en la sección `[input]` | Ver debajo |

Con `gamepad_shortcuts = true`, LB + derecha o izquierda cambia de canción y LB + arriba enciende o apaga la emisora, sin abrir nada. Está desactivado porque el juego usa esos botones para otras cosas. Todas las combinaciones se cambian en `[input]`, por ejemplo `pad_play = RB+Down`; deben tener al menos dos botones.

Al encender Vice Audio se apaga la radio del juego, y al apagarla vuelve si estaba sonando. Si la apagaste en otro sitio, vuelve al regresar a él: al coche o a los auriculares. Si luego sintonizas una emisora original, Vice Audio se apaga y te deja la tuya.

## Vice Music

Pulsa F6 o LB + cruceta abajo.

- **Con el móvil del personaje en la mano**, aparece sobre su pantalla. Se cierra al guardar el móvil.
- **Sin el móvil**, aparece en la esquina con forma de móvil. Se oculta a los 12 segundos sin tocarla; se cambia en Ajustes.

| Sección | Qué hay |
|---|---|
| Inicio | Lo que suena, accesos a favoritos, historial y playlists, y lo último que escuchaste |
| Buscar | Canciones, artistas, álbumes y playlists. Los acentos dan igual |
| Biblioteca | Todo lo anterior, por separado, y la cola |
| Sonando | Carátula, progreso, orden aleatorio, repetir, favorito, cola y volumen |
| Ajustes | Coche, auriculares, situaciones y aplicación |

**Escribir.** Con el mando, usa el teclado en pantalla: X borra e Y pone un espacio. También puedes escribir con el teclado del ordenador.

**Avanzar o retroceder.** En Sonando, sube a la barra de progreso y pulsa derecha o izquierda: 10 segundos cada vez.

**Carátulas.** La incluida en tus MP3 y FLAC, o `cover.jpg` o `folder.jpg` de la carpeta. Con Spotify, la que la aplicación entrega a Windows.

**Icono en el móvil (experimental).** En Ajustes puedes añadir un icono que abre Vice Music. Está apagado porque obliga a VISE a escribir en la memoria del móvil del juego, algo que sus autores no han probado y que podría cerrarlo. El atajo hace lo mismo sin ese riesgo. Con VISE 1.0.1 y LMB 0.9.1 pondrá "No disponible": VISE no puede usar el móvil en esa combinación.

## Playlists, favoritos y cola

| Quiero | Cómo |
|---|---|
| Crear una playlist | Playlists → Nueva playlist. Sin nombre, se llama `Lista 1` |
| Añadir una canción | X sobre la canción → Añadir a una playlist |
| Ordenar o quitar | Dentro de la playlist, X sobre la canción → Subir, Bajar o Quitar |
| Cambiar el nombre o eliminar | X sobre la playlist |
| Que suene después | X sobre la canción → Reproducir a continuación o Añadir a la cola |
| Marcar un favorito | El corazón en Sonando, o X sobre la canción |

Las playlists son archivos `.m3u8` en `music`, y Favoritos es una más. Al eliminar una queda una copia `.bak`; ninguna acción borra canciones. Las carpetas y las listas `.m3u` también aparecen, pero no se editan. Las direcciones web y las rutas de red dentro de una lista se ignoran por seguridad.

Vice Audio recuerda la canción, el segundo, la cola y la fuente. El historial guarda las últimas 300 canciones que hayas escuchado al menos 20 segundos, solo en tu equipo, y se puede borrar.

## En el coche

La música continúa al cambiar de vehículo. Fuera, el sonido sale del coche: se aleja contigo, cambia de lado y se oye más claro por la puerta o la ventanilla abierta. Dentro, abrir ventanillas o llevar un descapotable abierto quita algo de graves. Si estás en el mismo garaje que el coche, la música resuena. Con Spotify funcionan la distancia, el lado y el volumen; el tono y el eco son solo de la música local.

"Al salir" decide qué pasa si bajas sin auriculares: sigue en el coche, se pausa o te acompaña.

## Auriculares

Vice Audio reconoce los **Clef Earbuds** y **Clef Headphones** que Jason y Lucía compran en el juego.

| Situación | Qué pasa |
|---|---|
| Bajas del coche con ellos puestos | La canción sigue, sin efecto de distancia |
| Caminas, corres, vas en bici, entras en una tienda o haces una actividad | Sigue |
| Te los quitas | Se pausa a los dos segundos |
| Cambias de personaje | Sigue solo si el otro también los lleva |
| Bajas sin ellos | Se aplica "Al salir" |

La fila "Auriculares" de Ajustes tiene tres valores: **Auto**, **Puestos** y **Quitados**. Si Auto no acierta, elige tú; al hacerlo, el mod deja de mirar el vestuario.

Para encender la emisora a pie sirve lo mismo que en el coche: F3, Vice Music o la emisora de la rueda que hayas asignado.

## Según la situación

En Ajustes → Según la situación eliges qué hace la música en cada caso: **sigue**, **baja** o **calla**. "Volumen bajo" fija cuánto queda.

| Situación | De fábrica | Nota |
|---|---|---|
| Misiones | Calla si hace falta | Solo cuando la misión controla la radio. También: siempre, baja o sigue |
| Nadando | Calla | Con auriculares |
| Cinemáticas, cargas, cambio de personaje | Calla | |
| Menú de pausa | Calla | Si eliges otra cosa, dura como mucho 10 minutos |
| Conversaciones | Sigue | **Experimental.** Detecta diálogos del guion, no a los peatones |
| Llamadas | Sigue | **Experimental.** Usa la pantalla de llamada del móvil |
| Combates | Sigue | **Experimental.** Vuelve cuatro segundos después |
| Motor apagado | Sigue | **Experimental.** Solo dentro del coche |

"Baja" también vale para Spotify, si "Spotify en el mundo" está en "Sí".

## Emisora en la rueda

Vice Audio usa una emisora original como interruptor, sin modificarla:

1. Sintoniza en la rueda la emisora que quieras usar.
2. En Ajustes, fila "Emisora en la rueda", pulsa derecha.
3. Desde entonces, al sintonizarla suena Vice Audio. Las demás emisoras funcionan como siempre.

En la rueda se siguen viendo el nombre y el icono originales. Mientras esté elegida no oirás esa emisora; para recuperarla, pulsa izquierda en la misma fila o desinstala el mod.

## Ray Reconstruction y XeSS Frame Generation 2x

1. En LMB elige XeSS como generador de fotogramas y 2x. Necesita `libxess_fg.dll` y `libxell.dll` en `bin\xess`.
2. En `vise.ini`, sección `[vise]`: `frame_gen_compat = safe`. El instalador te ofrece ponerlo. Impide que VISE enganche DirectX 12.
3. Para que la cruceta no mueva también el juego con Vice Music abierta, activa `LARP_TRAINER=1` en la configuración de LMB.

Otro mod que obligue a VISE a activar su overlay puede desactivar Frame Generation aunque Vice Audio no lo haga. Si notas menos fluidez con Vice Music abierta, pon `window = false`: quedan los atajos de teclado y los avisos nativos.

## Spotify

Abre la aplicación oficial, pulsa reproducir una vez y elige "Spotify" en la fila Fuente.

| Desde Vice Music | Solo en la aplicación de Spotify |
|---|---|
| Reproducir, pausar, siguiente y anterior | Elegir una canción concreta y ver tus listas |
| Título, artista, álbum, carátula y progreso | Resultados de búsqueda |
| Orden aleatorio, repetir y avanzar, si Spotify los ofrece a Windows | Favoritos, cola e historial |
| Volumen dentro del juego | |
| Abrir tus accesos o una búsqueda en Spotify | |

**Suena desde el coche.** Al bajar, la música se queda en él: baja al alejarte y se oye por su lado. Cuando deja de oírse, se pausa; al volver, sigue. Se hace con el volumen por aplicación de Windows, el mismo del mezclador, y el tuyo se devuelve al terminar. Para desactivarlo: Ajustes → "Spotify en el mundo".

**Accesos.** Para tener tus playlists a mano:

1. En Spotify, abre la playlist y elige Compartir → Copiar enlace. Vale también para álbumes, artistas y canciones.
2. En Vice Music: Biblioteca → Accesos → "Añadir enlace copiado".
3. Pulsa X sobre él para ponerle nombre o quitarlo.

Al elegir un acceso se abre la aplicación de Spotify, por delante del juego. Pulsa reproducir allí y vuelve al juego. "Buscar en Spotify", en la sección Buscar, hace lo mismo con lo que escribas.

**Por qué no se elige la canción sin salir del juego.** Las condiciones de Spotify para desarrolladores no permiten usar su plataforma en juegos sin su aprobación por escrito. Enlazar tu cuenta no lo cambiaría.

Spotify se pausa en cargas, viajes rápidos, cambios de personaje y cinemáticas, y vuelve sola. Si la pausas tú, en la aplicación o en Vice Music, sigue en pausa hasta que la reanudes. Al cerrar el juego se pausa si la había puesto Vice Audio.

**Si Spotify se queda muy bajo** después de un cierre brusco del juego, ábrelo, pon algo a sonar y ejecuta `Restaurar.cmd`. También se arregla solo la próxima vez que juegues. Si no se puede, te dice qué volumen tenías para que lo pongas en el mezclador de Windows.

## Configuración

`plugins\ViceAudio\vice-audio.ini`. Edítalo con el juego cerrado.

| Clave | Qué hace |
|---|---|
| `playlist` | Lista activa; vacío es toda la música |
| `repeat`, `crossfade_ms` | `list`, `one` u `off`; fundido de 0 a 8000 milisegundos |
| `missions` | `auto`, `always`, `duck` o `never` |
| Sección `[situations]` | `keep` sigue, `duck` baja, `mute` calla |
| `duck_level` | Volumen bajo, de 0.05 a 0.9 |
| `cabin_sound` | Acústica dentro del coche |
| `spotify_volume` | Volumen de Spotify en el juego, de 0.05 a 1 |
| `spotify` en `[spatial]` | `false`: no tocar el volumen de Spotify en Windows |
| `room_echo` | Eco en garajes |
| `gamepad_shortcuts` | Activa las combinaciones `pad_next`, `pad_prev`, `pad_toggle`, `pad_play`, `pad_volume_up`, `pad_volume_down` y `pad_headphones` |
| `pad_menu` | Combinación que abre Vice Music; funciona siempre |
| `wheel_carrier` | Emisora que enciende Vice Audio; `none` para ninguna |
| `auto_hide` | Segundos hasta ocultar Vice Music fuera del móvil; 0 para no ocultarla |
| `on_exit` | Sin auriculares. `world`: sigue sonando en el coche. `pause`: se detiene. `follow`: te acompaña |
| `headphones` en `[radio]` | `auto`, `on` o `off` |
| `headphones` en `[input]` | Tecla para ponerlos o quitarlos a mano |
| `phone_app` | Icono en el móvil. Experimental |
| `music_dir` | Otra carpeta de música |
| `volume` | Volumen propio, de 0 a 1 |
| `max_distance` | Metros a los que deja de oírse el coche |
| `closed_gain`, `closed_cutoff_hz` | Volumen y corte de agudos con el coche cerrado |
| `window`, `native_notices` | Ventana propia y avisos del juego |
| `menu`, `toggle`, `next`, `prev`, `play`, `volume_up`, `volume_down`, `search`, `library` | Teclas: una letra, un número, `F1` a `F24`, `Num0` a `Num9`, `Num+`, `Num-`, `MediaPlay`, `none`... |
| `share`, `control` en `[interop]` | Dejar que otros mods vean qué suena y que lo controlen |
| `wheel_station` | **No recomendado.** VISE sustituye una emisora original hasta reiniciar el juego |

## Límites conocidos

- **El volumen de radio del juego no se sigue.** No he encontrado una función documentada para leerlo; Vice Audio tiene su propio volumen.
- No se puede añadir una emisora con nombre e icono propios sin sustituir una original o escribir en la memoria del juego.
- **El gimnasio no se distingue de otras actividades.** El juego dice que el personaje está en una, no en cuál. La música sigue en todas.
- Los auriculares añadidos por otros mods no se reconocen; usa el modo manual.
- Vice Music se dibuja encima del móvil: si lo giras o la cámara lo mueve, no lo acompaña.
- Vice Music no abre desde el menú de pausa del juego: mientras está en pausa, el juego no llama a los mods.
- No sabe si estás en un túnel: no hay una función verificada para ello.
- No detecta sesiones en línea. Úsalo solo en modo historia.

## Si algo va mal

- **F6 y F3 no hacen nada:** ejecuta `Comprobar.cmd`. Con LMB 0.9.1, lo más probable es que VISE esté en `bin`.
- **Errores repetidos:** el mod se aparta, devuelve la radio original y lo intenta de nuevo a los 10, 30 y 120 segundos. Después se apaga hasta reiniciar.
- **Dos arranques que acaban mal:** el siguiente es en modo seguro, con la emisora apagada y sin ventana, Spotify ni `wheel_station`. Tus ajustes no cambian.
- **Otro mod de radio cargado** (TheBigRadVIo, AuxVI, Custom Radio, GTA6 FM, ViceRadio): Vice Audio no se puede encender y te dice con cuál choca. Quita uno de los dos y reinicia.
- **La actualización va peor:** `Version-Anterior.cmd`.
- **Nada funciona:** borra `plugins\ViceAudio.asi`. Con eso basta para que el juego arranque sin el mod.

## Desinstalar

Ejecuta `Desinstalar.cmd`, del paquete o de `plugins\ViceAudio`. Borra el mod, su configuración, el historial y los accesos de Spotify, y revierte `vise.ini`. Pregunta antes de borrar tu música y tus listas.
