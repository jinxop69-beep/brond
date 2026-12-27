# Informe de sonido espacial de 0.5.0

> Desde la 0.6.2, dentro del coche también influyen la velocidad y, con Spotify, las aberturas. Ver `INFORME-0.6.2.md`. Un usuario ha oído Spotify al bajar del coche dentro del juego con la 0.6.0.

**Spotify ya suena situado en el mundo**, dentro de lo que permite un control de volumen. La música local conserva todos sus efectos y gana eco en los garajes. Nada de esto se ha oído todavía dentro de GTA VI.

## Cómo se consigue con Spotify

Windows guarda un volumen para cada aplicación y para cada canal, izquierdo y derecho: es el mezclador de volumen de Configuración. Vice Audio mueve esos valores según dónde esté el coche. Usa funciones públicas de Windows (`ISimpleAudioVolume` e `IChannelAudioVolume`).

El mod **no recibe, copia, graba ni redirige el sonido**. Solo escribe tres números: volumen, izquierda y derecha.

## Qué puede cada fuente

| Efecto | Música local | Spotify | Motivo |
|---|---|---|---|
| Bajar con la distancia | Sí | Sí | |
| Oírse por el lado del coche | Sí | Sí | Volumen de cada canal |
| Puertas, ventanillas y descapotable | Volumen y tono | Solo volumen | Windows no filtra agudos |
| Coche cerrado o pared de por medio: sonido apagado | Sí | Baja más el volumen, en compensación | Igual |
| Graves y ecualización | Sí | No | Exige procesar el sonido |
| Estéreo que se estrecha a lo lejos | Sí | No | Igual |
| Eco en garajes | Sí | No | Igual |
| Bajo el agua | Apagado | Más bajo | Igual |
| Fundido al encender, salir y pausar | Sí | Sí | |
| Bajar en conversaciones, llamadas o combates | Sí | Sí | |
| Continuidad del coche a los auriculares | Sí | Sí | |

Para dar a Spotify el resto habría que capturar su sonido y volver a reproducirlo. No lo hago: sus normas de usuario prohíben grabar y eludir protecciones, y tú pediste no capturarlo.

## Qué pasa al bajar del coche con Spotify

1. La canción sigue y el sonido se queda en el coche.
2. Al alejarte baja. Cuando deja de oírse durante un segundo, Spotify se pausa.
3. Al volver, se reanuda desde silencio y sube.
4. Si la habías pausado tú, no se reanuda.

Con "Al salir: se pausa" hace un fundido corto y para, como en 0.4.0.

## Tu volumen de Windows

| Situación | Qué ocurre |
|---|---|
| Antes de tocar nada | Se apunta tu volumen en `spotify-volumen.txt` |
| Apagas Vice Audio, cambias de fuente, pausas o cierras el juego | Se devuelve |
| El juego se para o entra en el menú de pausa | Se devuelve a los 1,5 segundos, salvo que hayas elegido que la música baje o siga |
| Mueves tú el mezclador mientras juegas | Se toma como tu nuevo volumen |
| El juego se cierra de golpe | Se devuelve la próxima vez que juegues, o al instante con `Restaurar.cmd` |

Nunca sube por encima del volumen que tenías. Si prefieres que no lo toque, pon en "No" la fila "Spotify en el mundo".

## Qué se ha comprobado

| Prueba | Resultado | Tipo |
|---|---|---|
| Distancia, medida en la salida de sonido de Windows | De 0,438 a 0,100 al pedir un cuarto | Windows real, con un reproductor propio |
| Coche a la derecha | Izquierda 0,132, derecha 0,400 | Igual |
| Otro programa que suena a la vez | Sin cambios | Igual |
| El usuario mueve el mezclador | Se respeta | Igual |
| El juego deja de responder y cierre brusco | Volumen devuelto | Igual |
| Salir del coche, alejarse, volver, puertas, paredes | Correcto | Juego simulado |
| Eco: sin saturar y hasta el silencio total | Correcto | Señal de audio |
| La aplicación de Spotify | **Sin probar** | |
| Dentro de GTA VI | **Sin probar** | |

El reproductor de prueba se llama `Spotify.exe`, pero solo emite un tono.

## Lo que no se puede situar

- **Túneles.** No hay una función verificada que diga si estás en uno. El eco se aplica si tú y el coche estáis en el mismo interior que reconoce el juego.
- **Obstáculos sueltos.** Existe `HAS_ENTITY_CLEAR_LOS_TO_ENTITY`, pero no está documentado qué significan dos de sus argumentos. No la uso; sí detecto si hay un edificio de por medio.
- **Modo exclusivo.** Si Spotify usara la salida en modo exclusivo, Windows no aplicaría el volumen por aplicación.
