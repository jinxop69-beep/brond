# Informe de la 0.6.4

Responde a tu petición de integrar Vice Music en el propio móvil con VISE 1.1.0. **Nada de esta versión se ha probado dentro del juego.** Lo comprobado es simulación, o Windows sin el juego.

## Resumen

| Pregunta | Respuesta |
|---|---|
| ¿Se puede reutilizar una pantalla del móvil sin overlay? | Sí, la de Ajustes, y solo con texto: dos o tres filas |
| ¿Está hecho? | Prototipo incluido, experimental y **apagado** |
| ¿Afecta a Frame Generation? | No dibuja nada: ni ventana, ni overlay, ni DirectX. Por diseño no debería; falta medirlo |
| ¿Y el menú completo? | Igual que antes, con F6, con el mando o desde la tercera fila |
| ¿ViceHook es compatible con XeSS FG y G-SYNC? | No hay nada que demuestre que no. Tampoco nadie lo ha probado. No se usa |

## Cómo activarlo

Ajustes → "Móvil nativo (prueba)", o `phone_native = true` en la sección `[ui]` de `vice-audio.ini`. Guarda y saca el móvil.

El icono de Vice Music abre entonces la pantalla Ajustes del móvil con nuestras palabras. Ajustes, desde su propio icono, sigue siendo la del juego.

| Fila | Texto | Al pulsarla |
|---|---|---|
| 1 | Siguiente canción | Pasa a la siguiente |
| 2 | Cambiar opción | Cambia lo que ofrece la tercera |
| 3 | `Suena: título · artista` | Pausa o reanuda |
| | Canción anterior | Vuelve atrás |
| | Subir volumen, Bajar volumen, con el nivel | Lo ajusta |
| | Fuente: Spotify o tu música | La cambia |
| | Salida: automática, auriculares, vehículo o teléfono | La cambia |
| | Abrir el menú completo | Abre el de siempre |

Las opciones que no se pueden usar no aparecen. Por ejemplo, el volumen si Windows no deja cambiar el de Spotify.

**Si el juego no admite la tercera fila**, quedan dos: "Reproducir o pausar" y "Siguiente canción". Lo demás sigue en el menú completo.

## Qué hace cada función de VISE

| Función | Para qué sirve | Uso |
|---|---|---|
| `phone_app_add_clone` | Un icono nuestro que abre una aplicación original. VISE concede cada una a un solo mod | Icono de Vice Music sobre Ajustes |
| `text_override` | Cambia un texto del juego hasta retirarlo. La pantalla lo lee al abrirse | Filas 1 y 2: por eso son fijas |
| `phone_label_watch`, `phone_label_show` | Localiza un texto que pone el guion y lo cambia en vivo | Fila 3 |
| `phone_label_rows` | Enseña una fila que tu partida puede no tener todavía | Fila 3 |
| `phone_select_watch`, `phone_select_poll` | Retiene la pulsación de una fila y la cuenta | Las cuatro filas de Ajustes |

## Lo que no permite

- **Imágenes, carátula, colores o barra de progreso.** La identidad propia se queda en el icono, el nombre y las palabras. El diseño completo solo cabe en el menú flotante.
- **Más de tres filas.** Es lo que tiene esa pantalla y se puede controlar.
- **Cambiar el título** de la pantalla: su identificador no está documentado. Seguirá poniendo el del juego.

## La duda principal

Los identificadores de las pulsaciones y el texto de la primera fila están documentados. Los de los textos de la segunda y la tercera, no: los he deducido de la misma regla de nombres.

No se usan a ciegas. Antes de activar nada, Vice Audio pregunta al juego si esos textos existen:

| Respuesta | Qué pasa |
|---|---|
| Existen los tres | Tres filas |
| Falta el tercero | Dos filas |
| Falta el segundo, u otro mod ya usa Ajustes, o VISE es anterior | No se activa. Queda el icono normal, y el registro dice por qué |
| Existe el tercero, pero la fila no responde en 3 segundos | "Cambiar opción" abre el menú completo; la próxima vez, dos filas |

A favor: en el repositorio de VISE hay dos mods cuyos autores dicen haber visto en 1.0.2.1 esa pantalla con textos propios, uno de ellos con tres filas. No dicen con qué lanzador, y no lo he comprobado yo.

## Restauración

Los textos, las pulsaciones y la fila solo son nuestros mientras el foco del móvil está en el icono de Vice Music. Se devuelven al:

- mover el foco a otro icono, incluido el de Ajustes;
- guardar el móvil;
- apagar la función, o si otro mod muestra la interfaz;
- fallar el juego o el mod;
- descargar el complemento.

Mientras la pantalla es nuestra se retienen las cuatro filas, para que ninguna pueda cambiar tu fondo, tu tono ni tus complementos. No se escribe en archivos ni en partidas.

**Riesgo.** Vice Audio no escribe en la memoria del juego, pero VISE sí, en el guion del móvil. Sus autores avisan de que un error ahí podría cerrar el juego. Por eso viene apagado: pruébalo con una partida de prueba.

## ViceHook, XeSS Frame Generation y G-SYNC

Leído en ViceHook 0.35.0 y LMB 0.9.1.

`phoneScreenShow` dibuja en la textura real de la pantalla del móvil. Lo hace justo después de que el juego termine de pintarla y antes de que la use en la escena.

| Aspecto | Lo que se deduce | Lo que no se sabe |
|---|---|---|
| Frame Generation | El dibujo entra en la escena antes del escalado y de XeSS FG, como una textura más. No es un overlay encima: **no hay motivo para darlo por incompatible** | El contenido que cambia no lleva vectores de movimiento; podría dejar estela, sobre todo con Ray Reconstruction |
| Presentación | ViceHook engancha también `Present` y `ResizeBuffers`. LMB sustituye su swapchain por la de Intel al usar XeSS FG | Si los dos conviven, y si el enganche ve los fotogramas generados |
| G-SYNC | Sin ventana encima, nada cambia el modo de presentación | Si el trabajo añadido altera el ritmo de fotogramas |

Lo que dicen sus propias pruebas:

- La pantalla del móvil: vista en el juego con LMB, sin cierres.
- DLSS Frame Generation 2x: vista en otro lanzador, y con su overlay, no con el móvil.
- **"Any frame generation on larp" figura entre lo que no han probado.**
- Una vía anterior del mismo dibujo llegó a colgar un equipo.

**Por qué no lo he incluido:**

1. Pediste no añadir enganches de DirectX. ViceHook los pone en cuanto se usa esa función.
2. El lanzador de LMB 0.9.1 marca como conflicto un `ViceHook.dll` junto a VISE, y avisa de que puede provocar cierres.
3. Sin una prueba con XeSS FG en marcha, activarlo sería adivinar.

Si quieres despejar la duda, `PRUEBAS.md` tiene la sección "ViceHook con XeSS FG", que no necesita Vice Audio. Con ese resultado se puede decidir. Es la única vía conocida para ver el diseño completo de Vice Music en el cristal del móvil.

## Rendimiento

- Apagado: ninguna consulta nueva.
- Encendido: una lectura del estado del móvil por fotograma. Las palabras solo se escriben si cambian.
- No usa funciones nativas nuevas: siguen siendo las mismas 50.
- No se ha medido en el juego.

## Qué está comprobado

| Función | Simulada | Windows sin el juego | Dentro de GTA VI |
|---|---|---|---|
| Tres filas, dos filas y vuelta al icono normal | Sí | Sí, con el `.asi` y VISE simulado | **No** |
| Ajustes intacta desde su propio icono | Sí | – | **No** |
| Restaurar en cada salida, también al descargar con la pantalla abierta | Sí | Sí, al descargar | **No** |
| Que existan los textos deducidos | No es posible | No es posible | **No** |
| Efecto en Frame Generation y G-SYNC | No es posible | No | **No** |
| ViceHook con XeSS FG | No es posible | No | **No** |

El VISE simulado sigue las reglas de su documentación y su código. Si el juego se comporta de otro modo, estas pruebas no lo ven.

## Qué probar primero

Son los pasos 32d a 32h de `PRUEBAS.md`. El registro de VISE dice cuántas filas admite el juego: busca "Movil nativo". Envíamelo aunque funcione.
