# Guía de uso

Vice Audio 0.1.0 es un prototipo que **todavía no se ha probado dentro del juego**. Haz copia de tus partidas antes de usar cualquier mod.

## Requisitos

- Windows 11 y LMB funcionando.
- VISE instalado en la carpeta `bin` de LMB (deben estar `vise_core.dll` y `xinput1_4.dll` junto a `larp.exe`). El instalador no lo descarga.
- Versión 1.0.2.1 del juego. Con otra, el mod no se activa y lo anota en el registro de VISE.

## Instalar

1. Cierra el juego y extrae el paquete completo.
2. Opcional: comprueba el sonido sin el juego con `vice-audio-lab.exe "C:\ruta\a\tu\musica"`. Simula durante 32 segundos que sales del coche y te alejas.
3. Ejecuta `Instalar.cmd`. Busca LMB en `%LOCALAPPDATA%\AmericasLauncher\sources`; si no lo encuentra, te pide la carpeta `bin`.
4. Copia tu música en `bin\plugins\ViceAudio\music`. Admite subcarpetas. M4A y WMA no están soportados.

`Comprobar.cmd` muestra el estado sin cambiar nada.

## Controles

| Acción | Teclado | Mando |
|---|---|---|
| Abrir o cerrar el menú | F6 | LB + cruceta abajo |
| Encender o apagar la emisora | F3 | Desde el menú |
| Moverse y cambiar valores | Flechas | Cruceta |
| Aceptar | Intro | A |
| Volver | Retroceso | B |

En la fila "cambiar canción", izquierda y derecha son anterior y siguiente; aceptar es reproducir o pausar.

Al encender Vice Audio se apaga la radio del juego. Si luego sintonizas una emisora original, Vice Audio se apaga y te deja la tuya.

## Ray Reconstruction y XeSS Frame Generation 2x

1. En LMB elige XeSS como generador de fotogramas y 2x. Necesita `libxess_fg.dll` y `libxell.dll` en `bin\xess`.
2. En `vise.ini`, sección `[vise]`: `frame_gen_compat = safe`. El instalador te ofrece ponerlo. Impide que VISE enganche DirectX 12.
3. Para que la cruceta no mueva también el juego con el menú abierto, activa `LARP_TRAINER=1` en la configuración de LMB.

Otro mod que obligue a VISE a activar su overlay puede desactivar Frame Generation aunque Vice Audio no lo haga. Si notas menos fluidez con el menú abierto, pon `window = false`: quedan los atajos de teclado y los avisos nativos.

## Spotify

Abre la aplicación oficial, elige "Spotify" en la fila Fuente y usa los mismos controles. Vice Audio envía reproducir, pausar, siguiente y anterior mediante los controles multimedia de Windows. No hay audio espacial ni control de volumen para Spotify, porque su sonido no pasa por el mod.

## Configuración

`bin\plugins\ViceAudio\vice-audio.ini`. Edítalo con el juego cerrado.

| Clave | Qué hace |
|---|---|
| `on_exit` | `world`: sigue sonando en el coche. `pause`: se detiene. `follow`: te acompaña |
| `music_dir` | Otra carpeta de música |
| `volume` | Volumen propio, de 0 a 1 |
| `max_distance` | Metros a los que deja de oírse el coche |
| `closed_gain`, `closed_cutoff_hz` | Volumen y corte de agudos con el coche cerrado |
| `window`, `native_notices` | Ventana propia y avisos del juego |
| `menu`, `toggle`, `next`, `prev` | Teclas |
| `wheel_station` | **Experimental.** Ocupa un hueco de la rueda de emisoras hasta reiniciar |

## Límites conocidos

- **El volumen de radio del juego no se sigue.** No he encontrado una función documentada para leerlo; Vice Audio tiene su propio volumen.
- La rueda de emisoras viene desactivada: la función de VISE sustituye una emisora original y sus autores aún no la han probado en el juego.
- No detecta sesiones en línea. Úsalo solo en modo historia.

## Desinstalar

Ejecuta `Desinstalar.cmd`, del paquete o de `bin\plugins\ViceAudio`. Borra el mod, su configuración y revierte `vise.ini`. Pregunta antes de borrar tu música.
