# Estado de las funciones en 0.4.0

**Comprobadas dentro de GTA VI: ninguna.** No he tenido acceso al juego.

| Grupo | Qué significa |
|---|---|
| Implementadas y verificadas fuera del juego | No dependen de cómo responda GTA VI, o esa parte está simulada |
| Implementadas, pendientes de probar en el juego | Pasan pruebas con un juego simulado |
| Experimentales | Hay dudas razonables. Vienen apagadas |
| Descartadas | No se pueden hacer con las condiciones acordadas |

## Implementadas y verificadas fuera del juego

| Función | Cómo |
|---|---|
| Vice Music: secciones, navegación, teclado, tamaños | Pruebas, capturas en Windows y `.asi` cargado |
| Búsqueda de canciones, artistas, álbumes y listas | Pruebas |
| Playlists: crear, renombrar, ordenar, añadir, quitar y eliminar con copia | Pruebas con archivos reales |
| Favoritos, historial y cola | Pruebas |
| Recordar canción, segundo, cola y fuente | Pruebas con cierre y reapertura |
| Orden aleatorio, repetir, avanzar y fundido de 0 a 8 s | Señal de audio, sin chasquidos |
| Reproducir MP3, FLAC, WAV y OGG, también dañados | Pruebas, grabación en Wine y fuzzing |
| Carátulas de archivos, de la carpeta y de Windows | Pruebas y controles reales de Windows |
| Prioridad del vestuario sobre los indicios de auriculares | Pruebas de regresión del error corregido |
| Pasar del coche a los auriculares sin cortes ni órdenes a Spotify | Señal de audio y registro de órdenes, 20 veces seguidas |
| Cálculo del audio espacial y de la acústica interior | Pruebas |
| Atenuación progresiva y su recuperación | Señal de audio |
| Spotify: órdenes, orden aleatorio, repetir, avanzar, pausas del usuario | Controles reales de Windows con un reproductor de prueba, **no con Spotify** |
| Decidir cuándo devolver la radio original | Pruebas y `.asi` con el juego simulado |
| Nunca dos músicas a la vez | Pruebas con el juego simulado |
| Encontrar LMB independiente, instalar, actualizar, volver atrás y desinstalar | Instalador en Windows PowerShell 5.1 |
| Las 43 nativas existen con el mismo hash en la tabla de VISE | `tools/check_natives.py` |

## Implementadas, pendientes de probar en el juego

| Función | Qué falta comprobar |
|---|---|
| Detectar los auriculares de Jason y Lucía | Que el vestuario tenga la forma que documenta VISE. Si no se puede leer, el indicio de la radio a pie no sabe cuándo se los quita: usa el modo manual |
| Apagar y devolver la radio original, en coche y a pie | Efecto real de las nativas |
| Puertas, ventanillas y techo | Orden de los índices y sentido de los ángulos |
| Música apagada tras una pared | Que el juego distinga el interior del personaje y el del coche |
| Natación, cargas, cinemáticas y cambio de personaje | Respuesta de las nativas |
| Silencio o bajada en misiones | Las señales de misión de VISE |
| Vice Music sobre el móvil | Que la posición que da VISE coincida con la pantalla que ves |
| Emisora de la rueda como interruptor | Que el juego informe de la emisora sintonizada |
| Que el juego ignore las teclas mientras escribes | Solo se frenan las acciones conocidas |
| Mando | Un mando físico |
| Spotify | La aplicación real |
| Convivencia con Ray Reconstruction y XeSS FG | Todo; pasos en `PRUEBAS.md` |

## Experimentales, apagadas de fábrica

| Función | Motivo |
|---|---|
| Reaccionar a conversaciones | La documentación de la nativa es de fiabilidad media; solo detecta diálogos del guion |
| Reaccionar a llamadas | VISE dice si existe la pantalla de llamada; no garantiza que haya una en curso |
| Reaccionar a combates | Sin comprobar cuánto tarda en apagarse |
| Icono en el móvil | VISE no lo ha ejecutado en el juego; puede cerrarlo |
| Atajos LB + cruceta | Pueden chocar con acciones del juego |
| `wheel_station` | Sustituye una emisora hasta reiniciar. No recomendada |

Con ellas apagadas no se hace ninguna consulta al juego para detectarlas.

## Descartadas

| Función | Motivo |
|---|---|
| Búsqueda, playlists, favoritos, cola y volumen de Spotify | Sus condiciones no autorizan expresamente este uso; ver `VIABILIDAD.md`. Disponibles con música local |
| Audio espacial, atenuación o fundidos con Spotify | Exigiría capturar su sonido |
| Vice Music dibujada en el cristal del móvil | VISE no lo ofrece; su alternativa activa el overlay |
| Distinguir el gimnasio o una tienda | No hay identificadores verificados. La música sigue sonando en ambos |
| Emisora propia con nombre e icono en la rueda | Exige sustituir una original o escribir en la memoria del juego |
| Seguir el volumen de radio del juego | Sin función documentada |
| Ponerle o quitarle los auriculares al personaje | Escribiría en su inventario y podría llegar a la partida guardada |
| Detectar sesiones en línea | Sin función documentada |

## Limitación conocida

VISE prohíbe llamar al juego mientras descarga un complemento. Si se descarga con la emisora encendida, la radio original la devuelve la siguiente carga de Vice Audio en la misma sesión; si no la hay, basta con sintonizar una emisora. Al salir del juego no importa. Para evitarlo, apaga Vice Audio (F3) antes de quitarlo en caliente.
