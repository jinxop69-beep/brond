# Cambios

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
