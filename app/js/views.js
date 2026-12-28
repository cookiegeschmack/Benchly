// Die fünf Bereiche der App
(function (g) {
  'use strict';
  const { $, $$, esc, n, val, pct, bytes, ram, time, date, icon, color, ask, line } = g.UI, B = g.Bench, A = g.Analysis, boot = g.Bridge.boot, call = g.Bridge.call, V = {}; g.Views = V;
  const machine = boot.machine || g.Demo.info, comps = Object.keys(B.COMPONENTS), toast = t => g.UpdateFeature.toast(t);

  // ───────── Benchmark ─────────
  let volumes = [], stressResult = null;
  const sel = new Set(g.Store.get('tests', B.TESTS.map(t => t.id)).filter(id => B.byId[id]));
  const opt = k => g.Store.get(k, { length: 1, cores: 'both', stressTest: 'gpu_hall', stressMin: 5 }[k]);
  const seg = (key, items) => `<div class="seg" data-seg="${key}">${items.map(([v, l]) => `<button data-v="${v}" class="${String(opt(key)) === String(v) ? 'on' : ''}">${l}</button>`).join('')}</div>`;
  // Voreinstellung ist immer das Laufwerk dieses Rechners, auch vom USB-Stick gestartet. Eine andere Wahl gilt nur bis zum Beenden und nur für Einzeltests.
  let target = '/';
  const internal = () => volumes.find(v => v.isSystem) || volumes[0] || { path: '/', name: 'Laufwerk' }, drive = () => volumes.find(v => v.path === target) || internal(), fileMB = d => (d.external ? 256 : 1024);
  const LENGTH_NOTE = { 0.5: 'Kurz gibt einen schnellen Überblick, die Werte schwanken etwas mehr.', 1: 'Standard passt für die meisten Fälle.', 2.5: 'Gründlich nutzt dieselben Tests, misst aber länger. Das ist genauer, und Wärmeprobleme fallen eher auf.' };
  const cores = machine.perfCores ? `${machine.perfCores} schnelle + ${machine.effCores} sparsame Kerne` : `${machine.threads} Kerne`;

  V.bench = async () => {
    if (!volumes.length) volumes = (await call('volumes')).filter(v => !v.readOnly);
    const el = $('#v-bench'), d = drive(), sub = { gpu: machine.gpu, cpu: `${machine.cpu}, ${cores}`, ram: ram(machine.ram), disk: d.model || d.name }, all = B.plan({ tests: B.TESTS.map(t => t.id), cores: 'both', length: opt('length') }), own = B.plan({ tests: sel, cores: opt('cores'), length: opt('length') });
    el.innerHTML = `
      <div class="hero"><div><h1>Wie schnell ist dieser Rechner?</h1><p>Der Gesamttest prüft Grafik, Prozessor, Arbeitsspeicher und Laufwerk nacheinander. Am Ende siehst du Punkte, Schwachstellen und Tipps.</p></div>
        <div class="side"><button class="btn primary big" data-run="all">Gesamttest starten</button><p>dauert etwa ${time(B.duration(all) + 3)}</p></div></div>
      <div class="head"><div><h2>Einzelne Tests</h2></div><button class="btn" data-run="own" ${own.length ? '' : 'disabled'}>${own.length ? `Auswahl starten, etwa ${time(B.duration(own) + 3)}` : 'Nichts ausgewählt'}</button></div>
      <div class="opts"><div class="f">Dauer${seg('length', [[.5, 'Kurz'], [1, 'Standard'], [2.5, 'Gründlich']])}</div><div class="f">Prozessortest auf${seg('cores', [['both', 'beidem'], ['all', 'allen Kernen'], ['one', 'einem Kern']])}</div>
        <label>Laufwerkstest auf<select id="vol">${volumes.map(v => `<option value="${esc(v.path)}" ${v.path === d.path ? 'selected' : ''}>${esc(v.name)} (${v.isSystem ? 'dieser Rechner' : v.isUSB ? 'USB-Stick' : v.external ? 'extern' : 'intern'}, ${bytes(v.free)} frei)</option>`).join('')}</select></label></div>
      <p class="hint">${icon('info')}<span>${LENGTH_NOTE[opt('length')] || ''} Eine längere Dauer bringt keine Extrapunkte, denn Benchly misst die Leistung pro Sekunde.</span></p>
      <div class="comps">${comps.map(c => `<div class="panel comp c-${c}"><header>${icon(c)}<div class="t"><h3>${B.COMPONENTS[c].name}</h3><p title="${esc(sub[c])}">${esc(sub[c])}</p></div><button class="btn" data-run="${c}">Nur ${B.COMPONENTS[c].name} testen</button></header>
        <ul>${B.TESTS.filter(t => t.comp === c).map(t => `<li><label><input type="checkbox" data-test="${t.id}" ${sel.has(t.id) ? 'checked' : ''}><span>${t.name}<small>${t.desc}</small></span></label></li>`).join('')}</ul></div>`).join('')}</div>
      <p class="muted small" style="margin-top:12px">Der Laufwerkstest schreibt rund ${bytes(fileMB(d) * 1048576 + 67e6)} auf „${esc(d.name)}“ und löscht die Testdatei danach wieder.</p>
      <div class="gap panel pad"><div class="head" style="margin-bottom:14px"><div><h2>Dauertest</h2><p>Zeigt, ob der Rechner unter langer Last langsamer wird, zum Beispiel durch Hitze.</p></div><button class="btn" id="stress">Dauertest starten</button></div>
        <div class="opts" style="margin:0"><div class="f">Belastet wird${seg('stressTest', [['gpu_hall', 'Grafik'], ['cpu_raytrace', 'Prozessor']])}</div><div class="f">Dauer${seg('stressMin', [[2, '2 min'], [5, '5 min'], [10, '10 min']])}</div></div>${stressHTML()}</div>`;
    const cv = $('#stress-line'); if (cv) line(cv, stressResult.stability.parts, { color: color(B.byId[stressResult.id].comp), fmt: (v, i, m) => `Durchlauf ${i + 1} von ${m}: ${val(v)} ${stressResult.unit}` });
  };
  function stressHTML() {
    const r = stressResult; if (!r) return ''; if (!r.stability) return `<p class="gap">Der Dauertest konnte nicht ausgewertet werden. ${esc(r.error || '')}</p>`;
    const s = r.stability.value, ok = s >= .97; return `<div style="margin-top:20px" class="stack"><div class="row s-${ok ? 'good' : 'warning'}"><svg class="ico" style="fill:var(--s)"><use href="#i-${ok ? 'good' : 'warning'}"/></svg><b>${n(s * 100, 1)} % stabil.</b><span class="muted">${ok ? 'Bestanden: Die Leistung bleibt gleichmäßig.' : `Unter 97 %: Im schwächsten Durchlauf fehlten ${n((1 - s) * 100, 1)} %. Meist ist Wärme die Ursache.`}</span></div><canvas id="stress-line" style="width:100%;height:80px;display:block"></canvas></div>`;
  }
  $('#v-bench').addEventListener('click', async e => {
    const s = e.target.closest('[data-seg] button'); if (s) { const v = s.dataset.v; g.Store.set(s.parentNode.dataset.seg, isNaN(v) ? v : Number(v)); return V.bench(); }
    if (e.target.id === 'stress') { if (!await g.beforeTest()) return; stressResult = await g.Live.stress(opt('stressTest'), opt('stressMin') * 60 * (g.DEMO_SPEED || 1)); return V.bench(); }
    const b = e.target.closest('[data-run]'); if (!b) return; const k = b.dataset.run, tests = k === 'all' ? B.TESTS.map(t => t.id) : k === 'own' ? [...sel] : B.TESTS.filter(t => t.comp === k).map(t => t.id);
    const d = k === 'all' ? internal() : drive();      // der Gesamttest bewertet immer diesen Rechner
    if (!await g.beforeTest()) return;
    const run = await g.Live.run(B.plan({ tests, cores: k === 'all' ? 'both' : opt('cores'), length: opt('length') }), { title: k === 'all' ? 'Gesamttest' : k === 'own' ? 'Eigene Auswahl' : B.COMPONENTS[k].name, volume: d.path, drive: d, fileMB: fileMB(d) });
    if (run) { current = run; g.App.show('results'); } else toast('Test abgebrochen');
  });
  $('#v-bench').addEventListener('change', e => { if (e.target.dataset.test) { sel[e.target.checked ? 'add' : 'delete'](e.target.dataset.test); g.Store.set('tests', [...sel]); V.bench(); } if (e.target.id === 'vol') { target = e.target.value; V.bench(); } });

  // ───────── Ergebnisse ─────────
  let current = null, history = [], devs = [];
  const NONE = { device: '', title: '', days: '', sort: 'new' }; let F = Object.assign({}, NONE);      // Filter der Liste, gilt bis zum Beenden
  const deviceOf = r => devs.find(d => d.results.some(x => x.id === r.id));
  /** Vergleichen nur auf demselben Rechner und demselben Laufwerk: Auf dem Stick sammeln sich Ergebnisse verschiedener Geräte. */
  const comparable = (a, b) => ['model', 'cpu', 'ram'].every(k => (a.machine || {})[k] === (b.machine || {})[k]) && (!a.machine.device || !b.machine.device || a.machine.device === b.machine.device) && (a.drive || {}).name === (b.drive || {}).name;
  const headline = r => r.score.total || (Object.keys(r.score.components).length === 1 ? Object.values(r.score.components)[0] : null);
  /** Schwinge: vier Federn, Länge = Punkte der Komponente */
  function wing(s) {
    const max = Math.max(11000, ...Object.values(s)), P = (r, a) => [40 + r * Math.cos(a), 236 - r * Math.sin(a)], pt = p => p.map(x => x.toFixed(1)).join(','), R = 226 * B.REFERENCE.points / max, ang = { gpu: 78, cpu: 52, ram: 26, disk: 2 };
    const arc = `<path d="M${pt(P(R, 1.5))} A${R} ${R} 0 0 1 ${pt(P(R, 0))}" fill="none" stroke="#a4abbe" stroke-width="1.5" stroke-dasharray="6 4"/>`;
    return `<svg viewBox="0 0 330 250" role="img" aria-label="Punkte je Komponente">${comps.filter(c => s[c]).map(c => { const a = ang[c] * Math.PI / 180, l = Math.max(44, 226 * s[c] / max), i = P(22, a), t = P(l, a), k = 22 + (l - 22) * .42, up = P(k, a + 5 / k * 1.2), lo = P(k, a - Math.min(.3, 26 / k)); return `<g data-tip="${B.COMPONENTS[c].name}: ${n(s[c])} Punkte"><polygon points="${pt(i)} ${pt(up)} ${pt(t)} ${pt(lo)}" fill="${color(c)}"/><polygon points="${pt(i)} ${pt(t)} ${pt(lo)}" fill="#0b0d13" opacity=".3"/></g>`; }).join('')}${arc}</svg>`;
  }
  const row = i => { const t = B.byId[i.id]; return `<tr><td>${t.name}${t.cores ? ` <span class="muted">${i.single ? 'ein Kern' : 'alle Kerne'}</span>` : ''}</td><td class="r">${i.ok ? `${val(i.value)} ${t.unit}` : `<span class="muted">${esc(i.error || 'Fehler')}</span>`}</td><td class="r muted">${i.low1 ? `${val(i.low1)} FPS` : ''}</td><td class="r">${i.ok ? n(B.testScore(i)) : '–'}</td><td>${i.history && i.history.length > 2 ? `<canvas class="spark" data-h="${i.id}${i.single ? ':1' : ''}"></canvas>` : ''}</td></tr>`; };
  /** Zeile in „Bisherige Tests“: Datum, Test, Gerät mit Ausstattung und Einzelpunkte, damit man vor dem Klicken weiß, was man öffnet */
  function entry(x, on) {
    const d = deviceOf(x) || { name: x.machine.cpu, machine: x.machine }, m = x.machine, when = new Date(x.date), c = x.score.components, total = headline(x);
    const spec = [d.machine.name && d.machine.modelName, d.machine.name && m.cpu, ram(m.ram), m.os, x.drive && x.drive.external && `Laufwerkstest auf „${x.drive.name}“`, x.imported && 'importiert'].filter(Boolean).join(', ');
    return `<button data-id="${esc(x.id)}" class="${on ? 'on' : ''}"><span class="when"><b>${when.toLocaleDateString('de-DE', { day: '2-digit', month: '2-digit', year: 'numeric' })}</b><small>${when.toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit' })} Uhr</small></span>
      <span class="what"><b>${esc(d.name)}</b>${d.own ? ' <span class="muted">dieser Rechner</span>' : ''}<small data-tip="${esc(spec)}">${esc(spec)}</small></span>
      <span class="parts"><span>${esc(x.title)}</span><small>${comps.filter(k => c[k]).map(k => `<span class="c-${k}" data-tip="${B.COMPONENTS[k].name}: ${n(c[k])} Punkte">${icon(k)}${n(c[k])}</span>`).join('')}</small></span>
      <span class="sum">${total ? `<b>${n(total)}</b><small>Punkte</small>` : '<small>ohne Gesamtwertung</small>'}</span></button>`;
  }
  /** Filterleiste und Zeilen zeichnen. Das geöffnete Ergebnis darüber bleibt dabei stehen. */
  function list() {
    const order = ['Gesamttest', ...comps.map(c => B.COMPONENTS[c].name), 'Eigene Auswahl'], rank = t => (order.indexOf(t) + 1 || 99), titles = [...new Set(history.map(x => x.title))].sort((a, b) => rank(a) - rank(b) || a.localeCompare(b, 'de'));
    if (F.title && !titles.includes(F.title)) F.title = '';
    const rows = g.Import.filter(history.map(r => ({ r, device: (deviceOf(r) || {}).key, points: headline(r) })), F), active = F.device || F.title || F.days !== '';
    const pickOne = (k, label, opts) => `<label>${label}<select data-filter="${k}" class="${F[k] !== NONE[k] ? 'changed' : ''}">${opts.map(([v, t]) => `<option value="${esc(v)}" ${String(F[k]) === String(v) ? 'selected' : ''}>${esc(t)}</option>`).join('')}</select></label>`;
    $('#v-results .filters').innerHTML = `<h2>Bisherige Tests <span class="muted num">${active ? `${n(rows.length)} von ${n(history.length)}` : n(history.length)}</span></h2>${active ? '<button class="btn quiet" data-reset>Filter zurücksetzen</button>' : ''}<div>
      ${pickOne('device', 'Gerät', [['', 'Alle Geräte'], ...devs.map(d => [d.key, `${d.name}${d.own ? ', dieser Rechner' : ''} (${n(d.results.length)})`])])}
      ${pickOne('title', 'Test', [['', 'Alle Tests'], ...titles.map(t => [t, `${t} (${n(history.filter(x => x.title === t).length)})`])])}
      ${pickOne('days', 'Zeitraum', [['', 'Alle'], ['0', 'Heute'], ['7', 'Letzte 7 Tage'], ['30', 'Letzte 30 Tage'], ['365', 'Letztes Jahr']])}
      ${pickOne('sort', 'Sortierung', [['new', 'Neueste zuerst'], ['old', 'Älteste zuerst'], ['high', 'Meiste Punkte'], ['low', 'Wenigste Punkte']])}</div>`;
    $('#v-results .history').innerHTML = rows.map(x => entry(x.r, current && x.r.id === current.id)).join('') || '<div class="empty">Kein Test passt zu diesen Filtern.</div>';
  }
  function findings(list) { return `<div class="findings">${list.map((f, i) => `<div class="finding s-${f.level}"><svg aria-label="${{ critical: 'Kritisch', warning: 'Warnung', info: 'Hinweis', good: 'In Ordnung' }[f.level]}"><use href="#i-${f.level}"/></svg><div><h3>${esc(f.title)}</h3><p>${esc(f.text)}</p>${f.advice ? `<p class="a">${esc(f.advice)}</p>` : ''}</div>${f.action ? `<button class="btn" data-f="${i}">${esc(f.action.label)}</button>` : ''}</div>`).join('')}</div>`; }
  function act(f) { const a = f.action; if (a.cmd) call(a.cmd, a.args || {}); else { if (a.app) openKeys.add(a.app); if (a.sort) sort = a.sort; focusKey = a.app || null; g.App.show(a.view || 'processes'); } }

  V.results = async () => {
    history = (await call('listResults')).filter(x => x && x.machine && Array.isArray(x.items)).sort((a, b) => Date.parse(b.date) - Date.parse(a.date)).map(x => Object.assign(x, { score: B.score(x.items) })).map(x => Object.assign(x, { findings: A.benchmark(x, B) }));   // immer nach den aktuellen Regeln bewerten
    const el = $('#v-results'), r = (current && history.find(x => x.id === current.id)) || current || history[0];
    if (!r) { el.innerHTML = `<div class="head"><h1>Ergebnisse</h1></div><div class="panel empty">Noch kein Test gelaufen.<br><button class="btn primary" data-go="bench">Zum Benchmark</button> <button class="btn" id="import">Vom USB-Stick importieren</button></div>`; return; }
    devs = g.Import.devices(history, machine); if (F.device && !devs.some(d => d.key === F.device)) F.device = '';
    const dev = deviceOf(r) || { name: r.machine.cpu, own: true, machine: r.machine }, foreign = !dev.own;
    current = r; const s = r.score, h = headline(r), t = h && B.tier(h), prev = history.find(x => Date.parse(x.date) < Date.parse(r.date) && x.title === r.title && headline(x) && comparable(x, r)), max = Math.max(11500, ...Object.values(s.components)) * 1.02, d = r.data || {}, delta = prev && h ? h / headline(prev) - 1 : null;
    el.innerHTML = `<div class="head"><div><h1>${esc(r.title)}</h1><p>${date(r.date)}, ${esc(dev.name)}${dev.own ? '' : `<br>${esc([dev.machine.name && dev.machine.modelName, r.machine.cpu, ram(r.machine.ram), r.machine.os].filter(Boolean).join(', '))}${r.imported ? `. Importiert am ${date(r.imported.at)}` : ''}`}${r.demo ? '. Demo-Modus: alle Werte sind simuliert.' : ''}</p></div><div class="row"><button class="btn" id="import">Importieren</button><button class="btn" id="copy">Als Text kopieren</button><button class="btn quiet" id="del">Löschen</button></div></div>
      <div class="score"><div>${wing(s.components)}</div><div class="stack">${h ? `<div><div class="n">${n(h)}</div><p>${s.total ? 'Punkte insgesamt' : 'Punkte'}${delta != null ? `, ${delta >= 0 ? '+' : '−'}${n(Math.abs(delta) * 100, 1)} % gegenüber ${date(prev.date)}` : ''}</p><p class="tier">${t.name}</p><p class="muted">${s.total ? t.text : 'Eine Gesamtwertung gibt es, wenn alle Tests gelaufen sind.'}</p></div>` : `<p class="muted">Eine Gesamtwertung gibt es, wenn alle Tests gelaufen sind.</p>`}
        <div class="bars">${comps.filter(c => s.components[c]).map(c => `<div class="bar c-${c}" data-tip="${B.COMPONENTS[c].long}: ${n(s.components[c])} Punkte, ${n(s.components[c] / 100)} % des Referenzrechners"><span class="l">${icon(c)}${B.COMPONENTS[c].name}</span><span class="track" style="--ref:${B.REFERENCE.points / max * 100}%"><i style="width:${s.components[c] / max * 100}%"></i></span><span class="v">${n(s.components[c])}</span></div>`).join('')}</div><p class="refnote">Referenz: ${n(B.REFERENCE.points)} Punkte, ${B.REFERENCE.name}</p></div></div>
      <h2 class="gap" style="margin-bottom:12px">Auffälligkeiten</h2>${findings(foreign ? r.findings.map(f => Object.assign({}, f, { action: null })) : r.findings)}
      <h2 class="gap" style="margin-bottom:8px">Alle Messwerte</h2><table><thead><tr><th>Test</th><th class="r">Durchschnitt</th><th class="r">Langsamste 1 %</th><th class="r">Punkte</th><th class="r">Verlauf</th></tr></thead><tbody>${comps.map(c => { const it = r.items.filter(i => B.byId[i.id].comp === c); return it.length ? `<tr class="group c-${c}"><td colspan="5">${icon(c)}${B.COMPONENTS[c].name}${c === 'disk' && r.drive ? ` <span class="muted" style="font-weight:400">gemessen: ${esc(r.drive.name)}${r.drive.external ? ', nicht dieser Rechner' : ''}</span>` : ''}</td></tr>${it.map(row).join('')}` : ''; }).join('')}</tbody></table>
      ${d.read || d.written ? `<h2 class="gap" style="margin-bottom:12px">Übertragene Datenmenge</h2><div class="panel pad"><dl class="facts" style="margin:0"><div><dt>Laufwerk</dt><dd>${esc((r.drive || {}).name || '')}${(r.drive || {}).isUSB ? ' (USB)' : ''}</dd></div><div><dt>Vom Test gelesen</dt><dd>${bytes(d.read)}</dd></div><div><dt>Vom Test geschrieben</dt><dd>${bytes(d.written)}</dd></div>${d.deviceRead ? `<div><dt>Laufwerk insgesamt im Testzeitraum</dt><dd>${bytes(d.deviceRead)} gelesen, ${bytes(d.deviceWritten)} geschrieben</dd></div>` : ''}${r.stick ? `<div><dt>Benchly-Stick seit Programmstart</dt><dd>${bytes(r.stick.read)} gelesen, ${bytes(r.stick.written)} geschrieben</dd></div>` : ''}</dl></div>` : ''}
      <div class="filters gap"></div><div class="panel history"></div>`;
    list();
    $$('.spark', el).forEach(c => { const [id, one] = c.dataset.h.split(':'), i = r.items.find(x => x.id === id && !!x.single === !!one); line(c, i.history, { color: color(B.byId[id].comp), fmt: v => `${val(v)} ${B.byId[id].unit}` }); });
  };
  function asText(r) { return [`Benchly ${r.version}: ${r.title} vom ${date(r.date)}`, `${r.machine.cpu}, ${ram(r.machine.ram)} RAM, ${r.machine.gpu}, ${r.machine.os}`, r.score.total ? `Gesamt: ${n(r.score.total)} Punkte (${B.tier(r.score.total).name})` : '', ...comps.filter(c => r.score.components[c]).map(c => `${B.COMPONENTS[c].name}: ${n(r.score.components[c])}`), '', ...r.items.filter(i => i.ok).map(i => `${B.COMPONENTS[B.byId[i.id].comp].name} / ${B.byId[i.id].name}${i.single ? ' (ein Kern)' : ''}: ${val(i.value)} ${B.byId[i.id].unit}`)].filter((x, i, a) => x || a[i - 1]).join('\n'); }
  $('#v-results').addEventListener('click', async e => {
    const b = e.target.closest('button'); if (!b) return; if (b.dataset.go) return g.App.show(b.dataset.go); if (b.dataset.reset != null) { F = Object.assign({}, NONE); return list(); } if (b.dataset.f) return act(current.findings[b.dataset.f]);
    if (b.dataset.id) { current = history.find(x => x.id === b.dataset.id); await V.results(); $('main').scrollTop = 0; }
    if (b.id === 'import') { b.disabled = true; b.textContent = 'Suche …'; let jump = false; try { const done = await g.importResults(machine); if (done) { jump = true; F = Object.assign({}, NONE, { device: done.devices.length === 1 ? done.devices[0] : '' }); current = null; history = await call('listResults'); current = history.filter(x => done.ids.includes(x.id)).sort((x, y) => Date.parse(y.date) - Date.parse(x.date))[0] || null; } } catch (err) { toast('Import fehlgeschlagen: ' + (err.message || err)); } await V.results(); if (jump) { const h = $('#v-results .history'); if (h) h.scrollIntoView({ block: 'center' }); } return; }
    if (b.id === 'copy') { const t = document.createElement('textarea'); t.value = asText(current); document.body.append(t); t.select(); document.execCommand('copy'); t.remove(); toast('Ergebnis kopiert'); }
    if (b.id === 'del' && await ask('Ergebnis löschen?', `„${current.title}“ vom ${date(current.date)} wird endgültig gelöscht.`, [{ value: 'y', label: 'Löschen', kind: 'danger' }])) { await call('deleteResult', { id: current.id }); current = null; V.results(); }
  });

  $('#v-results').addEventListener('change', e => { const k = e.target.dataset.filter; if (k) { F[k] = e.target.value; list(); const again = $(`#v-results [data-filter="${k}"]`); if (again) again.focus(); } });

  // ───────── Analyse ─────────
  let report = null, checking = false; const threads = machine.threads || 1, sleep = ms => new Promise(r => setTimeout(r, ms));
  V.analysis = async () => {
    const el = $('#v-analysis'), head = `<div class="head"><div><h1>Analyse</h1><p>Benchly beobachtet den Rechner einige Sekunden und erklärt, was unnötig Leistung kostet.</p></div><button class="btn primary" id="check" ${checking ? 'disabled' : ''}>${checking ? 'Wird geprüft …' : report ? 'Erneut prüfen' : 'Rechner prüfen'}</button></div>`;
    if (!report) { el.innerHTML = head + `<div class="panel empty">${checking ? 'Prozesse, Speicher, Temperatur und Autostart werden geprüft. Das dauert etwa 6 Sekunden.' : 'Schließe nichts vorher: Gerade der normale Zustand ist aufschlussreich.'}</div>`; return; }
    const top = (k, f) => { const a = report.apps.filter(x => !x.self).sort((x, y) => y[k] - x[k]).slice(0, 6), m = Math.max(...a.map(x => x[k]), 1e-9); return a.map(x => `<tr><td>${esc(x.name)}</td><td style="width:42%"><div class="meter c-${k === 'cpu' ? 'cpu' : 'ram'}" data-tip="${esc(x.name)}: ${f(x[k])}"><i style="width:${x[k] / m * 100}%"></i></div></td><td class="r">${f(x[k])}</td></tr>`).join(''); };
    const m = report.metrics, mem = m.memory, f = report.facts, auto = f.autostart || [];
    el.innerHTML = head + findings(report.findings) + `<div class="comps gap"><div><h2>Größte Verbraucher: Prozessor</h2><p class="muted small" style="margin:2px 0 10px">Anteil am gesamten Prozessor</p><table>${top('cpu', pct)}</table></div><div><h2>Größte Verbraucher: Arbeitsspeicher</h2><p class="muted small" style="margin:2px 0 10px">${ram(mem.used)} von ${ram(mem.total)} belegt</p><table>${top('mem', ram)}</table></div></div>
      <h2 class="gap" style="margin-bottom:12px">Zustand</h2><div class="panel pad"><dl class="facts" style="margin:0"><div><dt>Prozessor</dt><dd>${pct(m.cpu)} ausgelastet</dd></div><div><dt>Ausgelagert (Swap)</dt><dd>${ram(mem.swap)}</dd></div><div><dt>Freier Speicherplatz</dt><dd>${bytes(f.system.free)} von ${bytes(f.system.total)}</dd></div><div><dt>Läuft seit</dt><dd>${f.uptime > 86400 ? `${Math.floor(f.uptime / 86400)} Tagen` : time(f.uptime)}</dd></div>${f.battery ? `<div><dt>Akku</dt><dd>${pct(f.battery.health)} Kapazität, ${n(f.battery.cycles)} Zyklen</dd></div>` : ''}</dl></div>
      ${auto.length ? `<h2 class="gap" style="margin-bottom:8px">Startet automatisch mit</h2><table>${auto.map(a => `<tr><td>${esc(a.label)}${a.missing ? ' <span class="muted">Programm fehlt</span>' : ''}</td><td class="r"><button class="btn quiet" style="padding:2px 8px" data-reveal="${esc(a.file || '')}">Zeigen</button></td></tr>`).join('')}</table>` : ''}`;
  };
  async function check() {
    if (checking) return; checking = true; V.analysis();
    try {
      await call('processes'); const samples = [], ms = []; for (let i = 0; i < 4; i++) { await sleep(1300); samples.push(await call('processes')); if (g.Live.metrics) ms.push(g.Live.metrics); }
      const facts = await call('facts'), metrics = Object.assign({}, ms[ms.length - 1] || { memory: {}, cpu: 0 }, { cpu: ms.reduce((s, x) => s + x.cpu, 0) / (ms.length || 1) }), apps = A.average(samples, threads); report = { facts, metrics, apps, findings: A.system(facts, metrics, apps, threads) };
    } catch (e) { toast('Die Analyse ist fehlgeschlagen: ' + (e.message || e)); } finally { checking = false; V.analysis(); }
  }
  $('#v-analysis').addEventListener('click', e => { const b = e.target.closest('button'); if (!b) return; if (b.id === 'check') check(); if (b.dataset.f) act(report.findings[b.dataset.f]); if (b.dataset.reveal) call('reveal', { path: b.dataset.reveal }); });

  // ───────── Prozesse ─────────
  let sort = 'cpu', query = '', showSystem = false, groups = [], order = [], focusKey = null, down = false, loading = false; const openKeys = new Set(), icons = new Map();
  $('#v-processes').innerHTML = `<div class="head"><div><h1>Prozesse</h1><p>Alles, was gerade läuft, nach Programmen sortiert und erklärt.</p></div><button class="btn" id="am">Aktivitätsanzeige öffnen</button></div>
    <div class="tools"><input type="search" id="q" placeholder="Programm suchen" aria-label="Programm suchen"><label><input type="checkbox" id="sys"> Teile des Betriebssystems zeigen</label><span class="spacer"></span><span class="muted small num" id="sum"></span></div>
    <div class="panel procs"><div class="ph"><span></span><span>Programm</span><button data-sort="cpu">Prozessor</button><button data-sort="mem">Speicher</button><button data-sort="io">Laufwerk/s</button></div><div id="plist"></div></div>`;
  const plist = $('#plist'); plist.addEventListener('pointerdown', () => { down = true; }); addEventListener('pointerup', () => setTimeout(() => { down = false; }, 60));
  V.processes = async () => { await refresh(true); if (focusKey) { const e = $(`[data-key="${CSS.escape(focusKey)}"]`); if (e) e.scrollIntoView({ block: 'center' }); focusKey = null; } };
  async function refresh(force) { if (loading) return; loading = true; try { groups = A.group(await call('processes'), threads); draw(force); } finally { loading = false; } }
  setInterval(() => { if ($('#v-processes').classList.contains('on') && !g.Live.running && !document.hidden) refresh(); }, 2500);

  function draw(force) {
    if (down) return;                                    // nicht unter dem Finger umbauen
    const q = query.toLowerCase(), list = groups.filter(e => (showSystem || !e.system || openKeys.has(e.key)) && (!q || e.name.toLowerCase().includes(q) || e.procs.some(p => p.name.toLowerCase().includes(q))));
    list.sort((a, b) => b[sort] - a[sort]); if (!force && plist.matches(':hover')) list.sort((a, b) => (order.indexOf(a.key) + 1 || 1e6) - (order.indexOf(b.key) + 1 || 1e6)); order = list.map(e => e.key);   // Reihenfolge bleibt stehen, solange die Maus darüber ist
    $('#sum').textContent = `${n(groups.reduce((s, e) => s + e.procs.length, 0))} Prozesse, ${pct(Math.min(1, groups.reduce((s, e) => s + e.cpu, 0)))} Prozessor`; $$('.ph button').forEach(b => b.classList.toggle('on', b.dataset.sort === sort));
    const shown = list.slice(0, 80), scroll = $$('.subs').map(s => [s.dataset.k, s.scrollTop]);
    plist.innerHTML = shown.map(e => { const x = ProcessDB.explain(e.main, machine.platform), text = e.key === '§system' ? 'Dienste, die das Betriebssystem im Hintergrund braucht.' : x.text; return `<div class="p" data-key="${esc(e.key)}"><button class="pr" aria-expanded="${openKeys.has(e.key)}">${icons.get(e.path) ? `<img src="${icons.get(e.path)}" alt="">` : `<span class="noicon">${icon(e.system ? 'settings' : 'processes', '')}</span>`}<span class="d"><b>${esc(e.name)}</b><p>${esc(text)}</p></span><span class="c c-cpu"><span class="meter"><i style="width:${Math.min(100, e.cpu * 100)}%"></i></span><span class="r num">${pct(e.cpu)}</span></span><span class="r num">${ram(e.mem)}</span><span class="r num muted">${e.io > 5e4 ? bytes(e.io) : '–'}</span></button>${openKeys.has(e.key) ? detail(e, x) : ''}</div>`; }).join('') || `<div class="empty">Kein Programm gefunden.</div>`;
    scroll.forEach(([k, y]) => { const s = $$('.subs').find(x => x.dataset.k === k); if (s) s.scrollTop = y; });
    shown.forEach(async e => { if (!e.path || icons.has(e.path)) return; icons.set(e.path, ''); const i = await call('icon', { path: e.path }); if (i) { icons.set(e.path, i); const s = $(`[data-key="${CSS.escape(e.key)}"] .noicon`); if (s) s.outerHTML = `<img src="${i}" alt="">`; } });
  }
  function detail(e, x) {
    const by = e.main.startedBy ? `<p class="muted">Gestartet von ${esc(e.main.startedBy)}.</p>` : '', self = e.self ? '<p class="muted">Das ist Benchly selbst.</p>' : '', why = !e.main.killable && !e.self && e.key !== '§system' ? '<p class="muted">Dieses Programm gehört dem System oder einem anderen Benutzer. Benchly beendet es deshalb nicht.</p>' : '';
    return `<div class="det">${x.tip && e.key !== '§system' ? `<p>${esc(x.tip)}</p>` : ''}${by}${self}${why}${e.path ? `<p class="path sel">${esc(e.path)}</p>` : ''}<div class="row">${e.path ? `<button class="btn" data-a="reveal">Programm zeigen</button>` : ''}${e.killable ? `<button class="btn danger" data-a="kill">Programm beenden</button>` : ''}</div>
      ${e.procs.length > 1 ? `<div class="subs" data-k="${esc(e.key)}"><table><thead><tr><th>Prozess</th><th class="r">Nummer</th><th class="r">Prozessor</th><th class="r">Speicher</th><th></th></tr></thead><tbody>${e.procs.slice(0, 60).map(p => `<tr><td data-tip="${esc(ProcessDB.explain(p, machine.platform).text)}">${esc(p.name)}</td><td class="r">${p.pid}</td><td class="r">${pct(p.cpu / 100 / threads)}</td><td class="r">${ram(p.mem)}</td><td class="r">${p.killable ? `<button class="btn quiet" data-pid="${p.pid}">Beenden</button>` : ''}</td></tr>`).join('')}</tbody></table>${e.procs.length > 60 ? `<p class="muted small" style="padding:8px 10px">und ${e.procs.length - 60} weitere mit geringer Last</p>` : ''}</div>` : ''}</div>`;
  }
  async function kill(p, name, whole) {
    const sys = p.system && !whole; if (!await ask(`„${name}“ beenden?`, sys ? 'Das ist ein Dienst des Betriebssystems. Meist startet er sich sofort selbst neu.' : 'Nicht gesicherte Änderungen in diesem Programm können verloren gehen.', [{ value: 'y', label: 'Beenden', kind: 'danger' }])) return;
    let r = await call('terminate', { pid: p.pid, start: p.start, force: false });
    if (r.stillRunning && await ask(`„${name}“ läuft noch`, `${r.message}\n\nDu kannst das Beenden erzwingen. Nicht gesicherte Daten gehen dann sicher verloren.`, [{ value: 'y', label: 'Sofort beenden', kind: 'danger' }])) r = await call('terminate', { pid: p.pid, start: p.start, force: true });
    toast(r.message); refresh(true);
  }
  $('#v-processes').addEventListener('click', e => {
    if (e.target.id === 'am') return call('openActivityMonitor'); const s = e.target.closest('[data-sort]'); if (s) { sort = s.dataset.sort; return draw(true); }
    const box = e.target.closest('.p'); if (!box) return; const grp = groups.find(x => x.key === box.dataset.key); if (!grp) return;
    if (e.target.closest('.pr')) { openKeys[openKeys.has(grp.key) ? 'delete' : 'add'](grp.key); down = false; return draw(); }
    const a = e.target.closest('[data-a]'), p = e.target.closest('[data-pid]'); if (a && a.dataset.a === 'reveal') call('reveal', { path: grp.path }); if (a && a.dataset.a === 'kill') kill(grp.main, grp.name, true); if (p) { const x = grp.procs.find(y => y.pid === +p.dataset.pid); if (x) kill(x, x.name); }
  });
  $('#q').oninput = e => { query = e.target.value; draw(true); }; $('#sys').onchange = e => { showSystem = e.target.checked; draw(true); };

  // ───────── Einstellungen ─────────
  const usb = v => ({ 0: 'USB 1', 1: 'USB 1', 2: 'USB 2, höchstens 40 MB/s', 3: 'USB 3, bis 5 Gbit/s', 4: 'USB 3, bis 10 Gbit/s', 5: 'USB 3, bis 20 Gbit/s' }[v]);
  V.settings = async () => {
    volumes = (await call('volumes')).filter(v => !v.readOnly); const ext = volumes.filter(v => v.external), h = boot.homeDrive || {}, status = ($('#upd') || {}).textContent;
    $('#v-settings').innerHTML = `<div class="head"><h1>Einstellungen</h1></div><div class="sets">
      <div class="set"><div><h2>Updates</h2></div><div class="stack"><p id="upd">${esc(status || 'Benchly prüft beim Start selbst, ob es eine neue Version gibt.')}</p>${boot.prototype ? '<p class="muted">Das ist ein Prototyp zum Testen. Neue Prototypen baust du mit <span class="sel">scripts/prototype.sh</span>, alle anderen Nutzer bekommen erst das fertige Release.</p>' : ''}<div class="row"><button class="btn" id="updcheck">Nach Updates suchen</button><button class="btn quiet" id="news">Was ist neu?</button></div></div></div>
      <div class="set"><div><h2>USB-Stick</h2></div><div class="stack">${boot.portable && h.external ? `<p>Benchly läuft gerade von „${esc(h.name)}“ (${esc([h.format, usb(h.usbSpeed)].filter(Boolean).join(', '))}). Ergebnisse und Einstellungen bleiben auf dem Stick.</p>` : `<p>Kopiere Benchly auf einen Stick und starte es dann an jedem Mac ohne Installation. Ergebnisse bleiben auf dem Stick.</p><div class="row">${ext.length ? ext.map(v => `<button class="btn" data-install="${esc(v.path)}">Auf „${esc(v.name)}“ kopieren</button>`).join('') : '<span class="muted">Kein externes Laufwerk angeschlossen.</span>'}<button class="btn quiet" id="rescan">Neu suchen</button></div>`}
        <ul><li><b>Platz:</b> mindestens 1 GB frei. Benchly selbst braucht unter 10 MB, ein Test des Sticks selbst vorübergehend etwa 500 MB.</li><li><b>Format:</b> exFAT, wenn der Stick auch an Windows-Rechner soll. Nur für Macs geht auch APFS. NTFS ist am Mac schreibgeschützt.</li><li><b>Anschluss:</b> USB 3 empfohlen. USB 2 funktioniert, startet aber langsamer.</li><li><b>Rechner:</b> macOS ${esc('12')} oder neuer, Apple-Chip oder Intel.</li></ul></div></div>
      <div class="set"><div><h2>Gespeicherte Daten</h2></div><div class="stack"><p class="sel" style="overflow-wrap:anywhere">${esc(boot.dataDir || 'Demo-Modus: nichts wird gespeichert')}</p><div class="row"><button class="btn" id="data">Ordner öffnen</button></div></div></div>
      <div class="set"><div><h2>So wird bewertet</h2></div><div class="stack muted"><p>10.000 Punkte entsprechen dem Referenzrechner (${B.REFERENCE.name}). 5.000 Punkte heißt: halb so schnell.</p><p>Die Testdauer zählt nicht mit, weil Benchly die Leistung pro Sekunde misst. Nur wenn ein Rechner heiß wird und langsamer läuft, kann ein längerer Test niedriger ausfallen.</p><p>Die Gesamtwertung ist wie bei 3DMark ein gewichtetes harmonisches Mittel: Grafik 40 %, Prozessor 35 %, Laufwerk 15 %, Arbeitsspeicher 10 %. Eine einzelne Schwachstelle zieht die Wertung dadurch spürbar nach unten.</p><p>Grafiktests rechnen immer in 2560 × 1440 Bildpunkten, egal wie groß dein Bildschirm ist. So bleiben Ergebnisse vergleichbar.</p></div></div>
      <div class="set"><div><h2>Über</h2></div><div class="muted"><p>Benchly ${esc(g.UpdateFeature.currentVersion())}${boot.prototype ? ' Prototyp' : ''}${boot.build ? `, gebaut ${esc(boot.build)}` : ''}</p></div></div></div>`;
  };
  $('#v-settings').addEventListener('click', async e => {
    const b = e.target.closest('button'); if (!b) return; if (b.id === 'updcheck') g.UpdateFeature.check({ manual: true }); if (b.id === 'news') g.WhatsNew.show(true); if (b.id === 'data') call('openData'); if (b.id === 'rescan') V.settings();
    if (b.dataset.install) { const v = volumes.find(x => x.path === b.dataset.install); if (!await ask(`Benchly auf „${v.name}“ kopieren?`, 'Benchly legt dort den Ordner „Benchly“ an. Andere Dateien auf dem Laufwerk bleiben unberührt. Eine ältere Benchly-Kopie in diesem Ordner wird ersetzt.', [{ value: 'y', label: 'Kopieren', kind: 'primary' }])) return; b.disabled = true; b.textContent = 'Wird kopiert …'; const r = await call('installToDrive', { volume: v.path }); toast(r.message); V.settings(); }
  });
})(window);
