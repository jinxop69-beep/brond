# Interfaz para otros mods (versión 1)

Permite que otro mod cargado en el mismo juego sepa qué hace Vice Music y le pida cosas. Es opcional en los dos sentidos: Vice Music funciona sin nadie al otro lado, y tu mod debe funcionar sin Vice Music.

**Estado:** compilada y probada con un juego simulado, en Windows. No se ha usado dentro de GTA VI ni con un mod ajeno.

| Puede | No puede |
|---|---|
| Leer la canción, el estado, la fuente y por dónde se oye | Recibir el sonido, ni el de Spotify ni el local |
| Pausar, reanudar, cambiar de canción, volumen y fuente | Leer la biblioteca, las listas, el historial o los accesos |
| Bajar o callar la música un rato | Subirla por encima de lo que eligió el jugador |
| Mostrar su propia interfaz en lugar de la de Vice Music | Dibujar dentro de la de Vice Music |

Solo sirve para mods nativos (`.asi` o `.dll`). Un script Luau de VISE no puede llamar a funciones exportadas por otro complemento.

## Empezar

Copia [`include/vice_music_api.h`](../include/vice_music_api.h), incluida también en el paquete en tu proyecto: es lo único que hace falta, y puedes usarla en cualquier mod. Sirve para C y C++. No enlaces con `ViceAudio.asi`.

```c
#include "vice_music_api.h"

static vice_music_client vm;              /* a cero */

void cada_pocos_segundos(void) {          /* si aún no hay conexión */
    if (!vm.module) vice_music_connect(&vm);
}

void cada_fotograma(void) {
    vice_music_state_v1 s = {0};
    if (!vm.module) return;
    s.size = sizeof s;
    if (vm.api.get_state(&s) == VICE_MUSIC_NOT_RUNNING) {
        vice_music_disconnect(&vm);       /* se ha cerrado o recargado: vuelve a conectar luego */
        return;
    }
    /* s.title, s.artist, s.flags & VICE_MUSIC_PLAYING ... */
}

void al_descargar(void) { vice_music_disconnect(&vm); }
```

`vice_music_connect` busca entre los módulos cargados el que exporta `vice_music_get_api`, se llame como se llame, y lo retiene. Mientras esté retenido, sus funciones son válidas aunque Vice Music se cierre: responden `NOT_RUNNING`. El orden de carga da igual si lo reintentas.

## Reglas

- Se puede llamar desde cualquier hilo. Ninguna función espera al juego.
- El estado se copia y se renueva unas diez veces por segundo. `age_ms` dice su antigüedad.
- Las órdenes se cumplen en el siguiente fotograma, cuatro como mucho en cada uno. `OK` significa aceptada, no terminada: con Spotify, el resultado se ve en el estado cuando su aplicación responde.
- Mira `can` antes de mostrar un botón: el bit `1u << orden` dice si ahora se puede. Así no enseñas controles que no funcionan.
- Con el juego en pausa, el estado lleva `GAME_STOPPED` y las órdenes se rechazan. No se guardan para después.
- `client` es el nombre de tu mod: de 1 a 31 caracteres ASCII visibles.
- No es una barrera de seguridad: cualquier mod del proceso puede presentarse con otro nombre.

## Funciones

| Función | Para qué |
|---|---|
| `get_state(out)` | Copia el estado. Pon antes `out->size` |
| `command(client, orden, valor)` | Lo que pida el **jugador** en tu mod |
| `quiet(client, nivel, ms)` | Bajarla o callarla durante una escena tuya |
| `host_ui(client, ms)` | Tu mod muestra la interfaz; la de Vice Music se retira |

### Órdenes

| Orden | Valor |
|---|---|
| `PLAY`, `PAUSE`, `NEXT`, `PREVIOUS`, `OPEN_UI`, `CLOSE_UI` | Se ignora |
| `SET_STATION` | 1 encender, 0 apagar. Al apagar vuelve la radio original |
| `SET_VOLUME` | De 0 a 1. Con Spotify, desde 0,05 |
| `SET_SOURCE` | `VICE_MUSIC_LOCAL` o `VICE_MUSIC_SPOTIFY` |
| `SEEK` | Segundos desde el principio |

Repetir `PAUSE` no reanuda, y repetir `PLAY` no pausa. Una pausa pedida así cuenta como pausa del jugador: la música no vuelve sola.

### Bajar la música en una escena

Usa `quiet`, no `PAUSE` ni `SET_VOLUME`:

```c
vm.api.quiet("MiMod", 0.3f, 1000);   /* repítelo cada medio segundo mientras dure */
vm.api.quiet("MiMod", 1, 0);         /* al terminar */
```

La petición caduca sola, 30 segundos como mucho. Si tu mod falla, la música vuelve. No cambia los ajustes del jugador ni levanta una pausa suya. Si varios mods piden a la vez, manda el nivel más bajo. Con nivel 0, Spotify se pausa y después se reanuda.

### Mostrar tu propia interfaz

Mientras renueves `host_ui`, Vice Music no abre su ventana, retira su icono del móvil y no avisa de las canciones. Así nunca hay dos aplicaciones de música. Caduca a los 10 segundos como mucho. Solo un mod a la vez; el segundo recibe `BUSY`. F3 y las teclas de música siguen funcionando.

## Respuestas

| Valor | Significado |
|---|---|
| `OK` | Aceptada |
| `NOT_RUNNING` | Cerrado, recargándose o en modo seguro |
| `DENIED` | El jugador lo ha desactivado |
| `UNAVAILABLE` | Ahora no se puede; mira `can` |
| `BAD_ARGUMENT` | Valor, tamaño o nombre no válido |
| `BUSY` | Hay 16 peticiones pendientes, u otro mod muestra la interfaz |
| `BAD_VERSION` | Esa versión de la interfaz no existe |

## Qué decide el jugador

En `vice-audio.ini`, con el juego cerrado:

```ini
[interop]
share = true     ; otros mods pueden ver qué suena
control = true   ; pueden pausar, bajar la música o mostrar su interfaz
```

Nada sale del juego: no hay red, archivos ni memoria compartida.

## Compatibilidad futura

Las versiones nuevas solo añadirán campos al final. Un mod compilado con la versión 1 seguirá recibiendo la versión 1.

## Vice Experience

El paquete futuro no necesita nada especial: sería un mod más que usa esta interfaz.

1. Se conecta si encuentra Vice Music; si no, oculta su apartado de música.
2. Muestra su aplicación con `get_state` y `command`, y mantiene `host_ui` mientras exista. Un solo icono y una sola interfaz.
3. Baja la música en sus escenas con `quiet`.

Si Vice Experience se quita o falla, la interfaz de Vice Music vuelve en 10 segundos como mucho. Esta versión no incluye nada de Vice Experience.

Lo que haría falta añadir para igualar por completo la aplicación actual: biblioteca, búsqueda, listas, cola y carátula. No están en la versión 1.
