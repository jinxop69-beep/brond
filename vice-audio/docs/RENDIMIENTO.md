# Informe de rendimiento de 0.3.0

**No hay medidas dentro de GTA VI.** Lo de abajo se ha medido fuera del juego: indica el coste propio del mod, no los FPS de tu equipo. Para medirlos, sigue la tabla de `PRUEBAS.md`.

## Coste medido

A 144 Hz un fotograma dura 6,9 ms.

| Medida | 0.2.1 | 0.3.0 |
|---|---|---|
| Trabajo por fotograma, mismo programa de prueba en Wine (mediana) | 129 µs | 135 µs |
| Lo mismo en Windows, media de cada ejecución | Entre 8 y 31 µs | 10 y 23 µs |
| Lo mismo en Windows, el peor fotograma | 0,5 ms | 0,6 ms |
| Audio con decodificación, en un núcleo de Linux | 0,51 % | 0,43 % |
| Tarea de audio de 10 ms, media y peor | 7,4 y 109 µs | 7,3 y 65 µs |
| Memoria del motor de audio, proceso entero | 7,1 MB | 7,1 MB |

Las diferencias entre versiones están dentro de la variación normal. Wine es mucho más lento que Windows en esta prueba y solo sirve para comparar.

## Llamadas al juego

| Situación | Llamadas |
|---|---|
| Peor caso habitual, a pie junto al coche con música local | 7,8 por fotograma |
| Buscar los auriculares en el vestuario | Hasta 16 más por fotograma durante uno o dos segundos |
| Vestuario ya conocido | Dos veces por segundo se releen solo los auriculares que tiene |
| Emisora apagada | No se consultan vestuario ni radio a pie |
| Auriculares puestos o quitados a mano | El vestuario no se consulta nunca |

El vestuario se vuelve a recorrer al cambiar de personaje, al comprar o vender ropa, y cada dos minutos.

## Pensado para tu equipo

RTX 4070 Ti, i7-13700K, 1440p a 144 Hz, DLSS Ray Reconstruction y XeSS Frame Generation 2x:

| Decisión | Motivo |
|---|---|
| Sin DirectX, sin enganches y sin overlay de VISE | No interviene en Frame Generation, Ray Reconstruction ni VRR |
| Vice Music y el menú son una ventana de Windows que existe solo cuando se usa | Con ella cerrada, Windows no compone nada extra |
| Se dibuja con la CPU, a 30 imágenes por segundo en movimiento y 12 en reposo | No usa la GPU para dibujar |
| Carátulas leídas solo con Vice Music abierta y descodificadas en otro hilo | Sin tirones ni memoria retenida |
| Disco, Spotify, audio y dibujo en hilos propios | El hilo del juego no espera a nadie |

**Lo único que puede afectar a la fluidez es tener una ventana encima del juego.** Windows puede cambiar el modo de presentación mientras Vice Music o el menú están abiertos, y eso puede sumar latencia o alterar VRR. No lo he podido medir. Si lo notas, pon `window = false`: la emisora, los auriculares y las teclas siguen funcionando sin ninguna ventana, pero sin menú ni Vice Music.
