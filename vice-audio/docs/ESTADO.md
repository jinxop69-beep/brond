# Estado de las funciones en 0.6.4

**Comprobado dentro de GTA VI, por un usuario, con la 0.6.0 y LMB 0.9.1:** VISE carga el mod, Vice Music se abre, detecta Spotify y la música se oye al bajar del coche. La misma prueba encontró los fallos que corrigió la 0.6.2.

**Todo lo demás, incluido lo nuevo desde la 0.6.2 hasta la 0.6.4, está sin comprobar en el juego.** No he tenido acceso a él, a la aplicación de Spotify ni a un mando físico. El detalle de lo nuevo está en `INFORME-0.6.4.md` e `INFORME-0.6.3.md`.

| Grupo | Qué significa |
|---|---|
| Implementadas y verificadas fuera del juego | No dependen de cómo responda GTA VI, o esa parte está simulada |
| Implementadas, pendientes de probar en el juego | Pasan pruebas con un juego simulado |
| Experimentales | Hay dudas razonables. Vienen apagadas |
| Descartadas | No se pueden hacer con las condiciones acordadas |

## Cómo se ha comprobado lo nuevo de 0.6.0 y 0.6.1

| Función | Compilada | Simulada | En Windows real | Dentro del juego |
|---|---|---|---|---|
| Devolver el volumen de Spotify cuando Windows falla | Sí | Sí, provocando los fallos | Sí: mezclador real, rechazo provocado por la prueba, proceso terminado de golpe y reproductor de prueba | No |
| Instalar con Moonshot y traer los datos de `bin` | – | Sí, con una copia vacía de las carpetas | Sí, en PowerShell 5.1 | No |
| Detectar el juego abierto en la carpeta principal | – | – | Sí, con un programa llamado `larp.exe` | No |
| Que LMB 0.9.1 cargue VISE desde la carpeta principal | – | No | No. Leído en su código y en avisos de usuarios | No |
| "No disponible" si VISE pierde el móvil | Sí | Sí | – | No |
| Interfaz para otros mods | Sí, con C y C++ | Sí | Sí, un cliente en C con el `.asi` real y un juego simulado | No |
| Impedir dos copias a la vez | Sí | Sí | Sí, cargando dos | No |
| Convivencia con XeSS FG, DLSS y Ray Reconstruction | Sin cambios | No | No | No |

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
| Volumen de Spotify por distancia y lado; devolverlo siempre | **Mezclador real de Windows**, con un reproductor de prueba |
| Pausar Spotify al alejarse, reanudar al volver, fundidos, bajar en situaciones | Pruebas con el juego simulado |
| No reanudar lo que pausaste tú | Pruebas |
| Accesos de Spotify: leer enlaces, guardar, renombrar y quitar | Pruebas, también con enlaces manipulados |
| Eco de garaje | Señal de audio |
| Teclas y combinaciones del mando configurables | Pruebas |
| Decidir cuándo devolver la radio original | Pruebas y `.asi` con el juego simulado |
| Nunca dos músicas a la vez | Pruebas con el juego simulado |
| Encontrar LMB independiente, instalar, actualizar, volver atrás y desinstalar | Instalador en Windows PowerShell 5.1 |
| Las 50 nativas existen con el mismo hash en la tabla de VISE | `tools/check_natives.py` |

## Implementadas, pendientes de probar en el juego

| Función | Qué falta comprobar |
|---|---|
| Detectar los auriculares de Jason y Lucía | Que el vestuario tenga la forma que documenta VISE. Si no se puede leer, el indicio de la radio a pie no sabe cuándo se los quita: elige la salida "Auriculares" |
| Apagar y devolver la radio original, en coche y a pie | Efecto real de las nativas |
| Puertas, ventanillas y techo | Orden de los índices y sentido de los ángulos |
| Música apagada tras una pared | Que el juego distinga el interior del personaje y el del coche |
| Natación, cargas, cinemáticas y cambio de personaje | Respuesta de las nativas |
| Silencio o bajada en misiones | Las señales de misión de VISE |
| Icono en el móvil | Encendido. Con LMB 0.9.1 necesita VISE 1.1.0, cuya corrección he leído pero no ejecutado |
| Salida, y el paso entre coche y auriculares | Que suene como en las pruebas |
| Andar y conducir con Vice Music abierta | Que ninguna acción más comparta botón con el menú |
| Aislamiento del coche y velocidad | Que las cantidades suenen bien |
| Bajar en conversaciones y llamadas (de fábrica) | Que VISE y el juego avisen a tiempo. Solo diálogos del guion |
| No disparar con Vice Music abierta | Que ninguna acción sin documentar dispare |
| Memoria por vehículo y personaje | Que el modelo no cambie al reiniciar y que el juego marque bien los robados |
| Callar con la música de las misiones | Cuándo da el juego esa música por activa |
| Radio de los auriculares | Que el juego informe de la radio a pie en cuanto se enciende |
| Vice Music sobre el móvil | Que la posición que da VISE coincida con la pantalla que ves |
| Emisora propia "Vice Music" en la rueda, encendida de fábrica | Que el juego la enseñe, muestre su icono, deje elegirla y se quede en ella |
| Elegirla enciende, cambiar pausa y volver reanuda | Lo que responde el juego sobre la radio. La original como interruptor **no funcionó** en tu prueba de una versión anterior |
| Que el juego ignore las teclas mientras escribes | Solo se frenan las acciones conocidas |
| Mando | Un mando físico |
| Spotify: órdenes, volumen situado | Que la aplicación real aparezca en Windows como el reproductor de prueba |
| Abrir accesos y búsquedas en Spotify | La dirección de canción y álbum está documentada; la de playlist, artista y búsqueda, no la he visto en su documentación actual |
| Eco de garaje | Que el juego considere el garaje un interior |
| Convivencia con Ray Reconstruction y XeSS FG | Todo; pasos en `PRUEBAS.md` |

## Experimentales, apagadas de fábrica

| Función | Motivo |
|---|---|
| Reaccionar a combates | Sin comprobar cuánto tarda en apagarse |
| Reaccionar al motor apagado | Sin comprobar con motores averiados o al arrancar |
| Atajos del mando sin abrir nada | Pueden chocar con acciones del juego |
| `phone_native` | Reproductor de texto en la pantalla Ajustes del móvil. Falta confirmar en el juego que existen dos de los textos; si no, usa el icono normal |

Con ellas apagadas no se hace ninguna consulta al juego para detectarlas.

## Descartadas

| Función | Motivo |
|---|---|
| Enlazar la cuenta de Spotify; ver sus playlists, favoritos y cola; buscar y elegir canción sin salir del juego | Sus condiciones exigen aprobación por escrito para usarlo en un juego; ver `VIABILIDAD.md`. Alternativa: accesos que abren su aplicación. Con música local está todo |
| Filtros, graves y eco con Spotify | Exigiría capturar su sonido |
| Sonido de túnel | Sin función verificada |
| Obstáculos sueltos entre el coche y tú | La nativa existe, pero no está documentado qué significan dos de sus argumentos |
| Vice Music dibujada en el cristal del móvil | VISE no lo ofrece; su alternativa activa el overlay. ViceHook sí puede, con enganches de DirectX y sin probar con Frame Generation: ver `INFORME-0.6.4.md` |
| Distinguir el gimnasio o una tienda | No hay identificadores verificados. La música sigue sonando en ambos |
| Emisora propia solo con VISE | No permite añadirla, solo sustituir una original. Es la reserva de `own_station = auto` |
| Identificar el coche personal con certeza | VISE no tiene una función comprobada; ver `INFORME-0.6.2.md` |
| Animación de ponerse los auriculares | No hay ninguna documentada |
| Seguir el volumen de radio del juego | Sin función documentada |
| Ponerle los auriculares al personaje desde el mod | Por el vestuario podría llegar a la partida guardada. Como objeto en la cabeza es posible, pero falta medir la posición en el juego |
| Detectar sesiones en línea | Sin función documentada |

## Limitación conocida

VISE prohíbe llamar al juego mientras descarga un complemento. Si se descarga con la emisora encendida, la radio original la devuelve la siguiente carga de Vice Audio en la misma sesión; si no la hay, basta con sintonizar una emisora. Al salir del juego no importa. Para evitarlo, apaga Vice Audio (F3) antes de quitarlo en caliente.
