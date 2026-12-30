// Kleine Helfer für die Oberfläche: Formatierung, Dialog, Tooltip, Diagramme.
(function (g) {
  'use strict';
  const $ = (s, r = document) => r.querySelector(s), $$ = (s, r = document) => [...r.querySelectorAll(s)];
  const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const n = (x, d = 0) => Number(x || 0).toLocaleString('de-DE', { minimumFractionDigits: d, maximumFractionDigits: d });
  const val = x => n(x, x < 10 ? 2 : x < 100 ? 1 : 0), pct = x => n(x * 100, x > 0 && x < .1 ? 1 : 0) + ' %';
  const bytes = b => { b = Number(b || 0); const u = ['B', 'KB', 'MB', 'GB', 'TB']; let i = 0; while (b >= 1000 && i < 4) { b /= 1000; i++; } return n(b, i > 2 && b < 100 ? 1 : 0).replace(/,0$/, '') + ' ' + u[i]; };
  const ram = b => bytes(b * 1e9 / 1073741824);                 // Arbeitsspeicher wird in 1024er-Schritten angegeben (24 GB, nicht 25,8 GB)
  const time = s => (s < 60 ? `${Math.max(1, Math.round(s))} s` : `${Math.floor(s / 60)} min ${Math.round(s % 60)} s`);
  const date = d => new Date(d).toLocaleString('de-DE', { day: '2-digit', month: '2-digit', year: 'numeric', hour: '2-digit', minute: '2-digit' });
  const icon = (id, cls = 'ico') => `<svg class="${cls}" aria-hidden="true"><use href="#i-${id}"/></svg>`;
  const color = c => getComputedStyle(document.documentElement).getPropertyValue('--' + c).trim();

  /** Rückfrage. → Promise mit dem Wert des gedrückten Knopfs oder null */
  function ask(title, text, actions, extra = {}) {   // extra: {html, ready} für eigene Inhalte zwischen Text und Knöpfen
    return new Promise(done => {
      const d = $('#dialog'), before = document.activeElement; $('#d-title').textContent = title; $('#d-text').textContent = text; $('#d-extra').innerHTML = extra.html || ''; $('#d-extra').onchange = null; $('.box', d).classList.toggle('wide', !!extra.html);
      $('#d-actions').innerHTML = `<button class="btn quiet" data-close>${esc(extra.cancel || 'Abbrechen')}</button>` + actions.map(a => `<button class="btn ${a.kind || ''}" data-v="${esc(a.value)}">${esc(a.label)}</button>`).join('');
      const end = v => { d.hidden = true; d.onclick = null; document.removeEventListener('keydown', key, true); if (before && before.focus) before.focus(); done(v); };
      const key = e => { if (e.key === 'Escape') { e.stopPropagation(); end(null); } };
      d.onclick = e => { const b = e.target.closest('[data-v]'); if (b) end(b.dataset.v); else if (e.target.closest('[data-close]')) end(null); };
      document.addEventListener('keydown', key, true); d.hidden = false; if (extra.ready) extra.ready(); $('#d-actions button').focus();
    });
  }

  const tip = $('#tip');
  function showTip(e, text) { tip.textContent = text; tip.hidden = false; const r = tip.getBoundingClientRect(); tip.style.left = Math.min(innerWidth - r.width - 8, e.clientX + 14) + 'px'; tip.style.top = (e.clientY + 18 + r.height > innerHeight ? e.clientY - r.height - 10 : e.clientY + 18) + 'px'; }
  document.addEventListener('pointermove', e => { const el = e.target.closest && e.target.closest('[data-tip]'); if (el) showTip(e, el.dataset.tip); else if (!(e.target.classList && e.target.classList.contains('spark'))) tip.hidden = true; });

  /** Linie mit zarter Fläche, Nulllinie unten. opts: {color, fmt, top: fester Höchstwert} */
  function line(cv, data, opts) {
    const k = devicePixelRatio || 1, w = cv.clientWidth, h = cv.clientHeight; if (!w || !h) return;
    if (cv.width !== Math.round(w * k)) { cv.width = Math.round(w * k); cv.height = Math.round(h * k); }
    const c = cv.getContext('2d'), max = opts.top ? opts.top * 1.04 : Math.max(...data, 1e-9) * 1.12, X = i => 2 + (w - 6) * (data.length > 1 ? i / (data.length - 1) : 1), Y = v => h - 1 - (h - 6) * v / max;
    c.setTransform(k, 0, 0, k, 0, 0); c.clearRect(0, 0, w, h); c.strokeStyle = color('line-2'); c.lineWidth = 1; c.beginPath(); c.moveTo(0, h - .5); c.lineTo(w, h - .5); c.stroke();
    if (data.length < 2) return;
    c.beginPath(); data.forEach((v, i) => (i ? c.lineTo(X(i), Y(v)) : c.moveTo(X(i), Y(v)))); c.strokeStyle = opts.color; c.lineWidth = 2; c.lineJoin = c.lineCap = 'round'; c.stroke();
    c.lineTo(X(data.length - 1), h - 1); c.lineTo(X(0), h - 1); c.closePath(); c.globalAlpha = .1; c.fillStyle = opts.color; c.fill(); c.globalAlpha = 1;
    if (opts.fmt && !cv.onpointermove) cv.onpointermove = e => { const r = cv.getBoundingClientRect(), i = Math.max(0, Math.min(data.length - 1, Math.round((e.clientX - r.left - 2) / (r.width - 6) * (data.length - 1)))); showTip(e, opts.fmt(data[i], i, data.length)); };
  }
  g.UI = { $, $$, esc, n, val, pct, bytes, ram, time, date, icon, color, ask, line };
})(window);
