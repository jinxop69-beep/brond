# Vice Audio 0.5.0 frente a WestPlay y EtsNowPlaying

Hecha el 26 de diciembre de 2026 leyendo su código público y su documentación. No he ejecutado ninguno. No he podido leer sus incidencias de GitHub desde este entorno. No se ha copiado código.

**En una frase:** los dos demuestran que se puede llevar Spotify a un juego sin pedir contraseñas. WestPlay lo hace con un navegador propio donde inicias sesión; EtsNowPlaying, con los controles de Windows y el volumen por aplicación. Vice Audio sigue la segunda vía y le añade la posición en el mundo.

| | Vice Audio 0.5.0 | EtsNowPlaying (`76ca113`) | WestPlay (`30e9de7`) |
|---|---|---|---|
| Juego | GTA VI, modo historia | Euro Truck Simulator 2 y American Truck Simulator | Los mismos |
| Licencia | Propia, con dependencias MIT o de dominio público | MIT | GPL-3 hasta 2.4.1; código cerrado desde 3.0 |
| De dónde sale la música | Aplicación oficial de Spotify | Aplicación oficial de Spotify | Web de Spotify dentro de un navegador propio |
| Iniciar sesión | En Spotify, como siempre | En Spotify | En la web de Spotify, dentro del juego |
| Título, artista, carátula y progreso | Controles multimedia de Windows | Controles multimedia de Windows | La propia web |
| Reproducir, saltar y avanzar | Sí | Sí | Sí |
| Orden aleatorio y repetir | Si Spotify los ofrece a Windows | No lo he visto | En la web |
| Volumen | Por aplicación, en Windows | Por aplicación, en Windows | Propio |
| El sonido sale del vehículo | Distancia, lado, puertas y paredes, solo con volumen | No | Altavoces por camión |
| Devuelve el volumen original | Siempre, también tras un cierre brusco | No lo he visto | No aplica |
| Buscar y elegir playlists | Se abren en la aplicación de Spotify | No | En la web, sin salir del juego |
| Mando | Sí, configurable | Sí | Sí |

## Qué he aprendido de cada uno

**EtsNowPlaying** confirma la vía elegida: los controles multimedia y el volumen por aplicación son funciones públicas de Windows, sin claves ni cuenta.

**WestPlay** ofrece algo que Vice Audio no tiene: elegir la música sin salir del juego. No lo he seguido por tres motivos:

1. Las condiciones de Spotify para widgets piden aprobación por escrito para incorporar su contenido a funciones de un juego.
2. Un navegador completo dentro del juego consume memoria y tarjeta gráfica, justo lo que hay que ahorrar con Ray Reconstruction y Frame Generation.
3. Desde la versión 3.0 su código es cerrado. Que exista no demuestra que Spotify lo haya autorizado.

Los motivos completos sobre Spotify están en `VIABILIDAD.md`.
