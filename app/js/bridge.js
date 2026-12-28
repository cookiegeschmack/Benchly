// Verbindung zur nativen Hülle (macOS: WKWebView, Windows später: WebView2). Ohne Hülle springt demo.js mit simulierten Werten ein.
(function (g) {
  'use strict';
  const handler = g.webkit && g.webkit.messageHandlers && g.webkit.messageHandlers.benchly;
  const subs = {}, demoWindow = !handler && new URLSearchParams(g.location.search).get('fenster') === 'ergebnisse';
  g.Bridge = {
    native: !!handler,
    boot: g.__BENCHLY__ || {},
    solo: g.__BENCHLY_WINDOW__ === 'results' || demoWindow,      // eigenes Fenster „Alle Ergebnisse“
    filter: g.__BENCHLY_FILTER__ || {},
    call(cmd, args = {}) { return handler ? handler.postMessage({ cmd, args }) : g.Demo.call(cmd, args); },
    on(name, fn) { (subs[name] = subs[name] || []).push(fn); },
    emit(name, data) { (subs[name] || []).forEach(f => f(data)); }
  };

  // Einstellungen liegen in einer Datei neben den Ergebnissen, nicht im Browser-Speicher (wichtig für den USB-Stick).
  const data = Object.assign({}, g.Bridge.boot.settings || {});
  let timer = null;
  const flush = () => { clearTimeout(timer); timer = null; return g.Bridge.call('saveSettings', { data }).catch(() => {}); };
  g.Store = {
    get: (k, d) => (k in data ? data[k] : d),
    set(k, v) { data[k] = v; if (g.Bridge.solo) return; /* Einstellungen speichert nur das Hauptfenster */ clearTimeout(timer); timer = setTimeout(flush, 400); }
  };
  // Der Updater nutzt localStorage: beim Start zurückspielen, Änderungen mitschreiben.
  try {
    Object.entries(data.web || {}).forEach(([k, v]) => localStorage.setItem(k, v));
    const put = Storage.prototype.setItem;
    Storage.prototype.setItem = function (k, v) { put.call(this, k, v); if (this === localStorage) g.Store.set('web', Object.assign({}, data.web, { [k]: String(v) })); };
  } catch (_) { /* Speicher gesperrt: Updater merkt sich dann nur nichts */ }
  g.addEventListener('pagehide', () => { if (timer) flush(); });
})(window);
