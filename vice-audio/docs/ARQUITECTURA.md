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
| `core/recovery` | Pausa ante errores y modo seguro | Sí |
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
| Spotify | Llamadas a Windows | Dormido si la fuente es local; cada espera tiene un máximo de 2 s y se interrumpe al cerrar |
| Guardado | Escribir el INI y la marca de arranque | Archivo temporal y renombrado |

Si el juego deja de llamar a `tick` durante 1,5 s (pausa, carga), el audio local se silencia solo.

## Adaptarlo a otra versión o SDK

1. Nueva versión con los mismos hashes documentados: actualiza `third_party/vise-sdk` y la versión admitida en `ViseAdapter::check`.
2. Otro SDK: escribe una clase que implemente `GameAdapter` (cuatro funciones) y su punto de entrada. El resto no cambia.
3. Ejecuta `tools/check_natives.py` con la tabla de VISE de esa versión, `ctest`, y repite el protocolo de [PRUEBAS.md](PRUEBAS.md) en el juego.
