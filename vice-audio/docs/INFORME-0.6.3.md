# Informe de la 0.6.3

Responde a tu auditoría de la 0.6.2. **Nada de esta versión se ha probado dentro del juego**: no tengo acceso a él. Todo lo comprobado es simulación, o Windows sin el juego.

## Resumen

| Petición | Resultado |
|---|---|
| Detección de llamadas que se apagaba para siempre | Corregida. Tenías razón |
| Bajar la música en llamadas y conversaciones | Viene encendido, con música local y Spotify |
| Overlay con G-SYNC, VRR, XeSS FG y ritmo de LMB | Menos cambios de orden de ventanas y avisos que se pueden quitar. El riesgo que queda solo se mide en tu equipo |
| Sin disparos accidentales | Con Vice Music abierta no se puede disparar ni golpear. Andar, conducir, cámara y apuntar a pie siguen libres |
| Emisora propia en la rueda | VISE no puede. Con ViceHook sí es posible: incluida, experimental y apagada |
| Vice Music dentro de la pantalla del móvil | No es posible sin enganchar DirectX. Sigue como ventana alineada con la pantalla |
| Acústica | Aberturas según lo cerca que están; Spotify más parecido a la música local |

## El fallo de las llamadas

Un único error de `phone_call_state` ponía `calls_known_` a falso hasta cerrar el juego. Reproducido: con el código de la 0.6.2 fallan 60 comprobaciones nuevas; ahora, ninguna.

- Ante un error se conserva lo último sabido durante 2 segundos y se vuelve a preguntar, cada vez con más espera, entre 1 y 10 segundos.
- Una llamada que suena sin contestar deja de contar a los 60 segundos, y colgar cuenta aunque la pantalla siga abierta.
- Busqué el mismo defecto en otras partes. Lo tenían el icono del móvil, los avisos, la señal de misión y las consultas opcionales de puertas y ventanillas. También se recuperan.

## Llamadas y conversaciones

La música baja al 30 % y vuelve sola a su nivel. Si coinciden las dos, no baja el doble. Si la pausas durante la llamada, sigue pausada. Con Spotify se hace en el mezclador de Windows, sin pausarla.

**Tus ajustes.** Si tenías las dos en "Sigue", que era el valor de fábrica, pasan a "Baja" una sola vez y un aviso te lo dice. Si habías cambiado alguna, no se toca ninguna. Para volver: Ajustes → Según la situación.

Límite: las conversaciones que detecta son las del guion, no las de los peatones. Cuándo empieza y termina cada señal en el juego está sin comprobar.

## Overlay, G-SYNC, VRR y Frame Generation

Leído en el código de LMB 0.9.1:

| Hecho | Consecuencia |
|---|---|
| LMB presenta sin esperar a la pantalla y permitiendo "tearing"; eso es lo que siguen G-SYNC y FreeSync | Con VSync o `LARP_NO_TEARING`, no hay VRR, con o sin Vice Audio |
| Su límite automático de fotogramas ya cuenta los generados por XeSS | Vice Audio no debe limitar nada, y no lo hace |
| Al perder el foco, el juego deja de ser la ventana principal y avisa a su generador de fotogramas | Vice Music nunca toma el foco |
| Al buscar la ventana del juego, ignora las que dejan pasar los clics | La de Vice Music es de ese tipo |

**El riesgo real** es de Windows: una ventana visible encima puede hacer que componga el juego en vez de enviarlo directo a la pantalla. Eso puede alterar VRR o sumar latencia mientras se ve. Oculta, no cuenta.

Qué cambia:

- La ventana solo pide ponerse encima al aparecer o si de verdad ha quedado debajo. Antes lo pedía en cada dibujo.
- **Ajustes → "Avisos flotantes"**: en "No", la ventana solo existe mientras Vice Music está abierta, nunca por un aviso de canción.
- `window = false` sigue quitándola del todo.
- Sigue sin tocar DirectX, la swapchain ni el overlay de VISE.

Cómo medirlo, con PresentMon: sección "G-SYNC y ventana" de `PRUEBAS.md`.

## Controles

| Con Vice Music abierta | A pie | En vehículo |
|---|---|---|
| Moverse, girar, acelerar, frenar, cámara, claxon | Libre | Libre |
| Disparar y golpear, con teclado, ratón o mando | **Retenido** | **Retenido** |
| Apuntar | Libre | Con mando, retenido: comparte LB con el menú |
| Cambiar de arma, esquivar, habilidad especial | Con mando, retenido | Con mando, retenido |

Al cerrar, todo sigue retenido hasta soltar el botón o la tecla y 0,15 segundos más. En la 0.6.2 faltaba con teclado. Es un cambio respecto a esa versión, donde sí se podía disparar.

Límite: los nombres de las acciones salen del menú oficial de VISE. Si el juego dispara con otra que nadie ha documentado, se escaparía.

## Emisora propia en la rueda

| Vía | Qué hace | Decisión |
|---|---|---|
| VISE 1.1.0, `radio_station_add` | **Sustituye** una emisora original hasta reiniciar | No recomendada. Sigue apagada |
| ViceHook 0.32 o posterior, `radioStationAdd` | **Añade** una emisora sin quitar ninguna, con función pública y documentada | Incluida, apagada |

Para probarla necesitas ViceHook además de VISE, y en `vice-audio.ini`, sección `[radio]`:

```
vicehook_station = true
```

Vice Audio pide la emisora y se enciende al sintonizarla; al poner otra, se apaga. La emisora no lleva sonido propio: lo pone Vice Audio, con todo su audio espacial y Spotify.

Antes de activarla:

- Quien cambia la memoria del juego es ViceHook, no Vice Audio. No toca la partida.
- Sus autores anotan que, al volver a sintonizarla, sonó un momento y el juego regresó a su emisora. No la dan por comprobada en la rueda.
- Documentan ViceHook junto a VISE con una versión de VISE anterior a la tuya. Si el juego falla, quita ViceHook.
- Solo la he probado con un ViceHook simulado.

## Vice Music dentro del móvil

| Vía | Qué falta |
|---|---|
| VISE | Su documentación dice que el dibujo directo en el cristal no está disponible. Su lienzo necesita el overlay de DirectX 12, incompatible con Frame Generation |
| ViceHook, `phoneScreenShow` | Dibuja en la pantalla real, pero enganchando DirectX 12. Descartado por tus condiciones |

Sigue como hasta ahora: icono propio en el móvil y Vice Music en una ventana que cubre su pantalla. Haría falta que VISE ofreciera un lienzo que no dependa de su overlay.

## Acústica

| Situación | Música local | Spotify |
|---|---|---|
| Dentro, abertura delantera | Baja y pierde graves | Baja |
| Dentro, ventanilla trasera o maletero | Igual, pero menos que delante. Antes contaban como las delanteras | Baja menos |
| Fuera, coche cerrado | Filtro que apaga agudos | Baja lo que ese filtro quitaría de sonoridad. Antes se quedaba más alta de lo debido |
| Lado del que viene | Se mezcla en mono y se sitúa | Balance hasta el 80 %, para no perder lo grabado en un solo canal |
| Distancia y paredes | Volumen y tono | Volumen |
| Auriculares | Entera, el coche no influye | Igual |
| Eco de garaje | Sí | No es posible |

A Spotify solo se le puede cambiar el volumen y el balance. Filtrarla exigiría capturar su sonido.

La compensación de Spotify es un cálculo mío, con la ponderación de sonoridad BS.1770 y un espectro musical típico. Falta ajustarla de oído.

## VicePack y tus datos

La interfaz para otros mods no cambia: misma versión, funciones y archivo `vice_music_api.h`. En el repositorio el pack se llama "Vice Experience"; entiendo que es VicePack. Si no lo es, dímelo.

Se conservan ajustes, música, listas y memoria de vehículos. No se escribe en partidas. No hay funciones nativas nuevas: son las mismas 50 de la 0.6.2, contrastadas por nombre y hash con la tabla de VISE.

## Qué está comprobado

| Función | Simulada | Windows sin el juego | Dentro de GTA VI |
|---|---|---|---|
| Recuperar la detección de llamadas | Sí | Sí, con VISE simulado | No |
| Bajar y recuperar la música | Sí, medido en la señal | Volumen de Spotify: mezclador real y reproductor de prueba | No |
| Retener disparos y soltar al cerrar | Sí | Sí, con el `.asi` y teclas simuladas | No |
| Ventana solo encima cuando hace falta | Sí, en Wine | Sí, con una ventana de prueba | No |
| Efecto en G-SYNC, VRR y Frame Generation | No es posible | No | No |
| Emisora con ViceHook | Sí, con uno simulado | Sí, con uno simulado | No |
| Acústica | Sí, medida en la señal | Cálculo | No |

## Qué probar primero

1. Recibe una llamada con música: debe bajar y volver al colgar.
2. Con Vice Music abierta y un arma en la mano, pulsa disparar a pie y en coche, con mando y con ratón. No debe disparar. Ciérrala con B y con Retroceso: tampoco.
3. Mira G-SYNC con Vice Music abierta y cerrada, y con "Avisos flotantes" en "No".
4. Con Spotify, baja del coche y compara el volumen con el de una canción local.
