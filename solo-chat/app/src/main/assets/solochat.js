(function () {
  if (window.__soloChat) return;
  window.__soloChat = true;

  var ALLOWED = /^\/(direct|accounts|challenge|two_factor|auth_platform|consent|oauth)(\/|$)/;
  var INBOX = '/direct/inbox/';

  // 1) Ocultar los botones de Inicio, Explorar, Reels, Stories, Crear y Threads.
  var css = [
    'a[href="/"], a[href^="/reels"], a[href^="/explore"], a[href^="/stories"],',
    'a[href^="/create"], a[href*="threads.net"], a[href*="threads.com"] { display: none !important; }',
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

  addStyle();
  check();
  new MutationObserver(function () { addStyle(); muteReels(); })
    .observe(document.documentElement, { childList: true, subtree: true });
  setInterval(check, 1000);
})();
