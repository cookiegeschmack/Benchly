// Dialog „Ergebnisse importieren“: Geräte auflisten, auswählen, übernehmen.
(function (g) {
  'use strict';
  const { $, $$, esc, n, ram, date, ask } = g.UI, I = g.Import, call = g.Bridge.call, many = (k, one, more) => `${n(k)} ${k === 1 ? one : more}`;
  const points = r => { const s = r.score, c = Object.values(s.components); return s.total ? `${n(s.total)} Punkte` : c.length === 1 ? `${n(c[0])} Punkte` : ''; };
  const spec = m => [m.name && m.modelName, m.cpu, ram(m.ram) + ' Arbeitsspeicher', g.Analysis.gpu(m), m.os].filter(Boolean).join(', ');

  /** Fragt Quellen ab und übernimmt die Auswahl. → {ids, devices} der importierten Ergebnisse oder null */
  g.importResults = async function (own) {
    let found = await call('importScan');
    while (true) {
      if (found.cancelled) return null;
      const names = found.sources.map(s => `„${s.name}“`).join(', '), existing = await call('listResults');
      if (!found.sources.length) {
        const names = found.denied.map(x => `„${x}“`).join(', '), denied = found.denied.length && (g.Bridge.boot.machine || {}).platform === 'win' ? `Windows kann ${names} nicht lesen. Prüfe, ob das Laufwerk entsperrt und in Ordnung ist, oder stecke es neu an.` : found.denied.length ? `macOS hat den Zugriff auf ${names} nicht erlaubt. Schalte ihn unter Systemeinstellungen → Datenschutz & Sicherheit → Dateien & Ordner für Benchly ein.` : 'Stecke den USB-Stick an, auf dem Benchly Ergebnisse gespeichert hat, oder wähle den Ordner selbst aus.';
        const a = await ask('Keine Ergebnisse gefunden', denied, [{ value: 'folder', label: 'Ordner wählen …' }, { value: 'again', label: 'Erneut suchen', kind: 'primary' }]);
        if (!a) return null; found = await call(a === 'folder' ? 'importChoose' : 'importScan'); continue;
      }
      const sp = I.split(found.sources.flatMap(s => s.results.map(r => r)), existing, own), broken = sp.broken + found.sources.reduce((s, x) => s + x.broken, 0), fresh = sp.devices.filter(d => d.fresh.length), done = sp.devices.filter(d => !d.fresh.length);
      const title = sp.fresh ? many(sp.fresh, 'neues Ergebnis gefunden', 'neue Ergebnisse gefunden') : sp.known ? 'Alles schon vorhanden' : 'Keine lesbaren Ergebnisse';
      const text = sp.fresh ? `Von ${names}. Wähle aus, was du übernehmen willst.` : sp.known ? `${many(sp.known, 'Ergebnis', 'Ergebnisse')} auf ${names} ${sp.known === 1 ? 'ist' : 'sind'} bereits in deiner Liste. Es wird nichts doppelt angelegt.` : `Die Dateien auf ${names} sind beschädigt oder unvollständig.`;
      const html = `${fresh.length ? `<div class="picks devs">${fresh.map((d, i) => `<details><summary><input type="checkbox" data-d="${i}" checked aria-label="${esc(d.name)} auswählen"><span class="t"><b>${esc(d.name)}</b>${d.own ? ' <span class="muted">dieser Rechner</span>' : ''}<small>${esc(spec(d.machine))}</small></span><span class="r"><b>${n(d.fresh.length)} neu</b>${d.known ? `<small>${n(d.known)} schon vorhanden</small>` : ''}</span></summary>${d.fresh.map((r, j) => `<label class="pick"><input type="checkbox" data-r="${i}:${j}" checked><span>${date(r.date)}, ${esc(r.title)}</span><span class="r num">${points(r)}</span></label>`).join('')}</details>`).join('')}</div>` : ''}
        ${done.length && fresh.length ? `<p class="note">Schon vollständig vorhanden: ${done.map(d => `${esc(d.name)} (${n(d.known)})`).join(', ')}</p>` : ''}${broken ? `<p class="note">${many(broken, 'Datei wurde', 'Dateien wurden')} übersprungen, weil sie beschädigt oder unvollständig ${broken === 1 ? 'ist' : 'sind'}.</p>` : ''}`;
      const boxes = i => $$(`#dialog [data-r^="${i}:"]`), chosen = () => $$('#dialog [data-r]').filter(b => b.checked).map(b => { const [i, j] = b.dataset.r.split(':'); return { d: fresh[i], r: fresh[i].fresh[j] }; });
      const ready = () => {
        if (!fresh.length) return; const go = $('#dialog [data-v=import]');
        const sync = () => { fresh.forEach((_, i) => { const b = boxes(i), k = b.filter(x => x.checked).length, a = $(`#dialog [data-d="${i}"]`); a.checked = k === b.length; a.indeterminate = k > 0 && k < b.length; }); const k = chosen().length; go.disabled = !k; go.textContent = k ? `${n(k)} importieren` : 'Nichts ausgewählt'; };
        $('#d-extra').onchange = e => { if (e.target.dataset.d) boxes(e.target.dataset.d).forEach(b => { b.checked = e.target.checked; }); sync(); }; sync();
      };
      const a = await ask(title, text, [{ value: 'folder', label: 'Anderer Ordner …' }].concat(fresh.length ? [{ value: 'import', label: '', kind: 'primary' }] : []), { html, ready, cancel: fresh.length ? '' : 'Schließen' });
      if (a === 'folder') { const f = await call('importChoose'); if (!f.cancelled) found = f; continue; }
      if (a !== 'import') return null;
      const used = new Set(existing.map(r => r.id)), pick = chosen(), ids = [], at = new Date().toISOString();
      for (const { r } of pick) { const id = I.freeId(r.id, used); used.add(id); const o = Object.assign({}, r, { id, imported: { at, from: found.sources.map(s => s.name).join(', ') } }); delete o.known; await call('saveResult', { id, data: o }); ids.push(id); }
      const skipped = sp.known + sp.fresh - ids.length; g.UpdateFeature.toast(`${many(ids.length, 'Ergebnis', 'Ergebnisse')} importiert ✓${skipped ? `, ${n(skipped)} übersprungen` : ''}`);
      return { ids, devices: [...new Set(pick.map(p => p.d.key))] };
    }
  };
})(window);
