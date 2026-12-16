# 💬 Solo Chat — Instagram solo para mensajes

App de Android que abre Instagram **directamente en los mensajes** y no deja ir a nada más:
ni Reels, ni Explorar, ni Inicio, ni Stories, ni perfiles.

## Qué hace
- Se abre siempre en la bandeja de mensajes (`/direct/inbox/`).
- Oculta los botones de Inicio, Explorar, Reels, Stories y Crear, y la barra de iconos de abajo entera.
- Si tocas algo que no es chat (un reel, una publicación, un perfil), **no se abre** y sale el aviso
  “Bloqueado: aquí solo hay chat”.
- Los reels y publicaciones que te manden por chat aparecen tapados (“🚫 Oculto”) y silenciados.
- Puedes escribir, mandar fotos, notas de voz (pide el micrófono la primera vez) y ver tus conversaciones.
- Los enlaces de fuera (webs) se abren en el navegador.
- Plegables (Galaxy Fold) y tablets: al abrir el móvil se adapta sin reiniciarse, ocupa toda la pantalla
  y muestra la lista de chats y la conversación una al lado de la otra (también sin Buscar ni Notificaciones).

## Instalar
1. Descarga `dist/solo-chat.apk` en el móvil (desde GitHub, Drive, Telegram…).
2. Ábrelo. Android pedirá permitir **instalar apps desconocidas** para esa app: actívalo.
3. Pulsa **Instalar** (si Play Protect avisa: *Instalar de todos modos*).
4. Abre **Solo Chat** e inicia sesión en Instagram una vez.

**Para que funcione de verdad**: desinstala (o esconde/limita con *Bienestar digital*) la app
oficial de Instagram. Si no, la tentación sigue a un toque.

## Límites
- No hay notificaciones de mensajes nuevos (es la web de Instagram dentro de una app).
- No hay videollamadas.
- Si Instagram cambia su web, puede que algún botón vuelva a verse; aun así, abrir Reels/Explorar
  sigue bloqueado porque se comprueba cada dirección.

## Recompilar
Requisitos: JDK 17+ y Android SDK (platform 35).

```bash
cd solo-chat
echo "sdk.dir=/ruta/a/android-sdk" > local.properties
./gradlew testReleaseUnitTest assembleRelease
cp app/build/outputs/apk/release/app-release.apk dist/solo-chat.apk
```
La firma usa `keystore/` (no se sube a git).
