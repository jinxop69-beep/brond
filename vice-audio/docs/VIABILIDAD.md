# Viabilidad técnica

Revisado el 27 de diciembre de 2026 leyendo código y documentación. "Según su documentación" significa que no se ha comprobado en el juego.

## Proyectos analizados

| Proyecto | Arquitectura | Licencia | Uso en Vice Audio |
|---|---|---|---|
| [VISE](https://github.com/letilav0/VISE) 1.1.0 | Cargador y SDK con ABI C estable y nativas por hash | MIT | **SDK elegido.** Se incluyen sus cabeceras |
| [ViceHook](https://github.com/0x000NULL/vicehook) | Script hook y cargador `.asi`. Su reproducción de audio va por Windows, no por el mezclador del juego | MIT | De él proceden la disposición de la radio y dos patrones de código para la emisora propia. No hace falta instalarlo |
| [AuxVI](https://github.com/MenfaMAN/auxvi) | Complemento en Rust que lleva Spotify al mezclador de radio | AGPL-3.0 | Solo referencia. Su enfoque con Spotify queda fuera de los requisitos |
| [Custom Radio (VODKA)](https://github.com/JaredWogan/GTA-6-Custom-Radio-Station-VODKA) | Complemento de VISE con hooks MinHook en la rueda y el audio | Sin licencia general; GPL-3.0 en una parte | Solo referencia |
| [TheBigRadVIo](https://github.com/SixEyedVixen/TheBigRadVIo-Mod) 2.2.2 (`6e78a92`) | Sustituye WKTT, captura el reproductor y lo mezcla con efecto espacial | GPL-3.0 o posterior | Solo referencia; ver [COMPARATIVA.md](COMPARATIVA.md) |
| [Custom Radio (kunaiss)](https://github.com/kunaiss/GTA-6-Custom-Radio-Station) (`675ccb3`) | Emisoras propias en la rueda con varias fuentes, para VISE | GPL-3.0 | Solo referencia |
| [EtsNowPlaying](COMPARATIVA-WESTPLAY-ETSNowPlaying.md) (`76ca113`) | Controles multimedia y volumen de Spotify para simuladores de camión | MIT | Confirma la vía elegida. Sin código copiado |
| [WestPlay](COMPARATIVA-WESTPLAY-ETSNowPlaying.md) (`30e9de7`) | Pantalla de coche con navegador propio | GPL-3.0 hasta 2.4.1; cerrada después | Solo referencia |
| [larp-more-better](https://github.com/larp-more-better/larp-more-better) | El port LMB | GPL-3.0 | Interoperabilidad: se siguen sus protocolos, sin copiar código |

## Por qué VISE

- ABI versionada que solo crece, y documentación de las nativas que hacen falta.
- Vice Audio no lee memoria del juego, no usa direcciones y no instala hooks. Solo llama a funciones de la ABI.
- Los hashes proceden de `vise_natives.hpp` y corresponden a 1.0.2.1. Por eso el mod se niega a arrancar con otra versión.

## Versiones comprobadas

| Proyecto | Revisado para 0.6.4 | Efecto en Vice Audio |
|---|---|---|
| LMB 0.9.1 (`8e9044a`) | Motor nativo, con `larp.exe` en la carpeta principal | VISE debe estar a su lado. Ver [INFORME-MOONSHOT.md](INFORME-MOONSHOT.md). Las versiones anteriores siguen valiendo |
| VISE 1.1.0 (27 de diciembre) | Recupera el móvil con LMB 0.9.1 (#535) | Hace falta para el icono y para el móvil nativo experimental |
| ViceHook 0.35.0 | Añade emisoras a la rueda sin sustituir ninguna | Se reutiliza su método y sus patrones de código (MIT), sin su DLL ni sus enganches. Ver [INFORME-0.6.4.md](INFORME-0.6.4.md) |

"Ninguno" es una conclusión del código, no de una prueba con LMB.

Las 50 nativas que usa el mod existen en la tabla de VISE para 1.0.2.1 con el mismo nombre y hash (`tools/check_natives.py`).

## Límites de VISE al descargar

Su documentación prohíbe llamar a nativas desde la carga y la descarga de un complemento, y en 1.0.1 la llamada se rechaza sin llegar al juego. Por eso la radio original se devuelve siempre desde un fotograma. TheBigRadVIo, AuxVI, Custom Radio y GTA6 FM se reconocen por el nombre de archivo que publican.

## Auriculares: qué se ha investigado

| Función | Resultado |
|---|---|
| `_IS_PED_WEARING_ITEM_IN_CATEGORY` | **Descartada.** Los autores de AuxVI anotan que, en el juego, responde "no" con los auriculares puestos |
| `_IS_PED_WEARING_ITEM_WITH_TAG` | Descartada: nadie documenta qué significan sus argumentos |
| `_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED` | Descartada: devuelve datos de forma desconocida |
| `_GET_LOCAL_PLAYER_RADIO_IS_ON` | **Usada.** A pie, indica que la radio suena por los auriculares |
| `_GET_PLAYER_RADIO_STATION_HASH` | **Usada.** A pie puede responder 0 con la radio encendida; se completa con `_GET_ENTITY_TUNED_RADIO_STATION` |
| `IS_PED_USING_SCENARIO_HASH` | Descartada: no hay identificadores verificados del gimnasio. Se usa `IS_PED_USING_ANY_SCENARIO`, que solo dice si hay una actividad |

El método elegido es leer el vestuario en el inventario, como hace el menú oficial de VISE (MIT). De él proceden la forma de los registros y los 24 identificadores de auriculares. Vice Audio solo llama a cuatro funciones de lectura.

TheBigRadVIo y kunaiss no miran la prenda: usan si el personaje va a pie, la radio sintonizada y teclas manuales.

## Vehículos: qué se ha investigado

| Función | Resultado |
|---|---|
| `GET_ENTITY_MODEL` | **Usada.** La documentación de VISE la da por comprobada en ejecución |
| `IS_VEHICLE_STOLEN` | **Usada con cautela.** Firma deducida del código. Si falla, el vehículo cuenta como desconocido |
| `AUDIO_IS_MUSIC_PLAYING` | **Usada solo en misiones.** Firma corroborada; no se documenta cuándo se activa exactamente |
| `_GET_PERSCHAR_VEHICLE` | Descartada: firma deducida y sin documentar qué devuelve |
| Matrícula | Descartada: la función de lectura no existe en 1.0.2.1 |
| `IS_ENTITY_A_MISSION_ENTITY` | Descartada: no distingue un coche del guion de otro creado por un mod |

## Situaciones: qué se ha investigado

| Función | Resultado |
|---|---|
| `_IS_ANY_SCRIPTED_CONVERSATION_PLAYING` | Usada; la música baja desde la 0.6.3. La documentación de VISE la marca como verificada con fiabilidad media |
| `IS_PED_IN_COMBAT`, `IS_PED_IN_MELEE_COMBAT` | Usadas, apagadas de fábrica |
| `phone_call_state` de VISE | Usada; la música baja desde la 0.6.3. Informa de la pantalla de llamada y de si hay conexión |
| `GET_INTERIOR_FROM_ENTITY`, `IS_VALID_INTERIOR` | Usadas para saber si hay una pared entre el personaje y su coche |
| Desactivar todos los controles a la vez | La nativa no está en la tabla de VISE. Al escribir se frena una lista de acciones conocidas |

Una conversación que dure más de 4 minutos, o una llamada de más de 10, deja de contar: protege de una consulta que se quede en "sí".

## Móvil: qué permite VISE

| Función | Decisión |
|---|---|
| Saber si el móvil está abierto y dónde está su pantalla | Usada. Se consulta sin escribir nada |
| Reservar la pantalla mientras Vice Music está abierta | Usada |
| Icono en el móvil | Usado, y se puede quitar. Con LMB 0.9.1 necesita VISE 1.1.0 |
| Pantalla Ajustes prestada, con textos propios | Experimental y apagada. Solo texto, dos o tres filas. Ver [INFORME-0.6.4.md](INFORME-0.6.4.md) |
| Páginas a pantalla completa y dibujo con su interfaz | Descartado: lo primero está sin probar y lo segundo activa el overlay |

## Spotify: qué vía oficial usar

| Vía | Decisión |
|---|---|
| Controles multimedia de Windows | **Usada.** Título, artista, álbum, carátula, posición y órdenes. Orden aleatorio, repetir y avanzar, si la aplicación los anuncia |
| Volumen por aplicación de Windows | **Usada desde 0.5.0.** Volumen, lado y fundidos, sin recibir el sonido. Ver `INFORME-SONIDO-ESPACIAL.md` |
| Enlaces `spotify:` | **Usada desde 0.5.0.** Abren la aplicación oficial en una playlist, álbum, artista, canción o búsqueda |
| API web, con tu cuenta | **No implementada** |
| Reproductor web de Spotify, propio o en un navegador integrado | **No implementada** |
| Capturar o redirigir su sonido | Descartada |

**Por qué no se enlaza tu cuenta.** Estás dispuesto a hacerlo y técnicamente es posible. Lo que falta es el permiso de Spotify. Leído el 26 de diciembre de 2026:

| Documento | Qué dice |
|---|---|
| [Condiciones para desarrolladores](https://developer.spotify.com/terms), I.4 | No se puede usar la plataforma para nada que no esté expresamente autorizado |
| Condiciones de los widgets, IV.4 | Hace falta aprobación por escrito para incorporar contenido de Spotify a cualquier función de un juego |
| [Política](https://developer.spotify.com/policy), III | Excluye crear juegos, sincronizar con contenido visual, y mezclar o solapar su contenido con otro sonido. Repetir la experiencia básica de Spotify exige permiso por escrito |
| [Modo de desarrollo](https://developer.spotify.com/blog/2026-02-06-update-on-developer-access-and-platform-security) | Premium, una aplicación y cinco usuarios |

No he encontrado un procedimiento público para pedir ese permiso para un juego ni un caso en el que se haya dado a un mod. Los documentos no mencionan los mods, y no he leído las condiciones completas a partir del apartado VIII, que solo conozco por resumen. No soy abogado; ante la duda, no lo doy por permitido.

El volumen por aplicación y los enlaces no usan la plataforma para desarrolladores: son funciones de Windows y de la aplicación que ya tienes. En las normas para usuarios de Spotify no he encontrado nada sobre el volumen. Sí prohíben grabar, eludir protecciones y bloquear anuncios; Vice Audio no hace ninguna de las tres. Con una cuenta gratuita, los anuncios suenan con el mismo volumen situado que la música.

Si Spotify diera permiso por escrito, la cuenta encajaría como otra implementación de `MediaControl`.

## Ray Reconstruction y Frame Generation

El overlay de VISE engancha la cadena de presentación de DirectX 12, y con él activo Frame Generation puede quedar desactivado. Decisiones:

1. No se registran `register_hud` ni `register_ui`, que son lo que obliga a VISE a activar ese enganche.
2. Vice Music es una ventana de Windows aparte, dibujada por CPU, sin foco y transparente al ratón. Usa los estilos que LMB reconoce como superposición. Solo existe mientras hay algo que mostrar.
3. Los avisos de canción usan primero el aviso nativo del juego.

El código de LMB permite combinar DLSS con el generador XeSS; que Ray Reconstruction y XeSS FG 2x funcionen a la vez es una **deducción de ese código, no una prueba**. Con ventana superpuesta, Windows puede cambiar el modo de composición mientras está abierta, lo que podría añadir latencia. Hay que medirlo.

## Requisitos y resultado

| Requisito | Resultado |
|---|---|
| Rueda de emisoras | Emisora propia. Si no se puede poner, una original elegida por el jugador sirve de interruptor |
| Emisora con nombre propio en la rueda | Se añade escribiendo en la lista de emisoras en memoria, con el método de ViceHook (MIT). Reserva: la función de VISE, que sustituye WKTT hasta reiniciar. Sin probar en el juego; ver `INFORME-0.6.4.md` |
| Auriculares originales | Leídos del vestuario, con la salida "Auriculares" de reserva |
| Auriculares visibles y animación | Ver `INFORME-0.6.2.md` |
| Aplicación en el móvil | Vice Music, en ventana propia sobre su pantalla; el icono es opcional. Experimental: reproductor de texto en la pantalla del propio móvil |
| Detectar misiones | `mission_flag_get` de VISE y la nativa de radio controlada por guion |
| Motor apagado | `GET_IS_VEHICLE_ENGINE_RUNNING`; misma firma en VISE y ViceHook |
| Volumen de radio del juego | **No conseguido.** Sin función documentada; volumen propio |
| Audio dentro del mezclador del juego | No. Exigiría hooks. Se usa WASAPI compartido, así que la reverberación del juego no afecta a la música |
| Puertas, ventanillas y techo | Nativas documentadas; faltan por confirmar los índices de ventanilla |
| Spotify | Controles multimedia y volumen por aplicación de Windows, sin tocar su audio |

## Dependencias

| Componente | Licencia |
|---|---|
| Cabeceras de VISE; lectura del vestuario basada en su menú | MIT |
| miniaudio 0.11.26 | Dominio público o MIT-0 |
| stb_vorbis 1.22, con correcciones propias | Dominio público o MIT |
| C++/WinRT | MIT |
