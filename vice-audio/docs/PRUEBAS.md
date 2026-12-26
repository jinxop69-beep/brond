# Pruebas

## Resumen

| Dónde | Qué demuestra |
|---|---|
| Automáticas | El código funciona frente a un anfitrión VISE **simulado** |
| Dentro de GTA VI | **Ninguna realizada todavía** |

El mundo simulado responde como dice la documentación de VISE. Si una función se comporta de otra forma en el juego, estas pruebas no lo detectan.

## Automáticas

Ejecutadas el 26 de diciembre de 2026.

| Prueba | Linux | Wine 9 | Windows real (GitHub Actions, MSVC) |
|---|---|---|---|
| Núcleo: configuración, etiquetas, lista, acústica, motor, formatos, lógica | Pasa | Pasa | Pasa |
| Núcleo con AddressSanitizer y UBSan; con ThreadSanitizer | Pasa | – | – |
| Adaptador de VISE: forma de las llamadas, errores, versión no admitida | Pasa | Pasa | Pasa |
| Menú dentro de pantalla de 800×600 a 3840×2160 | Pasa | – | Pasa |
| Cargar el `.asi`, encender, abrir el menú, cerrar, descargar y recargar | – | Pasa | Pasa |
| Sonido real por WASAPI, grabado y medido | – | Pasa | Sin tarjeta de sonido |
| Instalador y desinstalador | PowerShell 7 | – | Windows PowerShell 5.1 |

Medidas de sonido en la grabación con Wine (tonos de 200 Hz y 4 kHz):

| Situación | Izquierda | Derecha | 4 kHz respecto a 200 Hz |
|---|---|---|---|
| Dentro | 0,240 | 0,240 | 100 % |
| Fuera a 6 m, coche a la derecha, cerrado | 0,005 | 0,031 | 1 % |
| Igual, puerta delantera abierta | 0,009 | 0,055 | 30 % |
| A 100 m | 0 | 0 | – |

Después de esta medida se redujo el panorama máximo de 0,85 a 0,70, así que la diferencia entre canales es ahora menor.

Coste, medido fuera del juego:

| Medida | Valor |
|---|---|
| Decodificar y procesar MP3 de 320 kbps | 0,2 % de un núcleo (Linux) |
| Tarea de audio de 10 ms | 7 µs de media (Linux) |
| Tick completo | 15 µs de media, 1,5 ms el peor de 720 (Windows de GitHub) |
| Llamadas nativas por fotograma, peor caso | 7 |

**Sin probar en ninguna parte:** Spotify con la aplicación real, mando físico, página de mando de LMB, avisos nativos, rueda de emisoras, y convivencia con DLSS, Ray Reconstruction y XeSS FG.

## Protocolo dentro del juego

Hazlo en orden y para en el primer fallo. Usa una partida de prueba.

| Nº | Paso | Resultado esperado |
|---|---|---|
| 1 | Sin Vice Audio: RR y XeSS FG 2x activos. Anota FPS y latencia en un punto fijo | Referencia |
| 2 | Instala y arranca | En el registro de VISE: `[Vice Audio] Listo` |
| 3 | Repite la medida del paso 1 con la emisora apagada | Mismos FPS; FG sigue activo |
| 4 | Sube a un coche y pulsa F3 | Calla la radio original y suena tu música |
| 5 | Repite la medida con música sonando | Mismos FPS; FG sigue activo |
| 6 | Pulsa F6 y muévete por el menú | Se ve encima del juego; FG sigue activo; anota FPS |
| 7 | Sintoniza una emisora original | Vice Audio se apaga |
| 8 | Enciéndela y baja del coche. Rodéalo y aléjate | Dirección correcta, se apaga hacia los 45 m |
| 9 | Abre y cierra puertas; rompe una ventanilla | Más claro al abrir. Si cambia otra ventanilla, los índices no coinciden |
| 10 | Pausa, viaje rápido, cinemática, cambio de personaje, muerte | Silencio y vuelta correcta |
| 11 | Mando: LB + cruceta abajo, con `LARP_TRAINER=1` | El menú responde y el juego no |
| 12 | Spotify abierto, fuente Spotify | Reproducir, pausar, siguiente, anterior y título |
| 13 | Sal del juego y vuelve a entrar | Volumen y opciones conservados; cierre sin errores |
| 14 | 30 minutos de juego | Sin cortes ni caídas de FPS |
| 15 | Desinstala | La carpeta `plugins` queda como antes |

Si algo falla, envía el registro de VISE, `vice-audio.ini` y el número del paso.
