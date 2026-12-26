# Arquitectura

```
juego ─ VISE ─ plugin.cpp ─ ViseAdapter ┐
                input_win ──────────────┤
                                        App (lógica) ─ Engine (audio) ─ WASAPI
                overlay_win ─ scene ────┤
                smtc_win (Spotify) ─────┘
```

| Módulo | Responsabilidad | Portable |
|---|---|---|
| `core/app` | Emisora, reparto con la radio del juego, menú, persistencia | Sí |
| `core/acoustics` | Abertura del coche, distancia, filtro y panorama | Sí |
| `core/library`, `core/config` | Escaneo, etiquetas, listas M3U, INI | Sí |
| `core/recovery` | Pausa ante errores, reintentos espaciados, cierre acotado y modo seguro | Sí |
| `core/radio_guard` | Recordar si el mod apagó la radio original y devolverla | Sí |
| `core/conflict` | Reconocer otros mods de radio por su ruta y confirmar el conflicto | Sí |
| `media/media_control` | Decidir reproducir o pausar (`MediaPilot`) y el hilo que lo cumple (`MediaWorker`) | Sí |
| `audio/engine`, `audio/dsp` | Decodificación, fundidos, cola y proceso en tiempo real | Sí |
| `game/adapter.h` | Frontera con el juego | Sí |
| `plugin/vise_adapter` | Traducción a nativas de VISE | Sí |
| `ui/scene` | Composición del menú a cualquier resolución | Sí |
| `ui/overlay_win`, `media/smtc_win`, `plugin/*_win` | Ventana, Spotify, teclado y mando | Windows |

## Hilos

| Hilo | Hace | Regla |
|---|---|---|
| Script del juego | `App::tick`, nativas | Sin disco ni esperas largas |
| Audio (WASAPI) | `Engine::render` | Sin bloqueos, sin memoria dinámica |
| Trabajo de audio | Escanear, decodificar, abrir el dispositivo | Llena una cola de 341 ms |
| Ventana | Dibujar el menú | Dormido si no hay nada que mostrar; la ventana se destruye a los 10 s |
| Spotify | Llamadas a Windows | Dormido si la fuente es local; cada espera tiene un máximo de 2 s y se acorta al cerrar |
| Guardado | Escribir el INI y la marca de arranque; buscar otros mods de radio | Archivo temporal y renombrado |

Si el juego deja de llamar a `tick` durante 1,5 s (pausa, carga), el audio local se silencia solo.

## Spotify: objetivo en lugar de órdenes

En cada fotograma el juego publica un objetivo: `Off`, `Hold` (en silencio) o `Play`. No espera respuesta. El hilo de Spotify compara el objetivo con lo que suena y envía como mucho una orden, tras comprobar que el objetivo no ha cambiado. El objetivo sirve de latido: si faltan durante 1,5 s, `Play` pasa a valer `Hold`.

Solo pausa lo que puso el mod. Un silencio de más de un segundo que nadie pidió se toma como pausa del usuario.

## Devolver la radio original

`RadioGuard` anota cuándo la apaga el mod. Al devolverla espera a que haya coche, control del jugador y ninguna misión al mando, y lo intenta hasta 4 veces. Si el jugador sintoniza algo, la cuenta se cancela.

VISE no admite nativas durante `vise_plugin_shutdown`. La deuda pasa a la siguiente instancia mediante una variable de entorno del proceso, que desaparece al cerrar el juego.

## Adaptarlo a otra versión o SDK

1. Nueva versión con los mismos hashes documentados: actualiza `third_party/vise-sdk` y la versión admitida en `ViseAdapter::check`.
2. Otro SDK: escribe una clase que implemente `GameAdapter` (cuatro funciones) y su punto de entrada. El resto no cambia.
3. Ejecuta `tools/check_natives.py` con la tabla de VISE de esa versión, `ctest`, y repite el protocolo de [PRUEBAS.md](PRUEBAS.md) en el juego.
