// Rückfrage vor jedem Test: andere Programme schließen? Freiwillig, die Auswahl trifft der Nutzer.
(function (g) {
  'use strict';
  const { $, $$, esc, n, ask } = g.UI, call = g.Bridge.call, label = k => (k === 1 ? '1 Programm' : `${n(k)} Programme`);

  /** → true = Test starten, false = abgebrochen */
  g.beforeTest = async function () {
    let apps = []; try { apps = await call('openApps'); } catch (_) { return true; }
    if (!apps.length) return true;
    const keep = a => /vpn/i.test(a.name);      // VPN bleibt standardmäßig an: Schließen würde die geschützte Verbindung trennen
    const html = `<label class="pick all"><input type="checkbox" id="pick-all" checked><b>Alle auswählen</b><span class="muted small num" id="pick-count"></span></label><div class="picks">${apps.map((a, i) => `<label class="pick"><input type="checkbox" data-i="${i}" ${keep(a) ? '' : 'checked'}><span class="noicon"></span><span>${esc(a.name)}${keep(a) ? ' <span class="muted small">bleibt an, sonst trennt sich die Verbindung</span>' : ''}</span></label>`).join('')}</div>`;
    const boxes = () => $$('#dialog .picks input'), chosen = () => boxes().filter(b => b.checked).map(b => apps[+b.dataset.i]);
    const ready = () => {
      const go = $('#dialog [data-v=close]'), all = $('#pick-all');
      const sync = () => { const k = chosen().length; go.disabled = !k; $('#pick-count').textContent = `${k} von ${apps.length} ausgewählt`; all.checked = k === apps.length; all.indeterminate = k > 0 && k < apps.length; };
      $('#d-extra').onchange = e => { if (e.target === all) boxes().forEach(b => { b.checked = all.checked; }); sync(); }; sync();
      apps.forEach(async (a, i) => { const s = a.path && await call('icon', { path: a.path }), el = $$('#dialog .picks .pick')[i]; if (s && el) { const p = $('.noicon', el); if (p) p.outerHTML = `<img src="${s}" alt="">`; } });
    };
    const v = await ask('Andere Programme vorher schließen?', 'Offene Programme können das Ergebnis verschlechtern. Du musst aber nichts schließen. Programme mit ungesicherten Änderungen fragen vorher nach.', [{ value: 'start', label: 'Ohne Schließen starten' }, { value: 'close', label: 'Schließen und starten', kind: 'primary' }], { html, ready });
    if (v !== 'close') return v === 'start';
    let todo = chosen();
    while (todo.length) {
      g.UpdateFeature.toast('Programme werden geschlossen …');
      const left = (await call('closeApps', { apps: todo })).remaining; if (!left.length) break;
      const w = await ask(left.length === 1 ? `„${left[0]}“ ist noch offen` : `${label(left.length)} sind noch offen`, `${left.length > 1 ? left.join(', ') + '\n\n' : ''}Vielleicht wartet dort eine Frage, ob du etwas sichern willst. Schau kurz nach, oder starte den Test trotzdem.`, [{ value: 'again', label: 'Erneut versuchen' }, { value: 'start', label: 'Trotzdem starten', kind: 'primary' }]);
      if (w === 'start') break; if (w !== 'again') return false;
      const open = await call('openApps'); todo = todo.filter(a => open.some(o => o.pid === a.pid && o.path === a.path));
    }
    return true;
  };
})(window);
