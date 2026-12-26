# Guía de uso

Vice Audio 0.3.0 es un prototipo que **todavía no se ha probado dentro del juego**. Haz copia de tus partidas antes de usar cualquier mod.

## Requisitos

- Windows 11 y LMB funcionando.
- VISE instalado en LMB (deben estar `vise_core.dll` y `xinput1_4.dll` junto a `larp.exe`). El instalador no lo descarga.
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
| `Comprobar.cmd` | Muestra el estado sin cambiar nada; avisa de otros mods de radio |
| `Version-Anterior.cmd` | Vuelve a la versión que tenías antes de actualizar. Repítelo para deshacerlo |
| `Restaurar.cmd` | Revierte `vise.ini` y devuelve los ajustes de Vice Audio a su valor inicial. No desinstala |
| `Desinstalar.cmd` | Lo quita todo |

## Controles

| Acción | Teclado | Mando |
|---|---|---|
| Abrir o cerrar el menú | F6 | LB + cruceta abajo |
| Abrir Vice Music | Lo mismo, con el móvil en la mano | Lo mismo |
| Encender o apagar la emisora | F3 | Desde el menú |
| Moverse y cambiar valores | Flechas | Cruceta |
| Cambiar de página | Re Pág y Av Pág | LB y RB |
| Aceptar | Intro | A |
| Volver | Retroceso | B |
| Ponerse o quitarse los auriculares a mano | Sin tecla; asígnala en `headphones`, sección `[input]` | Desde el menú |

En la fila "cambiar canción", izquierda y derecha son anterior y siguiente; aceptar es reproducir o pausar.

El menú se cierra solo a los 12 segundos sin tocarlo. Se cambia en Ajustes.

Al encender Vice Audio se apaga la radio del juego, y al apagarla vuelve si estaba sonando. Si la apagaste en otro sitio, vuelve al regresar a él: al coche o a los auriculares. Si luego sintonizas una emisora original, Vice Audio se apaga y te deja la tuya.

## Auriculares

Vice Audio reconoce los **Clef Earbuds** y **Clef Headphones** que Jason y Lucía compran en el juego.

| Situación | Qué pasa |
|---|---|
| Bajas del coche con ellos puestos | La canción sigue, sin efecto de distancia |
| Caminas, corres, vas en bici o haces una actividad | Sigue |
| Te los quitas | Se pausa a los dos segundos |
| Nadas | Se calla hasta salir. Se cambia en "Callar al nadar" |
| Cambias de personaje | Sigue solo si el otro también los lleva |
| Bajas sin ellos | Se aplica "Al salir del coche", como hasta ahora |

La fila "Auriculares" de Ajustes tiene tres valores: **Auto**, **Puestos** y **Quitados**. Si Auto no acierta, elige tú; al hacerlo, el mod deja de mirar el vestuario.

Para encender la emisora a pie sirve lo mismo que en el coche: F3, el menú o la emisora de la rueda que hayas asignado.

## Vice Music

1. Saca el móvil del personaje.
2. Pulsa F6 o LB + cruceta abajo. Aparece sobre la pantalla del móvil.
3. Arriba y abajo cambian de fila; izquierda y derecha, de canción o de valor; aceptar reproduce o pausa. LB y RB cambian de canción desde cualquier fila.
4. B vuelve al móvil. Pulsar otra vez el atajo lleva al menú completo.

Muestra la carátula incluida en tus MP3 y FLAC, o `cover.jpg` o `folder.jpg` de la carpeta. Con Spotify, la que la aplicación entrega a Windows.

**Icono en el móvil (experimental).** En Ajustes puedes añadir un icono que abre Vice Music. Está apagado porque obliga a VISE a escribir en la memoria del móvil del juego, algo que sus autores no han probado y que podría cerrarlo. El atajo hace lo mismo sin ese riesgo.

## Listas

La página Listas muestra toda tu música, cada subcarpeta de `music` y tus listas `.m3u` y `.m3u8`.

- **Aceptar** usa la lista.
- En las `.m3u8`, **derecha** añade la canción que suena e **izquierda** la quita. No borra ninguna canción.
- "Nueva lista con esta canción" crea `Lista 1.m3u8`. Para cambiarle el nombre, renombra el archivo y elige "Volver a buscar música".

Las direcciones web y las rutas de red dentro de una lista se ignoran por seguridad.

## Emisora en la rueda

Vice Audio usa una emisora original como interruptor, sin modificarla:

1. Sintoniza en la rueda la emisora que quieras usar.
2. En Ajustes, fila "Emisora en la rueda", pulsa derecha.
3. Desde entonces, al sintonizarla suena Vice Audio. Las demás emisoras funcionan como siempre.

En la rueda se siguen viendo el nombre y el icono originales. Mientras esté elegida no oirás esa emisora; para recuperarla, pulsa izquierda en la misma fila o desinstala el mod.

## Misiones

| "Callar en misiones" | Qué hace |
|---|---|
| Si hace falta | Calla en las cinemáticas y cuando la misión controla la radio |
| Siempre | Calla durante toda la misión y devuelve la radio original |
| Nunca | Solo calla en las cinemáticas |

Al terminar, vuelve sola.

## Ray Reconstruction y XeSS Frame Generation 2x

1. En LMB elige XeSS como generador de fotogramas y 2x. Necesita `libxess_fg.dll` y `libxell.dll` en `bin\xess`.
2. En `vise.ini`, sección `[vise]`: `frame_gen_compat = safe`. El instalador te ofrece ponerlo. Impide que VISE enganche DirectX 12.
3. Para que la cruceta no mueva también el juego con el menú abierto, activa `LARP_TRAINER=1` en la configuración de LMB.

Otro mod que obligue a VISE a activar su overlay puede desactivar Frame Generation aunque Vice Audio no lo haga. Si notas menos fluidez con el menú abierto, pon `window = false`: quedan los atajos de teclado y los avisos nativos.

## Spotify

Abre la aplicación oficial, pulsa reproducir una vez, elige "Spotify" en la fila Fuente y usa los mismos controles. Vice Audio envía reproducir, pausar, siguiente y anterior mediante los controles multimedia de Windows.

Spotify se pausa en cargas, viajes rápidos, cambios de personaje y cinemáticas, y vuelve sola. Si la pausas tú, en la aplicación o en el menú, sigue en pausa hasta que la reanudes. Al cerrar el juego se pausa si la había puesto Vice Audio.

No hay audio espacial ni control de volumen para Spotify, porque su sonido no pasa por el mod. Sin auriculares, se pausa al bajar del coche, salvo que elijas que te acompañe.

## Configuración

`plugins\ViceAudio\vice-audio.ini`. Edítalo con el juego cerrado.

| Clave | Qué hace |
|---|---|
| `playlist` | Lista activa; vacío es toda la música |
| `missions` | `auto`, `always` o `never` |
| `wheel_carrier` | Emisora que enciende Vice Audio; `none` para ninguna |
| `auto_hide` | Segundos hasta cerrar el menú; 0 para no cerrarlo |
| `on_exit` | Sin auriculares. `world`: sigue sonando en el coche. `pause`: se detiene. `follow`: te acompaña |
| `headphones` en `[radio]` | `auto`, `on` o `off` |
| `headphones` en `[input]` | Tecla para ponerlos o quitarlos a mano |
| `swim_pause` | Callar al nadar |
| `phone_app` | Icono en el móvil. Experimental |
| `music_dir` | Otra carpeta de música |
| `volume` | Volumen propio, de 0 a 1 |
| `max_distance` | Metros a los que deja de oírse el coche |
| `closed_gain`, `closed_cutoff_hz` | Volumen y corte de agudos con el coche cerrado |
| `window`, `native_notices` | Ventana propia y avisos del juego |
| `menu`, `toggle`, `next`, `prev` | Teclas |
| `wheel_station` | **No recomendado.** VISE sustituye una emisora original hasta reiniciar el juego |

## Límites conocidos

- **El volumen de radio del juego no se sigue.** No he encontrado una función documentada para leerlo; Vice Audio tiene su propio volumen.
- No se puede añadir una emisora con nombre e icono propios sin sustituir una original o escribir en la memoria del juego.
- **El gimnasio no se distingue de otras actividades.** El juego dice que el personaje está en una, no en cuál. La música sigue en todas.
- Los auriculares añadidos por otros mods no se reconocen; usa el modo manual.
- Vice Music se dibuja encima del móvil: si lo giras o la cámara lo mueve, no lo acompaña.
- No detecta sesiones en línea. Úsalo solo en modo historia.

## Si algo va mal

- **Errores repetidos:** el mod se aparta, devuelve la radio original y lo intenta de nuevo a los 10, 30 y 120 segundos. Después se apaga hasta reiniciar.
- **Dos arranques que acaban mal:** el siguiente es en modo seguro, con la emisora apagada y sin ventana, Spotify ni `wheel_station`. Tus ajustes no cambian.
- **Otro mod de radio cargado** (TheBigRadVIo, AuxVI, Custom Radio, GTA6 FM, ViceRadio): Vice Audio no se puede encender y te dice con cuál choca. Quita uno de los dos y reinicia.
- **La actualización va peor:** `Version-Anterior.cmd`.
- **Nada funciona:** borra `plugins\ViceAudio.asi`. Con eso basta para que el juego arranque sin el mod.

## Desinstalar

Ejecuta `Desinstalar.cmd`, del paquete o de `plugins\ViceAudio`. Borra el mod, su configuración y revierte `vise.ini`. Pregunta antes de borrar tu música y tus listas.
