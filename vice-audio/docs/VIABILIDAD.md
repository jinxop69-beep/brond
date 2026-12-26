# Viabilidad técnica

Revisado el 26 de diciembre de 2026 leyendo código y documentación. "Según su documentación" significa que no se ha comprobado en el juego.

## Proyectos analizados

| Proyecto | Arquitectura | Licencia | Uso en Vice Audio |
|---|---|---|---|
| [VISE](https://github.com/letilav0/VISE) 1.0.1 (`7dfdc11`) | Cargador y SDK con ABI C estable y nativas por hash | MIT | **SDK elegido.** Se incluyen sus cabeceras |
| [ViceHook](https://github.com/0x000NULL/vicehook) | Script hook y cargador `.asi`. Su reproducción de audio va por Windows, no por el mezclador del juego | MIT | Alternativa futura mediante otro adaptador. Sin código copiado |
| [AuxVI](https://github.com/MenfaMAN/auxvi) | Complemento en Rust que lleva Spotify al mezclador de radio | AGPL-3.0 | Solo referencia. Su enfoque con Spotify queda fuera de los requisitos |
| [Custom Radio (VODKA)](https://github.com/JaredWogan/GTA-6-Custom-Radio-Station-VODKA) | Complemento de VISE con hooks MinHook en la rueda y el audio | Sin licencia general; GPL-3.0 en una parte | Solo referencia |
| [larp-more-better](https://github.com/larp-more-better/larp-more-better) | El port LMB | GPL-3.0 | Interoperabilidad: se siguen sus protocolos, sin copiar código |

## Por qué VISE

- ABI versionada que solo crece, y documentación de las nativas que hacen falta.
- Vice Audio no lee memoria del juego, no usa direcciones y no instala hooks. Solo llama a funciones de la ABI.
- Los hashes proceden de `vise_natives.hpp` y corresponden a 1.0.2.1. Por eso el mod se niega a arrancar con otra versión.

## Versiones comprobadas

VISE 1.0.1 (`7dfdc11`), LMB 0.9.0 (`8f4174a`), ViceHook `c6df5f9` y AuxVI 0.8.1 (`a2b58c1`) no habían cambiado desde el primer análisis. Las 29 nativas que usa el mod existen en la tabla de VISE para 1.0.2.1 con el mismo nombre y hash (`tools/check_natives.py`).

## Límites de VISE al descargar

Su documentación prohíbe llamar a nativas desde la carga y la descarga de un complemento, y en 1.0.1 la llamada se rechaza sin llegar al juego. Por eso la radio original se devuelve siempre desde un fotograma. AuxVI, Custom Radio y GTA6 FM se reconocen por el nombre de archivo que publican.

## Ray Reconstruction y Frame Generation

El overlay de VISE engancha la cadena de presentación de DirectX 12, y con él activo Frame Generation puede quedar desactivado. Decisiones:

1. No se registran `register_hud` ni `register_ui`, que son lo que obliga a VISE a activar ese enganche.
2. El menú es una ventana de Windows aparte, dibujada por CPU, sin foco y transparente al ratón. Usa los estilos que LMB reconoce como superposición. Solo existe mientras hay algo que mostrar.
3. Los avisos de canción usan primero el aviso nativo del juego.

El código de LMB permite combinar DLSS con el generador XeSS; que Ray Reconstruction y XeSS FG 2x funcionen a la vez es una **deducción de ese código, no una prueba**. Con ventana superpuesta, Windows puede cambiar el modo de composición mientras el menú está abierto, lo que podría añadir latencia. Hay que medirlo.

## Requisitos y resultado

| Requisito | Resultado |
|---|---|
| Rueda de emisoras | Una emisora original, elegida por el jugador, sirve de interruptor. Solo se lee cuál está sintonizada |
| Emisora con nombre propio en la rueda | No sin coste. La función de VISE sustituye una original hasta reiniciar; el método de ViceRadio escribe en la memoria del juego. Descartados por defecto |
| Detectar misiones | `mission_flag_get` de VISE y la nativa de radio controlada por guion |
| Volumen de radio del juego | **No conseguido.** Sin función documentada; volumen propio |
| Audio dentro del mezclador del juego | No. Exigiría hooks. Se usa WASAPI compartido, así que la reverberación del juego no afecta a la música |
| Puertas, ventanillas y techo | Nativas documentadas; faltan por confirmar los índices de ventanilla |
| Spotify | Controles multimedia de Windows, sin tocar su audio |

## Dependencias

| Componente | Licencia |
|---|---|
| Cabeceras de VISE | MIT |
| miniaudio 0.11.26 | Dominio público o MIT-0 |
| stb_vorbis 1.22, con correcciones propias | Dominio público o MIT |
| C++/WinRT | MIT |
