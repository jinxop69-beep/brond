# Informe de rendimiento de 0.6.0

En la 0.6.4, la emisora propia lee la lista del juego una vez por segundo los primeros 15 segundos y después una vez cada 10. El diagnóstico se compone 10 veces por segundo y se escribe en otro hilo, solo si algo cambia. En Wine, la mediana del `.asi` está entre 116 y 130 µs, como antes.

La 0.6.4 no añade nada más al fotograma con `phone_native` apagado. Encendido, lee una vez por fotograma el estado del móvil, sin funciones nativas. No se ha medido en el juego.

En la 0.6.3, con Vice Music abierta se retienen algunas acciones más por fotograma, y la ventana deja de pedir ponerse encima en cada dibujo. Mismo peor caso medio: 7,8 nativas por fotograma y 0,23 µs. En Wine, la mediana del `.asi` es de 115 µs. No se ha medido en el juego.

La 0.6.2 añadió poco al hilo del juego: la lista de emisoras, que solo se lee con Ajustes o Vice Music abiertos, y, en el coche, el estado del motor, el modelo al subir y si es robado, una vez por segundo. En el anfitrión simulado, el peor caso medio sigue en 7,8 nativas por fotograma y 0,22 µs de coste propio. Con Vice Music abierta se añaden entre 40 y 80 llamadas por fotograma para retener los controles del menú. No se ha medido en el juego.

**No hay medidas dentro de GTA VI.** Lo de abajo se ha medido fuera del juego: indica el coste propio del mod, no los FPS de tu equipo. Para medirlos, sigue la tabla de `PRUEBAS.md`.

## Cambio respecto a 0.5.0

| Medida, misma máquina | 0.5.0 | 0.6.0 |
|---|---|---|
| Lógica del mod en Linux, media de seis tandas | 0,94 µs por fotograma | 1,04 µs por fotograma |
| `.asi` en Wine, mediana | 104 µs | De 94 a 114 µs |
| `.asi` en Windows (equipo compartido) | – | Medianas de 9,5 y 37 µs; medias de 14 y 42 µs |
| Memoria tras 3 horas simuladas a 144 fps | Sin crecer | Sin crecer |

La diferencia, una décima de microsegundo, es lo que cuesta publicar el estado para otros mods. Un fotograma a 144 Hz dura 6900 µs. El dibujo y la ventana no han cambiado.

## Coste medido en 0.5.0

A 144 Hz un fotograma dura 6,9 ms.

| Medida | 0.4.0 | 0.5.0 |
|---|---|---|
| Trabajo por fotograma en Wine, mediana, misma prueba y misma máquina | 113 µs | 110 y 116 µs |
| Lo mismo en Windows, media de cada ejecución | 13, 26 y 37 µs | 50 y 60 µs |
| Lógica del mod sin el juego, en Linux | – | 0,8 µs por fotograma |
| Efectos de sonido, bloque de 10 ms | – | 6,1 µs; con eco, 8,8 µs |
| Hilo del volumen de Spotify, moviéndose sin parar | – | En torno al 1 % de un núcleo |
| Hilo del volumen de Spotify, quieto | – | Se despierta cada 1,5 s; dormido con música local o apagado |
| Memoria tras 6 horas simuladas a 144 fps | – | 5100 KB, sin crecer |

La primera fila es la única comparación directa, y no muestra diferencia. En Windows el equipo de pruebas es compartido y cambia en cada ejecución: no sé si la diferencia es del servidor o del mod. En cualquier caso, son menos del 1 % de un fotograma a 144 Hz. Wine es mucho más lento que Windows y solo sirve para comparar.

Con 5000 canciones, en Linux y con el disco ya en memoria: primera búsqueda, 51 ms; volver a buscar, 28 ms; buscar un texto, 0,2 ms. En tu disco la primera vez tardará más, pero ocurre en otro hilo.

## Llamadas al juego

| Situación | Llamadas |
|---|---|
| Peor caso habitual, a pie junto al coche con la música sonando en él | 7,8 por fotograma |
| Puertas y ventanillas del coche en el que vas | 4 lecturas por segundo |
| Conversaciones y llamadas | Unas pocas por segundo; ninguna si las pones en "Sigue" |
| Combates y motor | Ninguna, salvo que lo actives |
| Buscar los auriculares en el vestuario | Hasta 16 más por fotograma durante uno o dos segundos |
| Vestuario ya conocido | Dos veces por segundo se releen solo los auriculares que tiene |
| Emisora apagada | No se consultan vestuario ni radio a pie |

## Pensado para tu equipo

RTX 4070 Ti, i7-13700K, 1440p a 144 Hz, DLSS Ray Reconstruction y XeSS Frame Generation 2x:

| Decisión | Motivo |
|---|---|
| Sin DirectX, sin enganches y sin overlay de VISE | No toca el dibujo del juego |
| Vice Music es una ventana de Windows que existe solo cuando se usa | Con ella cerrada, Windows no compone nada extra; se destruye a los 10 segundos |
| Se dibuja con la CPU, como mucho a 30 imágenes por segundo y solo si algo cambia | El mod no reserva memoria de vídeo para dibujar |
| Carátulas leídas solo con Vice Music abierta, en el hilo de disco, y descodificadas en el de la ventana | No pueden frenar el juego ni el sonido |
| Disco, Spotify, su volumen, audio y dibujo en hilos propios | El hilo del juego no espera a nadie |

**Lo único que puede afectar a la fluidez es tener una ventana encima del juego.** Windows puede cambiar el modo de presentación mientras Vice Music está abierta, y eso puede sumar latencia o alterar VRR. No lo he podido medir. Si lo notas, prueba "Avisos flotantes" en "No"; si no basta, pon `window = false`: la emisora, los auriculares y las teclas siguen funcionando, pero sin Vice Music.
