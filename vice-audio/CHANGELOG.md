# Cambios

## 0.6.4 (27 de diciembre de 2026) – La rueda de emisoras

Sin probar dentro del juego: **la rueda no se da por resuelta hasta que funcione en el tuyo.** Detalle en `INFORME-0.6.4.md`.

### Corregido

- **Elegir la emisora en la rueda no hacía nada** en varios casos: con Vice Music ya encendida, con Spotify en pausa, en los primeros 4 segundos tras subir, o si el juego no daba la radio por encendida.
- Cambiar a otra emisora justo después ya no la deja muda.
- La emisora que VISE pone en la rueda no se reconocía nunca: buscaba un identificador equivocado.
- A pie, la emisora propia no se tenía en cuenta.

### Nuevo

- **Emisora propia "Vice Music", con su icono, al final de la rueda y sin quitar ninguna.** No necesita ViceHook. Es la primera vez que Vice Audio escribe en la memoria del juego, solo en su lista de emisoras. Se quita con `own_station = off`.
- Elegirla pone Spotify, elegir otra lo pausa y volver lo reanuda, sin abrir el menú.
- `ViceAudio\rueda.txt`: qué responde el juego, qué decide Vice Music y por qué. `Comprobar.cmd` dice si la emisora está puesta.

### Cambia

- Con la emisora propia puesta, encender la radio a pie ya no pone Vice Music por sí solo: suena lo que elijas en la rueda.
- La emisora se llama "Vice Music" en lugar de "Vice Audio". Si le habías puesto otro nombre, se conserva.
- Desaparecen `wheel_station` y `vicehook_station`.

### También nuevo

- **Experimental y apagado: el icono de Vice Music abre un reproductor de texto en la pantalla Ajustes del móvil**, sin ventana ni overlay. Canción, artista, pausa, anterior, siguiente, volumen, Spotify y salida, en dos o tres filas. Se activa en Ajustes → "Móvil nativo (prueba)" y necesita VISE 1.1.0.
- Todo vuelve a su sitio al salir de la pantalla. Ajustes, desde su propio icono, no cambia.
- El menú completo sigue igual. Si no activas la opción, nada cambia respecto a la 0.6.3.

## 0.6.3 (27 de diciembre de 2026) – Llamadas, controles y acústica

Sin probar dentro del juego. Detalle en `INFORME-0.6.3.md`.

### Corregido

- **Un error pasajero de VISE ya no apaga la detección de llamadas** hasta cerrar el juego. Se reintenta. Lo mismo para el icono del móvil, los avisos, la señal de misión y las consultas de puertas y ventanillas.
- Al cerrar Vice Music con el teclado, la tecla ya no puede llegar al juego.

### Cambia

- **La música baja en llamadas y conversaciones**, y vuelve después. Si no habías tocado esos ajustes, cambian una vez y se avisa.
- **Con Vice Music abierta no se puede disparar ni golpear.** Andar, conducir y la cámara siguen libres.
- Dentro del coche, lo que se abre delante se nota más que lo de atrás.
- Spotify, desde fuera del coche, baja lo que perdería la música local con su filtro, y su balance no vacía un canal.
- La ventana solo pide ponerse encima del juego cuando hace falta.

### Nuevo

- Ajustes → "Avisos flotantes", para que ninguna ventana aparezca mientras juegas.
- Experimental y apagado: emisora propia en la rueda, sin sustituir ninguna, si tienes ViceHook (`vicehook_station`).

## 0.6.2 (27 de diciembre de 2026) – Tras la primera prueba en el juego

Lo nuevo no se ha probado dentro del juego. Requiere VISE 1.1.0 para el icono del móvil. Detalle en `INFORME-0.6.2.md`.

### Corregido

- **La música vuelve sola al subir al coche.** La radio que el juego enciende tarde ya no apaga Vice Audio, y una pausa por distancia que llega tarde ya no se toma por tuya.
- **"Emisora en la rueda" se puede cambiar:** recorre las emisoras del juego.
- **El icono del móvil** viene encendido y se reintenta si el juego no lo acepta a la primera.
- **Se puede andar y conducir con Vice Music abierta.** Solo se retienen los botones del menú, y Buscar no toma las letras hasta que pulsas Intro.

### Cambia

- **Vice Music ya no suena en todos los coches.** Cada vehículo recuerda, por personaje, lo último que oíste en él; los demás conservan su radio original. Enciéndela una vez en el tuyo. Para lo de antes: Ajustes → "Al subir" → "Siempre Vice Music".
- Calla mientras suena la música de una misión.

### Nuevo

- **Salida:** automática, auriculares, vehículo o altavoz del teléfono. Sustituye a la fila "Auriculares" y convierte tu ajuste.
- **Aislamiento del coche:** al bajar ventanillas, abrir puertas o la capota, la música cede sitio a la calle, poco a poco y más con la velocidad. También con Spotify, solo en volumen. El sonido del juego no se toca.
- LB + cruceta abajo: un toque abre el menú; mantener enciende, apaga o reanuda.
- Encender la radio a pie, con auriculares, pone Vice Music.
- En Sonando se lee por qué está en pausa.
- El instalador deja elegir otra carpeta aunque solo encuentre una.

## 0.6.1 (26 de diciembre de 2026) – Estabilidad

Sin funciones nuevas. Sin probar dentro del juego ni con la aplicación real de Spotify. Detalle en `INFORME-CORRECCIONES-0.6.1.md`.

- **La nota con tu volumen de Spotify ya no se borra antes de tiempo.** Si Windows rechazaba la vuelta al terminar una atenuación y el juego se cerraba de golpe, Spotify se quedaba bajo. Ahora se borra solo después de leer en Windows que el volumen es el tuyo.
- Lo mismo si Windows acepta el cambio pero no lo aplica, o solo devuelve una parte.
- `Restaurar.cmd` también lo comprueba leyendo.
- Si arreglas el volumen a mano mientras Windows rechaza la vuelta, se respeta lo que pongas.
- Por precaución, un redondeo ya no puede dar un volumen por debajo de cero. No afectaba al juego.

## 0.6.0 (26 de diciembre de 2026) – LMB Moonshot

Sin probar dentro del juego ni con la aplicación real de Spotify. Con LMB 0.9.1, VISE debe estar junto a `larp.exe`; ver `INFORME-MOONSHOT.md`.

### Corregido: volumen de Spotify

- Si Windows rechazaba un cambio de volumen, el mod lo daba por hecho y después confundía su propio valor con el tuyo.
- Al terminar, olvidaba tu volumen antes de comprobar que Windows lo había devuelto. Un fallo en ese momento podía dejarlo bajo para siempre.
- Si no se podía escribir en disco la nota con tu volumen, lo bajaba igualmente. Ahora no lo toca sin tenerla.
- Un error en una de las salidas de Spotify impedía devolver las demás.
- Al cerrar el juego lo intenta hasta cuatro veces, no una.

### LMB Moonshot

- El instalador reconoce la nueva organización de carpetas y usa la VISE que carga LMB. Si está en el sitio equivocado, lo explica.
- Ya detecta el juego abierto con Moonshot; antes podía instalar con él en marcha.
- Si tenías Vice Audio en `bin`, copia tus ajustes, música y listas al sitio nuevo, sin borrar nada.
- `Comprobar.cmd` lee `vise.log` y dice si VISE cargó Vice Audio la última vez.
- "Icono en el móvil" pone "No disponible" cuando VISE no puede usar el móvil.

### Para otros mods

- Interfaz pública documentada: consultar qué suena, controlarlo, bajarlo un rato o mostrar otra interfaz. Ver `API.md`. Se puede desactivar en la sección `[interop]`.
- Dos copias de Vice Audio ya no pueden funcionar a la vez.

### Instalador

- Si no puede devolver el volumen de Spotify, te dice cuál tenías.

## 0.5.0 (26 de diciembre de 2026) – Spotify en el mundo

Spotify deja de ser solo un mando a distancia: ahora suena desde el coche. Sin probar dentro del juego ni con la aplicación real de Spotify.

### Spotify

- **Sonido situado.** Baja con la distancia, se oye por el lado del coche y cambia con puertas, ventanillas y paredes. Usa el volumen por aplicación de Windows; el sonido no pasa por el mod. Sin filtros ni eco: eso sigue siendo solo de la música local.
- Al bajar del coche ya no se corta: sigue en él, se pausa cuando dejas de oírla y vuelve al acercarte.
- Fundidos al empezar, al salir y al pausar.
- "Baja" en conversaciones, llamadas, combates y demás situaciones ahora también vale para Spotify.
- Volumen propio desde Vice Music, con teclas o con el mando.
- Tu volumen de Windows se apunta antes de tocarlo y se devuelve siempre, también tras un cierre brusco.
- **Accesos.** Guarda enlaces de tus playlists, álbumes, artistas y canciones, y ábrelos en Spotify desde Vice Music.
- "Buscar en Spotify" abre la aplicación con lo que hayas escrito.

### En el juego

- Eco cuando tú y el coche estáis en el mismo garaje (música local).
- Bajo el agua, con auriculares, la música se oye apagada si has elegido que siga.
- Nueva situación: motor apagado. Experimental y sin efecto de fábrica.

### Controles

- Nuevas teclas: reproducir o pausar, subir y bajar volumen, abrir Buscar y abrir Biblioteca. También admite el teclado numérico.
- Todas las combinaciones del mando se pueden cambiar.

### Instalador

- `Restaurar.cmd`, `Version-Anterior.cmd` y `Desinstalar.cmd` devuelven el volumen de Spotify si quedó pendiente. `Comprobar.cmd` avisa.

### Qué no cambia

La cuenta de Spotify no se enlaza. Por eso su cola, tus favoritos y las listas completas siguen en su aplicación; los motivos están en `VIABILIDAD.md`.

## 0.4.0 (26 de diciembre de 2026) – Immersive Music Update

Vice Music pasa a ser una aplicación completa y la música se adapta a lo que hace el personaje. Sin probar dentro del juego.

### Corregido

- **Auriculares que seguían "puestos" sin llevarlos.** Si la radio del juego había sonado a pie, ese indicio podía más que el vestuario. Ahora el vestuario confirmado manda siempre; el indicio solo cuenta si no se puede leer, y se olvida al subir a un vehículo o cambiar de personaje. Si el vestuario deja de responder, su último dato vale 3 minutos. Jason y Lucía se recuerdan por separado.
- Saltar de canción sin fundido ya no produce un chasquido.
- Al pausar o reanudar Spotify, Vice Music ya no muestra durante un instante el estado anterior.
- Con el equipo muy cargado, cambiar de canción ya no espera a que el motor termine de preparar el sonido.
- Las listas `.m3u` con tabuladores ya no estropean los acentos.

### Vice Music

- Diseño nuevo, con Inicio, Buscar, Biblioteca, Playlists, Favoritos, Historial, Sonando y Ajustes. Sustituye al menú y al panel del móvil de la 0.3.0: es la misma aplicación en los dos sitios.
- Búsqueda de canciones, artistas, álbumes y listas, sin distinguir acentos, con teclado en pantalla o físico.
- Crear, renombrar, ordenar y eliminar playlists; elegir cualquier canción; cola; favoritos; historial.
- Orden aleatorio, repetir la lista o la canción, barra de progreso manejable y fundido de 0 a 8 segundos.
- Con Spotify, orden aleatorio, repetir y avanzar aparecen solo si su aplicación los ofrece a Windows. Lo que no se puede hacer no tiene botón.

### En el coche y a pie

- Recuerda la canción, el segundo, la cola y la fuente entre partidas.
- Acústica interior: al abrir puertas, ventanillas o techo se pierden graves.
- Con el coche en la calle y el personaje dentro de un edificio, la música se oye apagada.
- Nueve situaciones con ajuste propio: natación, conversaciones, llamadas, misiones, cinemáticas, combates, menú de pausa, cargas y cambio de personaje. En cada una la música sigue, baja o calla.
- La bajada en conversaciones es progresiva y se recupera sola. Conversaciones, llamadas y combates son experimentales y vienen sin efecto: la música sigue.
- Opcional: LB + cruceta para cambiar de canción y encender la emisora sin abrir nada.

### Por dentro

- La lectura de disco (biblioteca, carátulas, listas, búsqueda) tiene su propio hilo: cargar una carátula no puede cortar el sonido.
- Volver a buscar música solo lee los archivos que han cambiado.
- Vice Music, los avisos y la situación del personaje son piezas separadas, preparadas para Vice Experience.

## 0.3.0 (26 de diciembre de 2026) – Personal Music Update

La música acompaña al personaje. Sin probar dentro del juego.

### Auriculares

- Detecta si Jason o Lucía llevan puestos los Clef Earbuds o los Clef Headphones, leyendo su vestuario. No lo modifica.
- Al bajar del coche con ellos puestos, la canción sigue por donde iba. Al quitárselos, se pausa.
- Sigue sonando al caminar, correr, ir en bicicleta o hacer actividades. Al nadar se calla (se puede cambiar).
- Cada personaje tiene los suyos: al cambiar, la música sigue solo si el otro también los lleva.
- La emisora elegida en la rueda enciende Vice Audio también a pie. La radio original que suena por los auriculares se apaga y se devuelve aparte de la del coche.
- Modo manual, en Ajustes o con una tecla, por si la detección falla.

### Vice Music

- Pantalla nueva sobre el móvil del personaje: carátula, título, artista, álbum, progreso, controles, volumen, fuente, estado de Spotify y auriculares.
- Se abre con el atajo del menú (F6 o LB + cruceta abajo) teniendo el móvil en la mano. Se maneja entera con el mando.
- Experimental y apagado de fábrica: icono propio en el móvil.

### Reproducción

- Una sola máquina de estados decide dónde suena la música: coche, auriculares, actividad, a pie, natación, misión, cinemática, cambio de personaje, carga y pausa.
- Pasar del coche a los auriculares no envía ninguna orden a Spotify.
- Álbum y carátula: de los archivos locales (ID3, FLAC, `cover.jpg` o `folder.jpg`) y los que Spotify entrega a Windows. Las carátulas no se guardan en disco.
- En una bicicleta, la música va por los auriculares.

### Instalador y conflictos

- Encuentra LMB Launcher independiente, sin Americas Launcher: por el programa abierto, por lo que Windows recuerda de él y en carpetas habituales. Si no lo encuentra, abre un selector de carpeta.
- Distingue "no hay LMB" de "hay LMB sin VISE".
- Detecta TheBigRadVIo, con ViceHook o VISE, también en las carpetas `mods` de LMB.
- Avisa si el overlay de VISE está activado.

### Corregido

- Tras cambiar de canción en el menú y cerrarlo, ya no aparece un aviso con lo que acababas de ver.
- El menú ya no se queda a la vista si el juego se pausa con él abierto.

## 0.2.1 (26 de diciembre de 2026)

Versión de correcciones. Sin probar dentro del juego.

### Spotify

| Problema en 0.2.0 | Ahora |
|---|---|
| Seguía sonando en cargas, viajes rápidos o cambios de personaje | Se pausa a los 0,75 segundos y vuelve sola |
| Seguía sonando si el juego dejaba de responder | Se pausa entre 1,5 y 2 segundos después, sin depender del juego |
| Al cerrar y abrir Spotify no se reanudaba | Se reanuda, salvo que la hubieras pausado tú |
| Una pausa hecha en Spotify no se distinguía de las del mod | Se respeta hasta que vuelvas a reproducir |
| Una lectura antigua podía deshacer tu última pulsación, o una orden vieja llegar tarde | No hay cola de órdenes: el juego fija un objetivo y un solo hilo lo cumple |
| Un fallo suelto y una avería se trataban igual | El aislado se ignora. Con tres seguidos se reconecta, espaciando los intentos de 0,3 a 30 segundos, y el menú lo indica |
| Al descargar el mod, la música seguía | Se pausa si la puso el mod |

### Otros mods de radio

- Con un conflicto confirmado, Vice Audio no se puede encender por ningún camino: tecla, menú, rueda o ajuste guardado. Cada intento explica con qué mod choca.
- Se comprueba antes del primer fotograma y se repite durante la partida. Mientras hay una sospecha, espera callada.
- Hacen falta dos detecciones seguidas. Solo cuentan los complementos cargados desde `plugins` o `mods`, con nombre exacto y entrada de VISE o ViceHook.
- Reconoce las copias que VISE crea al recargar complementos. La 0.2.0 no las veía.
- El instalador ya no confunde las copias de seguridad de AuxVI con un mod activo.

### Radio original

- El mod recuerda si fue él quien la apagó. Solo entonces la devuelve; si la tenías apagada, sigue apagada.
- Si no puede devolverla en ese momento (a pie, en una carga o con la misión al mando), espera. En 0.2.0 se perdía.
- Vuelve también tras errores repetidos, en modo seguro y al recargar el complemento.
- Corregido: tras una pausa por errores, el mod podía tomar la radio devuelta por una elección tuya y apagarse.
- El modo seguro arranca con la emisora apagada y ya no cambia tus ajustes guardados.

### Estabilidad

- El cierre tiene un límite de 2,5 segundos aunque Spotify o el controlador de audio estén colgados.
- Los errores aislados ya no se suman a lo largo de la partida.
- Se detectan también el cambio de personaje y la pantalla de carga mediante dos nativas más.

### Instalador

- `Version-Anterior.cmd` vuelve a la versión previa sin tocar ajustes, música ni listas. Ejecutarlo otra vez deshace el cambio.
- Reinstalar la misma versión ya no borra la copia de la anterior.

### Compilación

- El `.asi` sale idéntico, byte a byte, con las mismas herramientas. Ver `docs/COMPILAR.md`.

## 0.2.0 (26 de diciembre de 2026)

Sin probar dentro del juego.

### Errores corregidos de 0.1.0

| Gravedad | Problema | Corrección |
|---|---|---|
| Alta | Un OGG dañado podía cerrar el juego (fallo de memoria en stb_vorbis) | Decodificador corregido; detalles en `third_party/PARCHES.md` |
| Alta | `IS_PED_IN_ANY_VEHICLE` se llamaba con 3 argumentos de 5 | Argumentos completos |
| Alta | Con `window = false`, el menú se abría invisible y retenía los controles | No se abre sin ventana |
| Media | Seis errores en toda la sesión apagaban el mod hasta reiniciar | Pausa y reintento; solo cuentan errores seguidos |
| Media | Tras un fallo del motor o de todos los archivos, la música no volvía | Reintento cada 3 segundos |
| Media | La ventana del menú no atendía a Windows mientras estaba oculta | Atiende siempre y se destruye a los 10 segundos |
| Media | En Windows se perdía un cambio de ajustes si otro programa tenía abierto el INI | Reintentos durante medio segundo |
| Media | El cierre podía esperar varios segundos a Spotify | Se interrumpe en 0,1 segundos |
| Baja | Carrera en el contador de la cola de audio | Lectura ordenada y acotada |
| Baja | Valores no numéricos podían llegar al filtro de audio | Se descartan |
| Baja | Pulsaciones fantasma al volver a la ventana del juego | Lo ya pulsado no cuenta |
| Baja | Un fallo suelto de Windows mostraba Spotify como cerrado | Hacen falta tres seguidos |

### Nuevo

- Encender Vice Audio desde una emisora de la rueda, sin modificar ninguna.
- Listas: subcarpetas, `.m3u`, `.m3u8`, crear, añadir y quitar desde el menú.
- Menú en tres páginas, desplazamiento, resaltado animado y cierre automático.
- Audio espacial por aberturas: una puerta o ventanilla abierta se oye más desde su lado, y se mueve con el coche.
- Silencio en misiones y cinemáticas, configurable.
- Spotify: distingue "cerrado" de "abierto sin sesión", elige la aplicación oficial y avisa si rechaza una orden.
- Modo seguro tras dos arranques fallidos y aviso de otros mods de radio.
- Instalador: suma de todos los archivos, vuelta atrás si falla, copia de la versión anterior y `Restaurar.cmd`.
- `vise.ini` vuelve byte a byte a su estado si nadie más lo ha cambiado.

### Rendimiento

- El menú no se vuelve a pintar si no ha cambiado.
- Las nativas opcionales que fallan tres veces dejan de llamarse.
- Si VISE no responde, se reduce la frecuencia de las consultas.
