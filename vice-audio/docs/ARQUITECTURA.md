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
| `core/library`, `core/config` | Escaneo, etiquetas, lista, INI | Sí |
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
| Ventana | Dibujar el menú | Dormido si no hay nada que mostrar |
| Spotify | Llamadas a Windows | Dormido si la fuente es local; cada espera tiene un máximo de 2 s |
| Guardado | Escribir el INI | Archivo temporal y renombrado |

Si el juego deja de llamar a `tick` durante 1,5 s (pausa, carga), el audio local se silencia solo.

## Adaptarlo a otra versión o SDK

1. Nueva versión con los mismos hashes documentados: actualiza `third_party/vise-sdk` y la versión admitida en `ViseAdapter::check`.
2. Otro SDK: escribe una clase que implemente `GameAdapter` (cuatro funciones) y su punto de entrada. El resto no cambia.
3. Ejecuta `ctest` y repite el protocolo de [PRUEBAS.md](PRUEBAS.md) en el juego.
