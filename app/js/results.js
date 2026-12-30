// Ergebnisse: geöffnetes Ergebnis, Liste mit Filtern und das eigene Fenster „Alle Ergebnisse“ (solo)
(function (g) {
  'use strict';
  const { $, $$, esc, n, val, bytes, ram, date, icon, color, ask, line } = g.UI, { findings, act, machine, comps, toast } = g.ViewKit, B = g.Bench, A = g.Analysis, V = g.Views, call = g.Bridge.call, solo = g.Bridge.solo, root = $('#v-results');
  const SHORT = 10, PAGE = 50;      // Hauptfenster: neueste 10, eigenes Fenster: Seiten zu je 50
  const NONE = { device: '', title: '', days: '', sort: 'new' };
  let F = Object.assign({}, NONE, solo ? g.Bridge.filter : null), current = null, history = [], devs = [], owner = new Map(), dirty = true, page = 0, mode = 'one', col = null;      // col: Sortierspalte der Tabelle {k, up}
  const deviceOf = r => owner.get(r.id) || { name: r.machine.cpu, own: true, machine: r.machine };
  /** Vergleichen nur auf demselben Rechner und demselben Laufwerk: Auf dem Stick sammeln sich Ergebnisse verschiedener Geräte. */
  const comparable = (a, b) => ['model', 'cpu', 'ram'].every(k => (a.machine || {})[k] === (b.machine || {})[k]) && (!a.machine.device || !b.machine.device || a.machine.device === b.machine.device) && (a.drive || {}).name === (b.drive || {}).name;
  const headline = r => r.score.total || (Object.keys(r.score.components).length === 1 ? Object.values(r.score.components)[0] : null);
  /** Schwinge: vier Federn, Länge = Punkte der Komponente */
  function wing(s) {
    const max = Math.max(11000, ...Object.values(s)), P = (r, a) => [40 + r * Math.cos(a), 236 - r * Math.sin(a)], pt = p => p.map(x => x.toFixed(1)).join(','), R = 226 * B.REFERENCE.points / max, ang = { gpu: 78, cpu: 52, ram: 26, disk: 2 };
    const arc = `<path d="M${pt(P(R, 1.5))} A${R} ${R} 0 0 1 ${pt(P(R, 0))}" fill="none" stroke="#a4abbe" stroke-width="1.5" stroke-dasharray="6 4"/>`;
    return `<svg viewBox="0 0 330 250" role="img" aria-label="Punkte je Komponente">${comps.filter(c => s[c]).map(c => { const a = ang[c] * Math.PI / 180, l = Math.max(44, 226 * s[c] / max), i = P(22, a), t = P(l, a), k = 22 + (l - 22) * .42, up = P(k, a + 5 / k * 1.2), lo = P(k, a - Math.min(.3, 26 / k)); return `<g data-tip="${B.COMPONENTS[c].name}: ${n(s[c])} Punkte"><polygon points="${pt(i)} ${pt(up)} ${pt(t)} ${pt(lo)}" fill="${color(c)}"/><polygon points="${pt(i)} ${pt(t)} ${pt(lo)}" fill="#0b0d13" opacity=".3"/></g>`; }).join('')}${arc}</svg>`;
  }
  // USB-Stick-Test
  const isStick = r => r.kind === 'stick', speed = (r, id) => { const i = r.items.find(x => x.id === id); return i && i.ok ? i.value : null; }, STICK = [['disk_seq_write', 'Schreiben'], ['disk_seq_read', 'Lesen'], ['disk_copy', 'Kopieren']];
  const usbName = v => ({ 0: 'USB 1', 1: 'USB 1', 2: 'USB 2', 3: 'USB 3 (5 Gbit/s)', 4: 'USB 3 (10 Gbit/s)', 5: 'USB 3 (20 Gbit/s)' }[v]);
  function stickHTML(r) {
    const w = speed(r, 'disk_seq_write'), t = w && B.stickTier(w), d = r.drive || {}, max = Math.max(...STICK.map(([id]) => speed(r, id) || 0), 1), rough = s => (s < 60 ? `${Math.max(1, Math.round(s))} s` : s < 300 ? `${n(s / 60, 1)} min` : s < 5400 ? `${Math.round(s / 60)} min` : `${n(s / 3600, 1)} Std.`), took = (gb, v) => (v ? rough(gb * 1000 / v) : '–');
    return `<div class="stick"><div>${t ? `<p class="tier">${t.name}</p><p class="muted">${t.text}</p>` : '<p class="muted">Das Schreiben konnte nicht gemessen werden.</p>'}<p class="muted small" style="margin-top:12px">${esc([d.name, d.format, usbName(d.usbSpeed), d.total && `${bytes(d.total)}, ${bytes(d.free)} frei`].filter(Boolean).join(', '))}</p></div>
      <div class="bars">${STICK.map(([id, l]) => { const v = speed(r, id); return `<div class="bar c-disk"><span class="l">${l}</span><span class="track plain"><i style="width:${(v || 0) / max * 100}%"></i></span><span class="v">${v ? `${val(v)} <small>MB/s</small>` : '–'}</span></div>`; }).join('')}</div></div>
      <h2 class="gap" style="margin-bottom:8px">So lange dauert es etwa</h2><table><thead><tr><th></th><th class="r">Auf den Stick</th><th class="r">Vom Stick</th></tr></thead><tbody>${[['500 Fotos (2 GB)', 2], ['Ein Film in Full HD (5 GB)', 5], ['Ein Backup (50 GB)', 50]].map(([l, x]) => `<tr><td>${l}</td><td class="r">${took(x, w)}</td><td class="r">${took(x, speed(r, 'disk_seq_read'))}</td></tr>`).join('')}</tbody></table>`;
  }
  const row = i => { const t = B.byId[i.id]; return `<tr><td>${t.name}${t.cores ? ` <span class="muted">${i.single ? 'ein Kern' : 'alle Kerne'}</span>` : ''}</td><td class="r">${i.ok ? `${val(i.value)} ${t.unit}` : `<span class="muted">${esc(i.error || 'Fehler')}</span>`}</td><td class="r muted">${i.low1 ? `${val(i.low1)} FPS` : ''}</td><td class="r">${i.ok && B.testScore(i) && !(current && isStick(current)) ? n(B.testScore(i)) : '–'}</td><td>${i.history && i.history.length > 2 ? `<canvas class="spark" data-h="${i.id}${i.single ? ':1' : ''}"></canvas>` : ''}</td></tr>`; };
  /** Ausstattung des Geräts zum Zeitpunkt des Tests. Ohne Computernamen stehen Modell und Prozessor schon im Namen des Geräts. */
  const equipment = (r, d) => [d.machine.name && d.machine.modelName, d.machine.name && r.machine.cpu, ram(r.machine.ram) + ' Arbeitsspeicher', A.gpu(r.machine), r.machine.os];
  /** Zeile in „Bisherige Tests“: Datum, Test, Gerät mit Ausstattung und Einzelpunkte, damit man vor dem Klicken weiß, was man öffnet */
  function entry(x, on) {
    const d = deviceOf(x), when = new Date(x.date), c = x.score.components, total = headline(x);
    const spec = [...equipment(x, d), x.drive && x.drive.external && `${isStick(x) ? 'Stick' : 'Laufwerkstest auf'} „${x.drive.name}“`, x.imported && 'importiert'].filter(Boolean).join(', ');
    return `<button data-id="${esc(x.id)}" class="${on ? 'on' : ''}"><span class="when"><b>${when.toLocaleDateString('de-DE', { day: '2-digit', month: '2-digit', year: 'numeric' })}</b><small>${when.toLocaleTimeString('de-DE', { hour: '2-digit', minute: '2-digit' })} Uhr</small></span>
      <span class="what"><b>${esc(d.name)}</b>${d.own ? ' <span class="muted">dieser Rechner</span>' : ''}<small data-tip="${esc(spec)}">${esc(spec)}</small></span>
      <span class="parts"><span>${esc(x.title)}</span><small>${isStick(x) ? STICK.filter(([id]) => speed(x, id)).map(([id, l]) => `<span>${l} ${val(speed(x, id))}</span>`).join('') : comps.filter(k => c[k]).map(k => `<span class="c-${k}" data-tip="${B.COMPONENTS[k].name}: ${n(c[k])} Punkte">${icon(k)}${n(c[k])}</span>`).join('')}</small></span>
      <span class="sum">${isStick(x) ? (speed(x, 'disk_seq_write') ? `<b>${val(speed(x, 'disk_seq_write'))}</b><small>MB/s</small>` : '') : total ? `<b>${n(total)}</b><small>Punkte</small>` : '<small>ohne Gesamtwertung</small>'}</span></button>`;
  }

  // ───────── Laden ─────────
  async function load() {
    history = (await call('listResults')).filter(x => x && x.machine && Array.isArray(x.items)).sort((a, b) => Date.parse(b.date) - Date.parse(a.date));
    history.forEach(x => { x.score = B.score(x.items, x.kind); x.findings = A.benchmark(x, B); });      // immer nach den aktuellen Regeln bewerten
    devs = g.Import.devices(history, machine); owner = new Map(devs.flatMap(d => d.results.map(r => [r.id, d]))); dirty = false;
  }

  // ───────── Geöffnetes Ergebnis ─────────
  function drawDetail() {
    const r = current, box = $('.detail', root), dev = deviceOf(r), foreign = !dev.own, s = r.score, h = headline(r), t = h && B.tier(h), prev = history.find(x => Date.parse(x.date) < Date.parse(r.date) && x.title === r.title && headline(x) && comparable(x, r)), max = Math.max(11500, ...Object.values(s.components)) * 1.02, d = r.data || {}, delta = prev && h ? h / headline(prev) - 1 : null;
    const about = { gpu: A.gpu(r.machine, true), cpu: r.machine.cpu, ram: ram(r.machine.ram), disk: r.drive && `gemessen: ${r.drive.name}${r.drive.external ? ', nicht dieser Rechner' : ''}` };
    box.innerHTML = `<div class="head"><div><h1>${esc(r.title)}</h1><p>${date(r.date)}, ${esc(dev.name)}<br>${esc(equipment(r, dev).filter(Boolean).join(', '))}${r.imported ? `. Importiert am ${date(r.imported.at)}` : ''}${r.demo ? '. Demo-Modus: alle Werte sind simuliert.' : ''}</p></div><div class="row">${solo ? '' : '<button class="btn" id="import">Importieren</button>'}<button class="btn" id="copy">Als Text kopieren</button><button class="btn quiet" id="del">Löschen</button></div></div>
      ${isStick(r) ? stickHTML(r) : `<div class="score"><div>${wing(s.components)}</div><div class="stack">${h ? `<div><div class="n">${n(h)}</div><p>${s.total ? 'Punkte insgesamt' : 'Punkte'}${delta != null ? `, ${delta >= 0 ? '+' : '−'}${n(Math.abs(delta) * 100, 1)} % gegenüber ${date(prev.date)}` : ''}</p><p class="tier">${t.name}</p><p class="muted">${s.total ? t.text : 'Eine Gesamtwertung gibt es, wenn alle Tests gelaufen sind.'}</p></div>` : `<p class="muted">Eine Gesamtwertung gibt es, wenn alle Tests gelaufen sind.</p>`}
        <div class="bars">${comps.filter(c => s.components[c]).map(c => `<div class="bar c-${c}" data-tip="${B.COMPONENTS[c].long}: ${n(s.components[c])} Punkte, ${n(s.components[c] / 100)} % des Referenzrechners"><span class="l">${icon(c)}${B.COMPONENTS[c].name}</span><span class="track" style="--ref:${B.REFERENCE.points / max * 100}%"><i style="width:${s.components[c] / max * 100}%"></i></span><span class="v">${n(s.components[c])}</span></div>`).join('')}</div><p class="refnote">Referenz: ${n(B.REFERENCE.points)} Punkte, ${B.REFERENCE.name}</p></div></div>`}
      <h2 class="gap" style="margin-bottom:12px">Auffälligkeiten</h2>${findings(foreign || solo ? r.findings.map(f => Object.assign({}, f, { action: null })) : r.findings)}
      <h2 class="gap" style="margin-bottom:8px">Alle Messwerte</h2><table><thead><tr><th>Test</th><th class="r">Durchschnitt</th><th class="r">Langsamste 1 %</th><th class="r">Punkte</th><th class="r">Verlauf</th></tr></thead><tbody>${comps.map(c => { const it = r.items.filter(i => B.byId[i.id].comp === c); return it.length ? `<tr class="group c-${c}"><td colspan="5">${icon(c)}${B.COMPONENTS[c].name}${about[c] ? ` <span class="muted" style="font-weight:400">${esc(about[c])}</span>` : ''}</td></tr>${it.map(row).join('')}` : ''; }).join('')}</tbody></table>
      ${d.read || d.written ? `<h2 class="gap" style="margin-bottom:12px">Übertragene Datenmenge</h2><div class="panel pad"><dl class="facts" style="margin:0"><div><dt>Laufwerk</dt><dd>${esc((r.drive || {}).name || '')}${(r.drive || {}).isUSB ? ' (USB)' : ''}</dd></div><div><dt>Vom Test gelesen</dt><dd>${bytes(d.read)}</dd></div><div><dt>Vom Test geschrieben</dt><dd>${bytes(d.written)}</dd></div>${d.deviceRead ? `<div><dt>Laufwerk insgesamt im Testzeitraum</dt><dd>${bytes(d.deviceRead)} gelesen, ${bytes(d.deviceWritten)} geschrieben</dd></div>` : ''}${r.stick ? `<div><dt>Benchly-Stick seit Programmstart</dt><dd>${bytes(r.stick.read)} gelesen, ${bytes(r.stick.written)} geschrieben</dd></div>` : ''}</dl></div>` : ''}`;
    $$('.spark', box).forEach(c => { const [id, one] = c.dataset.h.split(':'), i = r.items.find(x => x.id === id && !!x.single === !!one); line(c, i.history, { color: color(B.byId[id].comp), fmt: v => `${val(v)} ${B.byId[id].unit}` }); });
  }
  function asText(r) { return [`Benchly ${r.version}: ${r.title} vom ${date(r.date)}`, [r.machine.cpu, `${ram(r.machine.ram)} Arbeitsspeicher`, A.gpu(r.machine) && A.gpu(r.machine, true), r.machine.os].filter(Boolean).join(', '), r.score.total ? `Gesamt: ${n(r.score.total)} Punkte (${B.tier(r.score.total).name})` : '', ...comps.filter(c => r.score.components[c]).map(c => `${B.COMPONENTS[c].name}: ${n(r.score.components[c])}`), '', ...r.items.filter(i => i.ok).map(i => `${B.COMPONENTS[B.byId[i.id].comp].name} / ${B.byId[i.id].name}${i.single ? ' (ein Kern)' : ''}: ${val(i.value)} ${B.byId[i.id].unit}`)].filter((x, i, a) => x || a[i - 1]).join('\n'); }

  // ───────── Tabelle aller Messwerte ─────────
  const measure = (id, one) => r => { const i = r.items.find(x => x.id === id && !!x.single === one); return i && i.ok ? i.value : null; }, points = c => r => r.score.components[c] || null;
  const COLS = [{ k: 'date', name: 'Datum', get: r => Date.parse(r.date), show: r => date(r.date).replace(',', '') }, { k: 'device', name: 'Gerät', text: true, get: r => deviceOf(r).name }, { k: 'title', name: 'Test', group: 'Angaben', text: true, get: r => r.title }, { k: 'chip', name: 'Prozessor', group: 'Angaben', text: true, get: r => r.machine.cpu }, { k: 'gpu', name: 'Grafikkarte', group: 'Angaben', text: true, get: r => A.gpu(r.machine) || r.machine.gpu || '' }, { k: 'ram', name: 'RAM', group: 'Angaben', get: r => r.machine.ram, show: r => ram(r.machine.ram) }, { k: 'os', name: 'System', group: 'Angaben', text: true, get: r => r.machine.os || '' },
    { k: 'total', name: 'Gesamt', group: 'Punkte', get: r => r.score.total, show: r => (r.score.total ? n(r.score.total) : '–') }, ...comps.map(c => ({ k: 'p_' + c, name: B.COMPONENTS[c].name, group: 'Punkte', get: points(c), show: r => (points(c)(r) ? n(points(c)(r)) : '–') })),
    ...comps.flatMap(c => [...B.TESTS, ...B.EXTRA].filter(t => t.comp === c).flatMap(t => (t.cores ? [false, true] : [false]).map(one => ({ k: t.id + (one ? '_1' : ''), name: t.name + (t.cores ? (one ? ', ein Kern' : ', alle Kerne') : ''), unit: t.unit, group: B.COMPONENTS[c].name, comp: c, get: measure(t.id, one), show: r => { const v = measure(t.id, one)(r); return v == null ? '–' : val(v); } })))) ];
  const colOf = k => COLS.find(c => c.k === k);
  function byColumn(rows) {
    const c = colOf(col.k), f = col.up ? 1 : -1; return rows.sort((a, b) => { const x = c.get(a.r), y = c.get(b.r); if (x == null || y == null) return (x == null) - (y == null); return f * (c.text ? String(x).localeCompare(String(y), 'de') : x - y) || Date.parse(b.r.date) - Date.parse(a.r.date); });
  }
  function table(rows) {
    const groups = []; COLS.slice(2).forEach(c => { const l = groups[groups.length - 1]; if (l && l.name === c.group) l.n++; else groups.push({ name: c.group, n: 1, comp: c.comp }); });
    return `<div class="datatable"><table><thead><tr class="g"><th class="s1"></th><th class="s2"></th>${groups.map(x => `<th colspan="${x.n}" class="${x.comp ? 'c-' + x.comp : ''}"><span>${x.comp ? icon(x.comp) : ''}${x.name}</span></th>`).join('')}</tr>
      <tr>${COLS.map((c, i) => `<th class="${i < 2 ? 's' + (i + 1) : ''} ${c.text ? '' : 'r'}" aria-sort="${col && col.k === c.k ? (col.up ? 'ascending' : 'descending') : 'none'}"><button data-col="${c.k}">${c.name}${c.unit ? ` <small>${c.unit}</small>` : ''}${col && col.k === c.k ? (col.up ? ' ▲' : ' ▼') : ''}</button></th>`).join('')}</tr></thead>
      <tbody>${rows.map(({ r }) => `<tr data-id="${esc(r.id)}" class="${current && r.id === current.id ? 'on' : ''}">${COLS.map((c, i) => `<td class="${i < 2 ? 's' + (i + 1) : ''} ${c.text ? '' : 'r'}">${i ? esc(c.show ? c.show(r) : c.get(r)) : `<button data-id="${esc(r.id)}">${esc(c.show(r))}</button>`}</td>`).join('')}</tr>`).join('')}</tbody></table></div>`;
  }

  // ───────── Liste mit Filtern ─────────
  /** Filterleiste und Zeilen zeichnen. Das geöffnete Ergebnis bleibt dabei stehen. */
  function list() {
    const order = ['Gesamttest', ...comps.map(c => B.COMPONENTS[c].name), 'Eigene Auswahl', 'USB-Stick'], rank = t => (order.indexOf(t) + 1 || 99), titles = [...new Set(history.map(x => x.title))].sort((a, b) => rank(a) - rank(b) || a.localeCompare(b, 'de'));
    if (F.title && !titles.includes(F.title)) F.title = ''; if (F.device && !devs.some(d => d.key === F.device)) F.device = ''; if (F.sort === 'col' && !col) F.sort = 'new';
    let rows = g.Import.filter(history.map(r => ({ r, device: deviceOf(r).key, points: headline(r) })), F); if (F.sort === 'col') rows = byColumn(rows);
    const active = F.device || F.title || F.days !== '', size = solo ? PAGE : SHORT, pages = Math.max(1, Math.ceil(rows.length / size)); page = solo ? Math.min(page, pages - 1) : 0; const part = rows.slice(page * size, (page + 1) * size);
    const pickOne = (k, label, opts) => `<label>${label}<select data-filter="${k}" class="${F[k] !== NONE[k] ? 'changed' : ''}">${opts.map(([v, t]) => `<option value="${esc(v)}" ${String(F[k]) === String(v) ? 'selected' : ''}>${esc(t)}</option>`).join('')}</select></label>`;
    $('.filters', root).innerHTML = `<h2>${solo ? 'Alle Ergebnisse' : 'Bisherige Tests'} <span class="muted num">${active ? `${n(rows.length)} von ${n(history.length)}` : n(history.length)}</span></h2>${active ? '<button class="btn quiet" data-reset>Filter zurücksetzen</button>' : ''}${solo ? `<div class="seg">${[['one', 'Einzeln'], ['table', 'Tabelle']].map(([v, l]) => `<button data-mode="${v}" class="${mode === v ? 'on' : ''}">${l}</button>`).join('')}</div>` : ''}<div class="fields">
      ${pickOne('device', 'Gerät', [['', 'Alle Geräte'], ...devs.map(d => [d.key, `${d.name}${d.own ? ', dieser Rechner' : ''} (${n(d.results.length)})`])])}
      ${pickOne('title', 'Test', [['', 'Alle Tests'], ...titles.map(t => [t, `${t} (${n(history.filter(x => x.title === t).length)})`])])}
      ${pickOne('days', 'Zeitraum', [['', 'Alle'], ['0', 'Heute'], ['7', 'Letzte 7 Tage'], ['30', 'Letzte 30 Tage'], ['365', 'Letztes Jahr']])}
      ${pickOne('sort', 'Sortierung', [['new', 'Neueste zuerst'], ['old', 'Älteste zuerst'], ['high', 'Meiste Punkte'], ['low', 'Wenigste Punkte'], ...(col ? [['col', `Spalte: ${colOf(col.k).name}`]] : [])])}</div>`;
    const box = $('.history', root), wide = solo && mode === 'table' && rows.length; box.classList.toggle('grid', !!wide);
    box.innerHTML = wide ? table(part) : part.map(x => entry(x.r, current && x.r.id === current.id)).join('') || '<div class="empty">Kein Test passt zu diesen Filtern.</div>';
    const foot = $('.pages', root), from = page * size + 1;
    if (solo) foot.innerHTML = pages > 1 ? `<button class="btn" data-page="${page - 1}" ${page ? '' : 'disabled'}>Zurück</button><span class="num">Seite <b>${n(page + 1)}</b> von ${n(pages)}<small>${n(from)} bis ${n(from + part.length - 1)} von ${n(rows.length)}</small></span><button class="btn" data-page="${page + 1}" ${page < pages - 1 ? '' : 'disabled'}>Weiter</button>` : '';
    else foot.innerHTML = `<button class="btn" id="more">Mehr anzeigen</button><span class="muted small">${rows.length > part.length ? `${n(rows.length - part.length)} weitere, ` : ''}öffnet alle Ergebnisse mit Details in einem eigenen Fenster</span>`;
  }

  V.results = async () => {
    if (dirty) await load();
    const r = (current && history.find(x => x.id === current.id)) || history[0];
    if (!r) { root.innerHTML = `<div class="head"><h1>Ergebnisse</h1></div><div class="panel empty">Noch kein Test gelaufen.${solo ? '' : '<br><button class="btn primary" data-go="bench">Zum Benchmark</button> <button class="btn" id="import">Vom USB-Stick importieren</button>'}</div>`; current = null; return; }
    current = r; const y = solo && $('.history', root) ? $('.history', root).scrollTop : 0;
    root.innerHTML = solo ? `<div class="filters"></div><div class="split ${mode}"><div class="left"><div class="panel history"></div><div class="pages"></div></div><div class="detail"></div></div>` : '<div class="detail"></div><div class="filters gap"></div><div class="panel history"></div><div class="pages"></div>';
    list(); if (!solo || mode === 'one') drawDetail(); if (y) $('.history', root).scrollTop = y;
  };
  function choose(id) {
    current = history.find(x => x.id === id) || current; if (solo && mode === 'table') { mode = 'one'; return V.results(); }
    drawDetail(); $$('.history [data-id]', root).forEach(b => b.classList.toggle('on', b.dataset.id === current.id)); (solo ? $('.detail', root) : $('main')).scrollTop = 0;
  }
  const top = () => { if (solo) [$('.history', root), $('.datatable', root)].forEach(x => { if (x) x.scrollTop = 0; }); };

  root.addEventListener('click', async e => {
    const b = e.target.closest('button') || e.target.closest('tr[data-id]'); if (!b) return; const d = b.dataset;
    if (d.go) return g.App.show(d.go); if (d.reset != null) { F = Object.assign({}, NONE, F.sort === 'col' ? { sort: 'col' } : null); page = 0; return list(); } if (d.f) return act(current.findings[d.f]); if (d.id) return choose(d.id);
    if (d.page != null) { page = +d.page; list(); return top(); } if (d.mode) { mode = d.mode; return V.results(); }
    if (d.col) { const c = colOf(d.col); if (col && col.k === d.col && F.sort === 'col') col.up = !col.up; else col = { k: d.col, up: !!c.text || c.unit === 'ns' }; F.sort = 'col'; page = 0; const w = $('.datatable', root), x = w.scrollLeft; list(); $('.datatable', root).scrollLeft = x; const again = $(`[data-col="${d.col}"]`, root); if (again) again.focus({ preventScroll: true }); return; }
    if (b.id === 'more') return call('openResults', { filter: Object.assign({}, F) });
    if (b.id === 'import') { b.disabled = true; b.textContent = 'Suche …'; let jump = false; try { const done = await g.importResults(machine); if (done) { jump = true; F = Object.assign({}, NONE, { device: done.devices.length === 1 ? done.devices[0] : '' }); await load(); current = history.find(x => done.ids.includes(x.id)) || null; } } catch (err) { toast('Import fehlgeschlagen: ' + (err.message || err)); } await V.results(); if (jump) { const h = $('.history', root); if (h) h.scrollIntoView({ block: 'center' }); } return; }
    if (b.id === 'copy') { const t = document.createElement('textarea'); t.value = asText(current); document.body.append(t); t.select(); document.execCommand('copy'); t.remove(); toast('Ergebnis kopiert'); }
    if (b.id === 'del' && await ask('Ergebnis löschen?', `„${current.title}“ vom ${date(current.date)}, ${deviceOf(current).name}, wird endgültig gelöscht.`, [{ value: 'y', label: 'Löschen', kind: 'danger' }])) { await call('deleteResult', { id: current.id }); current = null; dirty = true; V.results(); }
  });
  root.addEventListener('change', e => { const k = e.target.dataset.filter; if (k) { F[k] = e.target.value; page = 0; list(); top(); const again = $(`[data-filter="${k}"]`, root); if (again) again.focus(); } });

  // Änderungen aus dem jeweils anderen Fenster übernehmen
  let wait = null; g.Bridge.on('resultsChanged', () => { dirty = true; clearTimeout(wait); wait = setTimeout(() => { if (root.classList.contains('on') && !g.Live.running) V.results(); }, 300); });
  g.Bridge.on('resultsFilter', f => { F = Object.assign({}, NONE, f); if (F.sort === 'col') F.sort = 'new'; page = 0; V.results(); });
  g.Results = { open(run) { current = run; dirty = true; g.App.show('results'); } };
})(window);
