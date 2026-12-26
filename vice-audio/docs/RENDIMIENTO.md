# Informe de rendimiento de 0.4.0

**No hay medidas dentro de GTA VI.** Lo de abajo se ha medido fuera del juego: indica el coste propio del mod, no los FPS de tu equipo. Para medirlos, sigue la tabla de `PRUEBAS.md`.

## Coste medido

A 144 Hz un fotograma dura 6,9 ms.

| Medida | 0.3.0 | 0.4.0 |
|---|---|---|
| Trabajo por fotograma en Wine, mediana | 135 µs | 99 µs |
| Lo mismo en Windows, media de cada ejecución | 10 y 23 µs | 13, 26 y 37 µs |
| Lo mismo en Windows, el peor fotograma | 0,6 ms | 0,4 ms |
| Audio con decodificación, en un núcleo de Linux | 0,40 % | Entre 0,43 y 0,45 % |
| Tarea de audio de 10 ms, media | 7,0 µs | 9,0 µs |
| Memoria del motor de audio, 3 canciones | 7,1 MB | 7,2 MB |
| Memoria del motor de audio, 5000 canciones | 13,0 MB | 9,0 a 10,9 MB |

La prueba por fotograma no es exactamente la misma: la de la 0.4.0 abre más pantallas. En Windows el equipo de pruebas es compartido y los tiempos varían mucho, así que no demuestran ni mejora ni empeoramiento. El audio cuesta algo más por el nuevo control de graves. Wine es mucho más lento que Windows y solo sirve para comparar.

Con 5000 canciones, en Linux y con el disco ya en memoria: primera búsqueda, 51 ms; volver a buscar, 28 ms; buscar un texto, 0,2 ms. En tu disco la primera vez tardará más, pero ocurre en otro hilo.

## Llamadas al juego

| Situación | Llamadas |
|---|---|
| Peor caso habitual, a pie junto al coche con música local | 7,8 por fotograma |
| Puertas y ventanillas del coche en el que vas | 4 lecturas por segundo |
| Conversaciones, llamadas y combates | Ninguna, salvo que lo actives |
| Buscar los auriculares en el vestuario | Hasta 16 más por fotograma durante uno o dos segundos |
| Vestuario ya conocido | Dos veces por segundo se releen solo los auriculares que tiene |
| Emisora apagada | No se consultan vestuario ni radio a pie |

## Pensado para tu equipo

RTX 4070 Ti, i7-13700K, 1440p a 144 Hz, DLSS Ray Reconstruction y XeSS Frame Generation 2x:

| Decisión | Motivo |
|---|---|
| Sin DirectX, sin enganches y sin overlay de VISE | No interviene en Frame Generation, Ray Reconstruction ni VRR |
| Vice Music es una ventana de Windows que existe solo cuando se usa | Con ella cerrada, Windows no compone nada extra; se destruye a los 10 segundos |
| Se dibuja con la CPU, como mucho a 30 imágenes por segundo y solo si algo cambia | El mod no reserva memoria de vídeo para dibujar |
| Carátulas leídas solo con Vice Music abierta, en el hilo de disco, y descodificadas en el de la ventana | No pueden frenar el juego ni el sonido |
| Disco, Spotify, audio y dibujo en hilos propios | El hilo del juego no espera a nadie |

**Lo único que puede afectar a la fluidez es tener una ventana encima del juego.** Windows puede cambiar el modo de presentación mientras Vice Music está abierta, y eso puede sumar latencia o alterar VRR. No lo he podido medir. Si lo notas, pon `window = false`: la emisora, los auriculares y las teclas siguen funcionando, pero sin Vice Music.
