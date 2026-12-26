# Informe de correcciones de 0.6.1

26 de diciembre de 2026. Versión de estabilidad: no añade funciones. Nada se ha probado dentro de GTA VI ni con la aplicación real de Spotify.

## El fallo de la auditoría: confirmado

Está en `LevelKeeper::step`, en `src/media/level.cpp`, y también estaba en 0.5.0.

**Causa.** Al terminar la atenuación (`gain=1`, `pan=0`), el mod calculaba que lo que *quería* escribir era tu volumen, y por eso daba la sesión por devuelta. Si Windows rechazaba esa escritura, la nota de recuperación se borraba igualmente en la misma vuelta.

**Consecuencia.** Mientras el juego seguía abierto, el mod lo reintentaba. Si se cerraba de golpe antes de conseguirlo, Spotify se quedaba al 20 % y ya nada recordaba tu 80 %.

| Paso | 0.6.0 | 0.6.1 |
|---|---|---|
| Tu volumen, 80 %. Atenuado al 20 % | Nota: 80 % | Nota: 80 % |
| Fin de la atenuación; Windows rechaza la vuelta | **Nota borrada** | Nota: 80 % |
| Cierre brusco | Spotify al 20 %, sin nota | Spotify al 20 %, nota: 80 % |
| Siguiente arranque o `Restaurar.cmd` | Se queda al 20 % | Vuelve al 80 % y se borra la nota |

**Corrección.** La nota se borra solo después de **leer en Windows** que el volumen y los dos canales son los tuyos. Que Windows conteste que sí no basta.

## Otros fallos encontrados al corregirlo

| Fallo | Efecto | Corrección |
|---|---|---|
| Windows acepta el cambio pero no lo aplica | El mod tomaba el volumen bajo por una decisión tuya y olvidaba el original, sin necesidad de cierre brusco | Se comprueba leyendo; si no ha cambiado, se repite |
| Vuelve el volumen, pero no el equilibrio entre izquierda y derecha | La nota se borraba con un lado aún bajo | Se comparan los tres valores |
| `Restaurar.cmd` se fiaba de la respuesta de Windows | Podía borrar la nota sin haber devuelto el volumen | Lee el resultado antes de borrarla |
| Mueves tú el mezclador mientras la vuelta está siendo rechazada | Tu ajuste se multiplicaba, como si siguiera atenuado | Vale lo que pongas |
| Con el sonido del todo a un lado, un redondeo daba un volumen de −0,00000004 | Fuera del rango que admite Windows; en las pruebas, la sesión dejaba de atenderse. **No podía ocurrir jugando**: el mod nunca lleva el sonido a más del 70 % de un lado | Limitado a cero |

El último no lo buscaba: apareció al exigir más a una prueba antigua, que no comprobaba ese paso.

## Pruebas de regresión

| Prueba | Con el código de 0.6.0 | Con 0.6.1 |
|---|---|---|
| "volumen: vuelta rechazada" | 32 fallos de 58 comprobaciones | 0 de 59 |

La diferencia de una es un caso añadido después: el usuario que lo arregla a mano.

| Caso | Dónde |
|---|---|
| 80 % → 20 %, vuelta rechazada con la sesión activa, y recuperación al arrancar | Simulado: Linux, Wine y Windows |
| Lo mismo con un proceso real que muere sin despedirse | Linux, Wine y Windows |
| Lo mismo contra el **mezclador real de Windows**: el proceso se termina a la fuerza y el siguiente devuelve el 80 % | Windows, con un reproductor de prueba |
| Windows dice que sí y no lo hace; devuelve solo una parte; el juego está en pausa | Simulado |
| `Restaurar.cmd` ante lo mismo | Simulado |
| Sonido del todo a un lado y vuelta | Simulado, y en el mezclador real |

En la prueba con el mezclador real, el rechazo lo provoca la propia prueba: no sé hacer que Windows rechace un cambio a voluntad.

## Límites que quedan

- Si Spotify está cerrado, no hay volumen que leer: la nota espera a que vuelva a aparecer.
- Si el equipo se apaga en el instante entre devolver el volumen y borrar la nota, el siguiente arranque la encuentra. Si entretanto lo has bajado tú, te lo subirá al valor apuntado, una sola vez.

## LMB y VISE, revisados de nuevo

| | Estado el 26 de diciembre de 2026 | Efecto |
|---|---|---|
| LMB | 0.9.1 sigue siendo la última. Sin cambios desde 0.6.0 | Ninguno |
| LMB #1051 | **Abierta**, sin revisiones ni comentarios, fuera de cualquier versión. Falta que su autor la pruebe en el juego | VISE debe seguir junto a `larp.exe` |
| VISE | 1.0.1 sigue siendo la última | Ninguno |
| VISE #535 | Corregido en su rama principal (`3e0f6ac`), **sin publicar** | "Icono en el móvil" sigue en "No disponible" con LMB 0.9.1; volverá solo cuando VISE lo publique |
| SDK de VISE | Las cabeceras principales son idénticas y las 44 nativas coinciden. En la del móvil solo cambian comentarios sobre botones que no usamos | Ninguno |

No he encontrado motivo para cambiar la integración.

## Lo que no cambia

- **API pública:** `vice_music_api.h` y `API.md` son idénticos a los de 0.6.0. Un mod hecho para 0.6.0 sirve sin recompilar.
- **LMB independiente:** el instalador solo cambia de número de versión, y sus 59 pruebas pasan, con y sin Moonshot.
- **DLSS Ray Reconstruction y XeSS Frame Generation 2x:** ningún cambio en ventana, dibujo, audio ni llamadas al juego. La convivencia real sigue sin comprobar; los pasos están en `PRUEBAS.md`.
