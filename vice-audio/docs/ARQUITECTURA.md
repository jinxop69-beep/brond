# Arquitectura

```
juego ─ VISE ─ plugin.cpp ─ ViseAdapter ┐
                input_win ──────────────┤
                                        App (lógica) ─ Engine (audio) ─ WASAPI
                overlay_win ─ scene ────┤
                smtc_win (Spotify) ─────┤
                mixer_win (su volumen) ─┤
                interop (otros mods) ───┘
```

| Módulo | Responsabilidad | Portable |
|---|---|---|
| `core/app` | Emisora, reparto con la radio del juego, ajustes, persistencia | Sí |
| `core/shell`, `core/view` | Contrato de una aplicación del móvil, avisos y descripción de lo que se ve | Sí |
| `plugin/native_phone` | Reproductor de texto en la pantalla Ajustes del móvil: comprobar, tomar y devolver. Solo usa la tabla `gameui` de VISE | Sí |
| `core/music_app` | Vice Music: páginas y navegación | Sí |
| `core/context` | Situación del personaje, si lleva auriculares y por dónde suena la música | Sí |
| `core/wardrobe` | Buscar los auriculares en el vestuario, por partes | Sí |
| `core/cover` | Leer carátulas y validar sus medidas | Sí |
| `core/acoustics` | Abertura del coche, distancia, filtro y panorama | Sí |
| `core/library`, `core/config` | Biblioteca, búsqueda, listas M3U, historial, sesión, INI | Sí |
| `core/recovery` | Pausa ante errores, reintentos espaciados, cierre acotado y modo seguro | Sí |
| `core/radio_guard` | Recordar si el mod apagó la radio original y devolverla | Sí |
| `core/radio_dial` | Qué ha elegido el jugador en la rueda, y por qué no se hace caso cuando no se hace | Sí |
| `core/conflict` | Reconocer otros mods de radio por su ruta y confirmar el conflicto | Sí |
| `media/media_control` | Decidir reproducir o pausar (`MediaPilot`) y el hilo que lo cumple (`MediaWorker`) | Sí |
| `media/level` | Volumen de Spotify: recordar el del usuario (`LevelKeeper`) y moverlo con suavidad (`LevelWorker`) | Sí |
| `core/links` | Validar y guardar enlaces de Spotify | Sí |
| `core/interop` | Estado y órdenes para otros mods; ver [API.md](API.md) | Sí |
| `audio/engine`, `audio/dsp` | Decodificación, fundidos, cola y proceso en tiempo real | Sí |
| `game/adapter.h` | Frontera con el juego | Sí |
| `plugin/vise_adapter` | Traducción a nativas de VISE | Sí |
| `plugin/own_station` | Añadir la emisora propia. **Única parte que escribe en la memoria del juego**, y solo en su lista de emisoras. La búsqueda por patrones, en `own_station_win` | Sí |
| `ui/scene` | Composición de la interfaz a cualquier resolución | Sí |
| `ui/overlay_win`, `media/smtc_win`, `media/mixer_win`, `plugin/*_win` | Ventana, Spotify, mezclador, teclado, mando y portapapeles | Windows |

## Hilos

| Hilo | Hace | Regla |
|---|---|---|
| Script del juego | `App::tick`, nativas | Sin disco ni esperas largas |
| Audio (WASAPI) | `Engine::render` | Sin bloqueos, sin memoria dinámica |
| Trabajo de audio | Decodificar, abrir el dispositivo | Llena una cola de 341 ms. No lee carátulas ni listas |
| Disco | Biblioteca, listas, búsqueda, carátulas, historial, sesión y saltos dentro de una canción | Prioridad baja; termina lo encargado antes de cerrar |
| Ventana | Dibujar Vice Music y los avisos, descodificar la carátula | Dormido si no hay nada que mostrar; la ventana se destruye a los 10 s |
| Spotify | Llamadas a Windows | Dormido si la fuente es local; cada espera tiene un máximo de 2 s y se acorta al cerrar |
| Volumen de Spotify | Mezclador de Windows y apunte en disco | Dormido si no hay nada que mover ni devolver; reintentos espaciados si Windows falla |
| De otros mods | `get_state`, `command`, `quiet`, `host_ui` | Solo copian o apuntan bajo un cerrojo breve; las órdenes las cumple el hilo del juego |
| Guardado | Abrir enlaces, leer el portapapeles, escribir el INI y la marca de arranque; buscar otros mods de radio | Archivo temporal y renombrado |

Si el juego deja de llamar a `tick` durante 1,5 s (pausa, carga), el audio local se silencia solo, o baja si así se ha elegido, durante 10 minutos como mucho.

La biblioteca es una foto inmutable compartida. El hilo de disco prepara la siguiente y la publica entera; quien esté usando la anterior termina con ella. La memoria se libera en el hilo de disco, nunca en el del juego.

## De la situación a la música

```
GameState ─ EarsTracker (¿auriculares?) ─ ContextMachine (¿dónde está?) ─┐
         └─ MomentTracker (¿habla, pelea, llama?) ─────────────────────────┴─ mix_of (¿por dónde y a qué volumen?)
```

| Situación | Local | Spotify |
|---|---|---|
| En el coche | Interior | Suena |
| Con auriculares, también en actividad | Estéreo directo | Suena |
| Nadando con auriculares | Según el ajuste | Según el ajuste |
| A pie sin auriculares | Según `on_exit` | Según `on_exit`; en `world`, pausa cuando deja de oírse. Si el mezclador no responde, pausa al salir |
| Misión que controla la radio | Silencio | Pausa |
| Cinemática, cambio de personaje, carga, juego en pausa | Según el ajuste; de fábrica, silencio | Según el ajuste; de fábrica, pausa |

Los cambios esperan a confirmarse: 1,5 s para quitarse los auriculares (4 s en una actividad), 1,5 s para nadar y 0,75 s para una carga. Como coche y auriculares comparten el objetivo `Play`, pasar de uno a otro no genera órdenes.

`EarsTracker` guarda un estado por personaje. El vestuario confirmado manda siempre. Solo si no se puede leer se acepta como indicio que la radio del juego suene a pie; el indicio se anula en cuanto hay un dato confirmado, al subir a un vehículo o al cambiar de personaje. Si el vestuario deja de responder, lo último confirmado vale 3 minutos.

## Preparado para Vice Experience

Vice Audio puede pasar a ser el módulo Vice Music de un paquete mayor. Lo reutilizable no sabe de música:

| Pieza | Para qué serviría |
|---|---|
| `PhoneApp` (`core/shell.h`) | Cada aplicación recibe pulsaciones y describe lo que se ve. No dibuja ni conoce Windows o el juego |
| `View` y `build_scene` | Un mismo dibujo para todas las aplicaciones, a cualquier tamaño |
| `Notices` | Avisos de uno en uno, sin repetirse |
| `ContextMachine`, `MomentTracker`, `EarsTracker` | Situación del personaje |
| `GameAdapter` y `Demand` | Preguntar al juego solo lo que alguien necesita |
| `MusicHost` | Lo que Vice Music pide a quien la aloja |
| `Interop` | Usar Vice Music desde fuera, sin compartir código: la vía recomendada. Ver [API.md](API.md) |

`View` conserva hoy un formato propio de música (el reproductor). Otra aplicación necesitaría añadir el suyo. No hay ningún otro módulo empezado.

## Spotify: objetivo en lugar de órdenes

En cada fotograma el juego publica un objetivo: `Off`, `Hold` (en silencio) o `Play`. No espera respuesta. El hilo de Spotify compara el objetivo con lo que suena y envía como mucho una orden, tras comprobar que el objetivo no ha cambiado. El objetivo sirve de latido: si faltan durante 1,5 s, `Play` pasa a valer `Hold`.

Solo pausa lo que puso el mod. Un silencio de más de un segundo que nadie pidió se toma como pausa del usuario.

## Volumen de Spotify

`App` calcula el mismo `AcousticTarget` que para la música local y `level_of` lo reduce a volumen y lado. `LevelWorker` recibe ese objetivo en cada fotograma, que también sirve de latido, y escribe en Windows como mucho cada 25 ms.

`LevelKeeper` guarda lo que tenía el usuario y lo que escribió el mod. Si Windows muestra otra cosa, la ha cambiado el usuario y se respeta. Un valor cuenta como escrito solo cuando se lee después en Windows; que lo acepte no basta. El apunte en disco se escribe antes del primer cambio, y sin él no se toca nada; se borra después de devolver el último. Cada salida de Spotify se trata por separado y al cerrar hay hasta cuatro intentos. Contiene números y una huella de la sesión, no rutas ni nombres.

Si algo falla aquí, `ready()` pasa a falso y Spotify vuelve a comportarse como en 0.4.0.

## Devolver la radio original

`RadioGuard` anota cuándo la apaga el mod. Hay una para el coche y otra para los auriculares. Al devolverla espera a que el jugador esté en ese sitio, con el control y sin ninguna misión al mando, y lo intenta hasta 4 veces. Si el jugador sintoniza algo, la cuenta se cancela.

VISE no admite nativas durante `vise_plugin_shutdown`. La deuda pasa a la siguiente instancia mediante una variable de entorno del proceso, que desaparece al cerrar el juego.

## Adaptarlo a otra versión o SDK

1. Nueva versión con los mismos hashes documentados: actualiza `third_party/vise-sdk` y la versión admitida en `ViseAdapter::check`.
2. Otro SDK: escribe una clase que implemente `GameAdapter` (cuatro funciones obligatorias; las del móvil son opcionales) y su punto de entrada. El resto no cambia.
3. Ejecuta `tools/check_natives.py` con la tabla de VISE de esa versión, `ctest`, y repite el protocolo de [PRUEBAS.md](PRUEBAS.md) en el juego.
