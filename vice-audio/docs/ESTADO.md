# Estado de las funciones en 0.2.0

**Nada se ha probado dentro de GTA VI.** "Verificada" significa que pasa pruebas automáticas fuera del juego.

## Verificadas fuera del juego

| Función | Cómo |
|---|---|
| Reproducir MP3, FLAC, WAV y OGG, con fundidos y orden aleatorio | Pruebas y grabación del sonido en Wine |
| Resistir archivos de música dañados | Fuzzing de los cuatro formatos |
| Listas: carpetas, M3U, crear, añadir y quitar | Pruebas con archivos reales |
| Cálculo del audio espacial | Pruebas y grabación |
| Menú: páginas, desplazamiento, cierre automático, teclado | Pruebas, capturas en Windows y el `.asi` cargado |
| Guardar y recuperar ajustes | Pruebas |
| Reintento ante errores y modo seguro (lógica) | Pruebas |
| Instalar, actualizar, restaurar, deshacer y desinstalar | 24 comprobaciones en Windows PowerShell 5.1 |
| Las 27 nativas existen con el mismo hash en la tabla de VISE | `tools/check_natives.py` |

## Experimentales

Están hechas y pasan pruebas con un juego **simulado**. Falta saber si el juego real responde igual.

| Función | Qué falta comprobar |
|---|---|
| Emisora de la rueda como interruptor | Que el juego informe de la emisora sintonizada y no se oiga al empezar |
| Encender y apagar la radio original | Efecto real de las nativas |
| Puertas, ventanillas y techo | Orden de los índices y sentido de los ángulos |
| Silencio en misiones | Que la señal de misión de VISE y la de radio por guion funcionen |
| Menú sobre el juego | Visibilidad y efecto en Frame Generation |
| Mando | Lectura de LB, RB y cruceta con un mando físico |
| Spotify | Todo: no se ha probado con la aplicación real |
| Avisos nativos del juego | Aspecto y acentos |
| Aviso de otros mods de radio | Solo por nombre de archivo; ViceRadio no está confirmado |
| `wheel_station` | Sustituye una emisora hasta reiniciar. No recomendada |

## Pendientes

| Función | Motivo |
|---|---|
| Medir FPS, VRAM y latencia en tu equipo | Necesita el juego; pasos en `PRUEBAS.md` |
| Emisora propia con nombre e icono en la rueda | Exige sustituir una original o escribir en la memoria del juego |
| Seguir el volumen de radio del juego | Sin función documentada |
| Reverberación del juego en la música | Exigiría entrar en su mezclador |
| Detectar sesiones en línea | Sin función documentada |
| Escribir el nombre de una lista desde el menú | Se renombra el archivo |
