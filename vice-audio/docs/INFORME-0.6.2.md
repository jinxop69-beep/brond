# Informe de la 0.6.2

Responde a tu prueba de la 0.6.0 con LMB 0.9.1. Fue la primera dentro del juego: Vice Music se abre, detecta Spotify y la música se oye al bajar del coche. **Nada de lo nuevo de la 0.6.2 se ha probado dentro del juego.**

## Antes de probar

Actualiza **VISE a 1.1.0**, junto a `larp.exe`. La 1.0.1 no puede usar el móvil con LMB 0.9.1, así que con ella no habrá icono. La 1.1.0 lo corrige según su código (#535).

## Qué fallaba

| Lo que viste | Causa | Ahora |
|---|---|---|
| "Emisora en la rueda: Ninguna" no se podía cambiar | Solo aceptaba la última emisora original sintonizada, y con Vice Audio encendido no hay ninguna | Izquierda y derecha recorren las emisoras del juego |
| Vice Music no sale en el móvil | El icono venía apagado, se rendía al primer fallo, y VISE 1.0.1 no puede ponerlo con LMB 0.9.1 | Viene encendido, lo reintenta y `Comprobar.cmd` dice qué ha pasado |
| Al volver al coche había que abrir Vice Music | Dos errores, reproducidos en las pruebas; ver abajo | Vuelve sola |
| Vice Music sonaba en todos los coches | Era un ajuste único | Cada coche recuerda lo suyo; los ajenos conservan su radio |
| No podías conducir o andar bien con Vice Music abierta | Se retenían también acciones que el menú no usa, y entrar en Buscar convertía las letras en texto | Solo se retienen los botones del menú |

### La música que no volvía

1. **La radio del coche.** El juego la enciende por su cuenta al subir, a veces varios segundos después. Pasados 4 segundos, Vice Audio creía que la habías encendido tú y se apagaba. Ahora la primera vez tras subir, o tras arrancar el motor, se atribuye al juego durante 20 segundos. La siguiente sí eres tú, y manda tu emisora.
2. **La pausa por distancia.** Spotify tarda en obedecer. Si volvías justo entonces, la pausa llegaba tarde y se tomaba por una tuya, que nunca se deshace sola. Ahora se reconoce como propia.

No puedo saber cuál de los dos te pasó a ti. La canción y el segundo se conservan: solo se usan pausar y reproducir.

Límite: si enciendes tú la radio original en esos primeros 20 segundos, puede apagarse una vez. Enciéndela de nuevo y se queda.

| Pausa | Se reanuda sola | Qué pone en Sonando |
|---|---|---|
| Tuya | No | En pausa |
| Por distancia | Al volver | En pausa: estás lejos del coche |
| Por el juego: misión, carga, cinemática, conversación... | Al terminar | En pausa, y el motivo |

## Cada coche, su música

**Cambia lo que conoces:** Vice Music ya no suena en todos los coches. La primera vez que subas a uno, también al tuyo, oirás su radio original. Enciende Vice Music una vez, con F3 o manteniendo LB + cruceta abajo, y ese coche lo recordará para ese personaje.

| Al subir a | Suena |
|---|---|
| Un coche donde lo último fue Vice Music | Vice Music, con la fuente que tenías: Spotify o tu música. Si ya venías oyendo una, sigue esa |
| Un coche donde lo último fue una emisora original | La radio original |
| Un coche desconocido, robado o que no se puede identificar | La radio original |

- Jason y Lucía tienen memorias separadas.
- Con música en los auriculares, al subir a un coche desconocido calla y sigue al bajar. Vale también con la salida "Auriculares": si no, sonarían las dos.
- Una pausa tuya no se quita por subir a un coche.
- Para volver a lo de antes: Ajustes → "Al subir" → "Siempre Vice Music".

### Cómo se reconoce el coche

VISE 1.1.0 **no ofrece una función comprobada que diga "este es tu coche personal"**.

| Vía | Qué hay | Decisión |
|---|---|---|
| Identificador del vehículo | Exacto, pero solo mientras ese vehículo existe en la partida | **Usada** |
| Modelo, y si es robado | Sobreviven al reinicio, pero dos coches del mismo modelo son iguales | **Usada como pista** tras reiniciar: solo si el juego dice que no es robado y no estás en una misión |
| Leer la matrícula | La función ya no existe en esta versión del juego | No disponible |
| `_GET_PERSCHAR_VEHICLE` | Parece dar el vehículo de un personaje. VISE solo ha deducido su firma leyendo el código; nadie documenta haberla ejecutado ni qué devuelve | No usada |

Consecuencias que debes conocer:

- Si el juego retira tu coche y lo vuelve a crear, cuenta como tras reiniciar: se reconoce por el modelo.
- Un coche legal del mismo modelo que el tuyo puede confundirse con él. Si el juego lo marca como robado después de subir, vuelve su radio.
- Entre partidas solo se recuerda un coche si pasas en él más de 5 segundos fuera de misión y no es robado. La función que lo dice, `IS_VEHICLE_STOLEN`, tampoco está comprobada dentro del juego.
- Se guardan hasta 40 modelos, en `vice-audio.ini`, sección `[vehicles]`. Tu partida no se toca.

### Misiones

| Situación | Qué hace Vice Music |
|---|---|
| El guion controla la radio del coche | Le devuelve la radio y espera |
| Suena música de la misión | Calla, y sigue 2 segundos después de que termine |
| Cinemática | Calla, como antes |

Para la música de la misión se usa `AUDIO_IS_MUSIC_PLAYING`, solo durante las misiones. No sé si el juego la da por activa también con música muy suave. Si Vice Music calla demasiado en las misiones, pon "Misiones" en "Sigue" y dímelo.

## Salida: el móvil es solo el mando

La fila "Salida", en Ajustes, y el último botón de Sonando sustituyen a la antigua fila "Auriculares". Tus ajustes se convierten solos.

| Salida | Dentro de un vehículo | A pie |
|---|---|---|
| Automática | Vehículo | Auriculares, si los lleva; si no, sigue en el coche |
| Auriculares | Vehículo | Siempre, los lleve o no, con el móvil guardado |
| Vehículo | Vehículo | Se queda en el coche, aunque lleve auriculares |
| Altavoz del teléfono | Teléfono | Teléfono: floja en la mano, más aún en el bolsillo |

El altavoz del teléfono suena sin graves con música local. Con Spotify solo cambia el volumen.

### Auriculares visibles y animaciones

| Vía | Qué hay | Decisión |
|---|---|---|
| Comprarlos y ponérselos en el juego (Clef Earbuds y Clef Headphones) | Son visibles y Vice Audio los detecta | **La recomendada** |
| Equiparlos desde el mod | VISE sabe hacerlo, pero avisa de que el juego puede guardar lo que se añade al vestuario | Descartada: tocaría tu partida |
| Colgar de la cabeza un objeto del juego | VISE nombra dos modelos, `prop_am_headphones_01a` y `prop_am_headphones_pro_01a`, y sabe sujetar objetos a un hueso. No tocaría la partida | Posible. No incluida: nadie ha medido la posición en la cabeza y hay que ajustarla viéndola en el juego |
| Animación de ponérselos | VISE puede reproducir animaciones. En sus catálogos no he encontrado ninguna de auriculares, y no invento nombres | No disponible |

Mientras, la salida "Auriculares" funciona como **auriculares virtuales**: se oye igual, pero no se ven.

## Aislamiento acústico del coche

Con todo cerrado, la música suena entera. Al abrir, baja y pierde graves, así que la calle se oye más por encima de ella. **Vice Audio solo cambia su música: el sonido del juego queda intacto**, incluidos diálogos y sirenas.

| Dato | De dónde sale | Límite |
|---|---|---|
| Cada ventanilla | Función del juego que distingue si está bajada o rota | Solo abierta o cerrada; no dice cuánto |
| Cada puerta | Ángulo de apertura | – |
| Capota | Abierta, cerrada o moviéndose | Mientras se mueve se toma la mitad |
| Posición respecto al coche | Ya existía: distancia, lado y cámara | – |
| Velocidad | Nuevo. Solo influye con algo abierto y desde unos 30 km/h | – |
| Auriculares | Con ellos, a pie, el coche no influye | – |

| Dentro del coche, música | Volumen | Graves |
|---|---|---|
| Cerrado, a cualquier velocidad | Igual que el original | Igual |
| Descapotado o en moto, parado | Unos 2,5 dB menos | Unos 5 dB menos |
| Lo mismo, a unos 125 km/h | Unos 4,5 dB menos | Unos 9 dB menos |

- Los cambios tardan alrededor de un segundo, aunque el juego los comunique de golpe.
- Con Spotify solo cambia el volumen: Windows no permite filtrar una aplicación.
- Los valores son una estimación mía; ajústame cuánto quieres que baje cuando lo oigas. Se quita en Ajustes → "Aislamiento del coche".

### Qué permite VISE sobre el mezclador del juego

| Función | Qué se sabe | Decisión |
|---|---|---|
| Volumen por categoría: ambiente, tráfico, diálogos, sirenas | **No hay ninguna en su tabla de funciones** | No disponible |
| `_START_AUDIO_SCENE_BY_HASH` y `_STOP_AUDIO_SCENE_BY_HASH` | Activan una mezcla global del juego. No documenta qué escenas existen ni qué cambia cada una, y marca la firma como estimación de baja confianza | No usada: podría afectar a diálogos y sirenas |
| Grupos de mezcla por entidad | Las funciones existen; sin nombres de grupo documentados | No usada |
| `_SET_ENTITY_RADIO_VOLUME` | Volumen de la radio original de un vehículo | No sirve para el ambiente |

Por eso no puedo hacer que la calle suene más o menos: solo cuánto la tapa la música. El aislamiento que ya aplique el juego se conserva. Haría falta que VISE documentara un control del volumen del ambiente, separado de diálogos y sirenas.

## Controles con Vice Music abierta

| Acción | Con mando | Con teclado |
|---|---|---|
| Andar, conducir, cámara, apuntar, disparar, claxon | Libre | Libre |
| Cruceta, menús, móvil, rueda de personajes y emisoras | Del menú | Del menú |
| A, B, X, Y, LB y RB: correr, saltar, recargar, entrar o salir del coche, freno de mano, armas | Del menú | Libre |
| Letras | – | Libres, salvo al escribir: pulsa Intro en el teclado de Buscar |

- Con el mando no se puede correr ni usar el freno de mano con Vice Music abierta: son los mismos botones.
- La retención vale para un fotograma. Al cerrar, el juego lo recupera todo al soltar el botón.
- Se usa la función del propio juego que documenta VISE. Un menú de otro mod que lea el mando por su cuenta no lo nota; uno que use las acciones del juego, sí mientras Vice Music esté abierta.
- La lista de acciones sale del menú oficial de VISE. Si alguna que no esté en ella responde a un botón del menú, dime cuál.

## Acceso desde los controles del juego

| Acceso | Estado |
|---|---|
| Icono en el móvil | Hecho, con VISE 1.1.0 |
| Rueda de emisoras | Una emisora original, la que elijas, enciende Vice Music. Conserva su nombre |
| Controles de los auriculares | VISE no avisa de ellos, pero sí se nota su efecto: si con auriculares enciendes la radio a pie, suena Vice Music. Al encenderla otra vez, la original |
| Mando | LB + cruceta abajo: toque, abre el menú; mantener medio segundo, enciende, apaga o reanuda. **Es un acceso provisional** |
| F6 | Igual que antes |

## Emisora propia en la rueda: qué falta exactamente

VISE 1.1.0 no permite **añadir** una emisora. `radio_station_add` **sustituye** una original hasta reiniciar, y su documentación dice que no se ha ejecutado en el juego. Por eso sigue apagada.

Su documentación explica que el mod ViceRadio sí las añade, escribiendo en la memoria del juego. VISE no ofrece esa función. Le haría falta una que:

1. Añada la emisora detrás de las originales, sin ocupar su hueco.
2. Le dé posición en la rueda y pida reconstruirla.
3. Registre su nombre y su icono.
4. Permita que no suene, porque la música la pone Vice Audio.
5. Pueda retirarla sin reiniciar.

**Preparado:** si aparece en la rueda una emisora llamada como la nuestra, la añada quien la añada, Vice Audio la reconoce y la usa. El título y el artista de Spotify salen en Vice Music y en los avisos, no en la rueda.

## Qué se ha comprobado

| Función | Compilada | Simulada | Dentro del juego |
|---|---|---|---|
| Abrir Vice Music y detectar Spotify | Sí | Sí | **Sí, por ti, con la 0.6.0** |
| Spotify suena desde el coche al bajar | Sí | Sí | **Sí, por ti, con la 0.6.0** |
| Reanudar al volver al coche | Sí | Sí, con la radio del coche hasta 12 s tarde y Spotify hasta 1,5 s tarde | No |
| Salida y paso del coche a los auriculares sin reiniciar la canción | Sí | Sí, con música local y Spotify | No |
| Controles libres con Vice Music abierta | Sí | Sí: qué acciones se retienen y cuáles no | No |
| Memoria por vehículo y personaje | Sí | Sí, incluidas 1.500 acciones al azar sin que sonaran a la vez Vice Music y la radio original o la música de una misión | No |
| Aislamiento del coche | Sí | Sí: cada abertura, la velocidad y que no haya saltos | No |
| Elegir emisora de la rueda | Sí | Sí | No |
| Icono en el móvil con VISE 1.1.0 | Sí | Sí | No |
| Radio de los auriculares | Sí | Sí | No |
| LB + cruceta abajo, toque y mantener | Sí | Sí | No |

## Qué probar

1. `Comprobar.cmd` después de abrir y cerrar el juego: debe decir si VISE cargó Vice Audio y si vio el icono.
2. Sube a tu coche y enciende Vice Music. Es necesario la primera vez.
3. Con Spotify sonando, baja del coche, aléjate hasta que calle y vuelve a subir. Espera 20 segundos sin tocar nada.
4. Sube a un coche ajeno: debe sonar su radio, y Spotify no. Vuelve al tuyo: debe volver Spotify.
5. Reinicia el juego y sube a tu coche.
6. Elige Salida: Auriculares, guarda el móvil y camina. Sube a un coche y baja.
7. Conduce y camina con Vice Music abierta, con mando y con teclado.
8. Saca el móvil y busca el icono.
9. Con música, baja una ventanilla, abre la capota y acelera. La música debe ceder poco a poco, y las sirenas y diálogos oírse como siempre.

Si algo falla, envía `vise.log`, `vice-audio.ini` y el número del paso.
