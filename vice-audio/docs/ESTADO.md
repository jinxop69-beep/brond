# Estado de las funciones en 0.3.0

| | Funciones |
|---|---|
| Comprobadas dentro de GTA VI | **Ninguna** |
| Verificadas fuera del juego | Primera tabla |
| Implementadas; dependen de cómo responda el juego | Segunda tabla |
| No implementadas | Última tabla |

## Verificadas fuera del juego

| Función | Cómo |
|---|---|
| Reproducir MP3, FLAC, WAV y OGG, con fundidos y orden aleatorio | Pruebas y grabación del sonido en Wine |
| Resistir archivos de música dañados | Fuzzing de los cuatro formatos |
| Listas: carpetas, M3U, crear, añadir y quitar | Pruebas con archivos reales |
| Leer álbum y carátula de MP3 y FLAC, también dañados | Pruebas y fuzzing |
| Decidir dónde suena la música en cada situación | Todas las combinaciones de situación y ajustes |
| Pasar del coche a los auriculares sin cortes ni órdenes a Spotify | Señal de audio y registro de órdenes, 20 veces seguidas |
| Vice Music: controles, carátula y tamaño | Pruebas, capturas y `.asi` con un móvil simulado |
| Encontrar LMB independiente | Pruebas en Windows con claves de registro de prueba |
| Cálculo del audio espacial | Pruebas y grabación |
| Menú: páginas, desplazamiento, cierre automático, teclado | Pruebas, capturas en Windows y el `.asi` cargado |
| Guardar y recuperar ajustes | Pruebas |
| Reintento ante errores y modo seguro (lógica) | Pruebas |
| Álbum, carátula y órdenes multimedia, pausa sin respuesta del juego, pausas del usuario, cierre y reapertura | Controles reales de Windows con un reproductor de prueba, no con Spotify |
| Bloqueo por conflicto con otro mod | Segundo complemento cargado en el mismo proceso |
| Decidir cuándo devolver la radio original | Pruebas y `.asi` con el juego simulado |
| Cierre acotado y sin nativas | Pruebas con un servicio colgado y `.asi` cargado |
| Instalar, actualizar, volver a la versión anterior, restaurar, deshacer y desinstalar | @INST@ comprobaciones en Windows PowerShell 5.1 |
| Las 38 nativas existen con el mismo hash en la tabla de VISE | `tools/check_natives.py` |

## Implementadas, sin confirmar en el juego

Están hechas y pasan pruebas con un juego **simulado**. Falta saber si el juego real responde igual.

| Función | Qué falta comprobar |
|---|---|
| **Detectar los auriculares** | Que el vestuario tenga la forma que documenta VISE y marque la prenda puesta |
| Radio a pie | Que apagarla y encenderla funcione igual que en el coche |
| Natación y actividades | Respuesta de las nativas |
| Vice Music sobre el móvil | Que la posición que da VISE coincida con la pantalla que ves |
| Icono en el móvil | Todo. VISE no lo ha ejecutado en el juego; puede fallar |
| Emisora de la rueda como interruptor | Que el juego informe de la emisora sintonizada y no se oiga al empezar |
| Encender y apagar la radio original | Efecto real de las nativas |
| Puertas, ventanillas y techo | Orden de los índices y sentido de los ángulos |
| Silencio en misiones | Que la señal de misión de VISE y la de radio por guion funcionen |
| Menú sobre el juego | Visibilidad y efecto en Frame Generation |
| Mando | Lectura de LB, RB y cruceta con un mando físico |
| Spotify | Cómo responde la aplicación real, sobre todo al cambiar de canción y al cerrarse |
| Detectar cargas, viajes rápidos y cambios de personaje | Que las nativas respondan como está documentado. Si una se queda en "sí", se ignora a los 2 minutos |
| Avisos nativos del juego | Aspecto y acentos |
| Conflictos con otros mods | Solo se reconocen por nombre: TheBigRadVIo, AuxVI, Custom Radio y GTA6 FM. El nombre de ViceRadio no está confirmado |
| `wheel_station` | Sustituye una emisora hasta reiniciar. No recomendada |

## Limitación conocida

VISE prohíbe llamar al juego mientras descarga un complemento. Si se descarga con la emisora encendida, la radio original no puede volver en ese instante: la devuelve la siguiente carga de Vice Audio en la misma sesión. Si no hay otra carga, basta con sintonizar una emisora. Al salir del juego no importa. Para evitarlo, apaga Vice Audio (F3) antes de quitarlo en caliente.

## No implementadas

| Función | Motivo |
|---|---|
| Distinguir el gimnasio | No hay identificadores verificados de sus ejercicios |
| Ponerle o quitarle los auriculares al personaje | Escribiría en su inventario y podría llegar a la partida guardada |
| Vice Music dibujada en el cristal del móvil | VISE no lo ofrece; su alternativa activa el overlay |
| API web de Spotify | Exige registrar una aplicación propia y guardar claves de acceso; los controles de Windows ya bastan |
| Medir FPS, VRAM y latencia en tu equipo | Necesita el juego; pasos en `PRUEBAS.md` |
| Emisora propia con nombre e icono en la rueda | Exige sustituir una original o escribir en la memoria del juego |
| Seguir el volumen de radio del juego | Sin función documentada |
| Reverberación del juego en la música | Exigiría entrar en su mezclador |
| Detectar sesiones en línea | Sin función documentada |
| Escribir el nombre de una lista desde el menú | Se renombra el archivo |
