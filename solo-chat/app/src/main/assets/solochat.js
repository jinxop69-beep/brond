(function () {
  if (window.__soloChat) return;
  window.__soloChat = true;

  var ALLOWED = /^\/(direct|accounts|challenge|two_factor|auth_platform|consent|oauth)(\/|$)/;
  var INBOX = '/direct/inbox/';

  // 1) Ocultar los botones de Inicio, Explorar, Reels, Stories, Crear y Threads.
  var css = [
    'a[href="/"], a[href^="/reels"], a[href^="/explore"], a[href^="/stories"],',
    'a[href^="/create"], a[href*="threads.net"], a[href*="threads.com"] { display: none !important; }',
    // Pantalla grande (Fold abierto, tablet): barra lateral con Buscar, Notificaciones y Crear.
    ':is(a, [role="link"]):not(:has(input)):has(svg[aria-label="Buscar"], svg[aria-label="Search"],',
    '  svg[aria-label="Notificaciones"], svg[aria-label="Notifications"],',
    '  svg[aria-label="Nueva publicación"], svg[aria-label="New post"], svg[aria-label="Crear"], svg[aria-label="Create"],',
    '  svg[aria-label="Reels"], svg[aria-label="Explorar"], svg[aria-label="Explore"], svg[aria-label="Inicio"], svg[aria-label="Home"],',
    '  svg[aria-label="Threads"]) { display: none !important; }',
    // Reels y publicaciones que te mandan por chat: se tapan (y no se pueden abrir).
    'a[href*="/reel/"], a[href*="/reels/"], a[href*="/p/"] { position: relative !important; }',
    'a[href*="/reel/"]::after, a[href*="/reels/"]::after, a[href*="/p/"]::after {',
    '  content: "🚫 Oculto (solo chat)"; position: absolute; inset: 0; z-index: 9;',
    '  display: flex; align-items: center; justify-content: center; text-align: center;',
    '  background: #222; color: #ddd; font: 600 13px system-ui, sans-serif; border-radius: 12px; }'
  ].join('\n');

  function addStyle() {
    if (document.getElementById('solochat-style')) return;
    var s = document.createElement('style');
    s.id = 'solochat-style';
    s.textContent = css;
    (document.head || document.documentElement).appendChild(s);
  }

  function blocked(path) {
    return path !== '/' && !ALLOWED.test(path);
  }

  function goInbox(showMsg) {
    if (showMsg && window.SoloChat) window.SoloChat.blocked();
    location.replace(INBOX);
  }

  function check() {
    if (location.pathname === '/') return goInbox(false);
    if (blocked(location.pathname)) goInbox(true);
  }

  // 2) Vigilar la navegación interna de la web (Instagram cambia de página sin recargar).
  ['pushState', 'replaceState'].forEach(function (name) {
    var orig = history[name];
    history[name] = function (state, title, url) {
      if (url) {
        try {
          var p = new URL(url, location.href);
          if (p.host === location.host && p.pathname !== '/' && blocked(p.pathname)) {
            if (window.SoloChat) window.SoloChat.blocked();
            return;
          }
        } catch (e) {}
      }
      var r = orig.apply(this, arguments);
      check();
      return r;
    };
  });
  window.addEventListener('popstate', check);

  // 3) Cortar los toques en enlaces prohibidos antes de que lleguen a la web.
  document.addEventListener('click', function (e) {
    var a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
    if (!a) return;
    try {
      var p = new URL(a.getAttribute('href'), location.href);
      if (p.host === location.host && blocked(p.pathname)) {
        e.preventDefault();
        e.stopImmediatePropagation();
        if (window.SoloChat) window.SoloChat.blocked();
      }
    } catch (err) {}
  }, true);

  // 4) Silenciar vídeos que estén dentro de un reel compartido.
  function muteReels() {
    var vids = document.querySelectorAll('a[href*="/reel/"] video, a[href*="/reels/"] video');
    for (var i = 0; i < vids.length; i++) { vids[i].muted = true; vids[i].pause(); }
  }

  // 5) Quitar la barra de navegación de abajo entera (iconos y foto de perfil).
  //    Se busca subiendo desde los enlaces de navegación hasta el bloque fijado abajo de la pantalla;
  //    la caja de escribir mensajes no tiene esos enlaces, así que no se toca.
  var NAV = 'a[href="/"], a[href^="/reels"], a[href^="/explore"], a[href^="/direct/inbox"], a[href^="/create"]';
  function hideBottomBar() {
    var links = document.querySelectorAll(NAV);
    for (var i = 0; i < links.length; i++) {
      var el = links[i].parentElement;
      for (var depth = 0; el && el !== document.body && depth < 12; depth++, el = el.parentElement) {
        if (el.dataset.solochatHidden) break;
        var pos = getComputedStyle(el).position;
        if (pos !== 'fixed' && pos !== 'sticky') continue;
        var r = el.getBoundingClientRect();
        if (r.bottom >= innerHeight - 4 && r.top > innerHeight * 0.6 && r.width > innerWidth * 0.6) {
          el.dataset.solochatHidden = '1';
          el.style.setProperty('display', 'none', 'important');
        }
        break;
      }
    }
  }
  var pending = false;
  function tidy() {
    if (pending) return;
    pending = true;
    requestAnimationFrame(function () { pending = false; addStyle(); muteReels(); hideBottomBar(); });
  }

  addStyle();
  check();
  hideBottomBar();
  window.addEventListener('resize', tidy);
  new MutationObserver(tidy)
    .observe(document.documentElement, { childList: true, subtree: true });
  setInterval(check, 1000);
})();
