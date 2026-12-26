# Vice Music 0.6.0 y LMB Moonshot

Revisado el 26 de diciembre de 2026, leyendo el código de LMB 0.9.1 (`8e9044a`) y VISE. **No lo he ejecutado con el juego.**

## Lo que tienes que saber

**Con LMB 0.9.1, la VISE que instala su lanzador no se carga, y sin VISE no hay Vice Music.** Vice Music no puede arreglarlo: lo tiene que corregir LMB. Mientras tanto:

1. Cierra el juego.
2. Instala VISE con su `Install-VISE.cmd` en la carpeta principal de LMB, la que contiene `larp.exe`, no en `bin`.
3. Ejecuta el `Instalar.cmd` de Vice Music. Si la tenías en `bin`, copia allí tus ajustes, listas y música.
4. Abre el juego una vez, ciérralo y ejecuta `Comprobar.cmd`. Lee `vise.log` y te dice si VISE cargó Vice Audio.

A dos personas les ha funcionado poner VISE junto a `larp.exe` (LMB #974); otra dice que a ella no. No está garantizado.

## Qué ha cambiado en LMB

| Antes | Moonshot (0.9) | Efecto |
|---|---|---|
| `bin\larp.exe` | `larp.exe` en la carpeta principal, con `larp_runtime.dll` y `larp_hal.dll` | El instalador de 0.5.0 no reconocía bien el sitio ni detectaba el juego abierto |
| VISE en `bin` | El lanzador la sigue poniendo en `bin`, pero `larp.exe` solo busca `xinput1_4.dll` a su lado | VISE no se carga |
| – | Carga `.dll` y `.asi` propios desde `mods` | No nos sirve: Vice Music necesita las funciones de VISE |
| – | `larp.exe` convierte el juego y cambia el principio de algunas funciones | VISE 1.0.1 pierde el móvil y parte de su interfaz (VISE #535) |
| – | Puede alargar el búfer de sonido (`LARP_AUDIO_DEVICE_MS`, apagado de fábrica) | Compatible. Si lo activas, la música puede responder con algo más de retraso |

En el informe de 0.5.0 escribí que LMB 0.9.1 no tenía ningún efecto en Vice Audio. **Era incorrecto**: miré las funciones que usa el mod, no el cambio de carpeta.

## Corrección #1051 de LMB

| | |
|---|---|
| Estado | **Abierta.** Sin fusionar, sin revisiones y fuera de cualquier versión publicada |
| Qué hace | Si no hay `xinput1_4.dll` junto a `larp.exe`, la busca en `bin`. También mira `bin\mods` |
| Pruebas | Su autor dice que pasan las suyas y que falta comprobarla en el juego |
| Orden | La carpeta principal va primero |

Por eso no he cambiado la integración contando con ella. El instalador funciona con y sin #1051: si VISE está en la carpeta principal, la usa, que es lo que LMB prefiere en ambos casos. Si solo está en `bin`, instala ahí y avisa. Si #1051 se publica, esa instalación empezará a cargar sin tocar nada; el aviso de `Comprobar.cmd` seguirá saliendo, pero la línea de `vise.log` dirá la verdad.

## VISE

| Tema | Estado | Qué hace Vice Music |
|---|---|---|
| Elegir la carpeta principal con Moonshot | En su rama principal, sin publicar. La 1.0.1 no lo hace sola | El instalador lo explica |
| Móvil no disponible (#535) | Corregido en su rama principal (`3e0f6ac`), sin publicar | "Icono en el móvil" pone "No disponible" y no hace nada. F6 abre Vice Music en su propio panel |
| ABI y nativas | La cabecera es idéntica y las 44 nativas coinciden | Sin cambios |

No recomiendo compilar versiones de desarrollo de VISE. Espera a la siguiente publicada.

## XeSS Frame Generation, DLSS y Ray Reconstruction

Vice Music sigue sin tocar DirectX, la cadena de presentación ni el overlay de VISE. En esta versión no cambia nada de su ventana ni de su dibujo.

| Comprobación | Resultado |
|---|---|
| `frame_gen_compat = safe` en VISE | Mismo significado que antes; sigue siendo lo recomendado |
| Ventana de Vice Music | LMB la ignora al buscar la del juego, por sus estilos de ventana transparente |
| Archivos de XeSS | `Comprobar.cmd` los busca en `xess` y en `bin\xess`, como hace LMB |
| Los tres activos a la vez con Vice Music | **Sin comprobar.** Necesita tu equipo; los pasos están en `PRUEBAS.md` |

## Sin duplicados

- Una segunda copia de Vice Audio en otra carpeta no arranca, y lo anota en el registro.
- El instalador no borra la copia antigua de `bin`, pero avisa de que ya no se usa.
- Si otro mod muestra la interfaz de música, Vice Music retira la suya y su icono. Ver `API.md`.
