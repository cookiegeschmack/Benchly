// Analyse → „Live-Werte“: Tabelle in Echtzeit, Aufzeichnung im Hintergrund und Auswertung mit Diagrammen. Rechenregeln: track.js
(function (g) {
  'use strict';
  const { $, $$, esc, n, pct, ram, date, icon, color, line } = g.UI, T = g.Track, call = g.Bridge.call, machine = g.Bridge.boot.machine || (g.Demo && g.Demo.info) || {}, win = machine.platform === 'win';
  let rec = null, recording = false, report = null, shown = false, awake = true, held = 0, sent = '', ticks = 0, last = null, asking = false, box = null, rows = '';
  const clock = s => { s = Math.max(0, Math.round(s)); const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, p = x => String(x).padStart(2, '0'); return h ? `${h}:${p(m)}:${p(s % 60)}` : `${m}:${p(s % 60)}`; };
  const paint = group => color(group === 'power' ? 'text-2' : group);

  /** Der Hülle sagen, ob sie Sensoren lesen soll: nur wenn jemand zuschaut, eine Aufzeichnung läuft oder die Schnellprüfung sie braucht */
  function sync() {
    const on = recording || held > 0 || (shown && !report && awake), key = `${on}/${recording}`; if (key === sent) return; sent = key;
    Promise.resolve(call('track', { on, record: recording })).catch(() => {});
  }
  g.Bridge.on('visibility', d => { awake = d.visible; sync(); });
  g.Bridge.on('view', v => { if (v !== 'analysis') leave(); });
  function leave() { shown = false; box = null; if (!recording && !report) rec = null; sync(); }

  g.Bridge.on('metrics', m => {
    if (!m.sensors) return; last = m; if (!rec || report) return; const room = T.add(rec, m, Date.now());
    if (recording) { if (ticks++ % 5 === 0) sampleApps(); if (!room) return stop(); }
    if (shown && !document.hidden) update();
  });
  async function sampleApps() {
    if (asking) return; asking = true; const r = rec;
    try { const list = await call('processes'); if (r === rec && recording && ticks > 1) T.addApps(r, g.Analysis.group(list, machine.threads || 1)); } catch (_) { /* dann fehlt nur der Verursacher */ } finally { asking = false; }      // der erste Abruf ist nur der Startwert
  }

  // ───────── Aufzeichnung ─────────
  const badge = () => { const b = $('#side [data-view=analysis]'); if (b) b.classList.toggle('rec', recording); };
  function start() { rec = T.create(); recording = true; report = null; ticks = 0; badge(); sync(); draw(); }
  async function stop() {
    if (!recording) return; const r = rec; recording = false; badge(); const b = $('#t-stop'); if (b) { b.disabled = true; b.textContent = 'Wird ausgewertet …'; }
    let facts = {}; try { facts = await call('facts'); } catch (_) { /* Auswertung geht auch ohne */ }
    report = { r, findings: T.evaluate(r, { facts }) }; sync(); if (shown) draw(); else g.UpdateFeature.toast('Die Aufzeichnung ist fertig. Du findest sie unter Analyse → Live-Werte.');
  }
  async function save() {
    const d = new Date(report.r.start), p = x => String(x).padStart(2, '0'), r = await call('saveText', { name: `Benchly-Aufzeichnung-${d.getFullYear()}-${p(d.getMonth() + 1)}-${p(d.getDate())}_${p(d.getHours())}-${p(d.getMinutes())}.csv`, text: T.csv(report.r) });
    if (r.ok) g.UpdateFeature.toast('Gespeichert. Die Datei lässt sich mit Excel oder Numbers öffnen.'); else if (!r.cancelled) g.UpdateFeature.toast('Speichern fehlgeschlagen: ' + (r.message || ''));
  }

  // ───────── Live-Tabelle ─────────
  const available = r => T.SERIES.filter(s => T.has(r, s.id));
  function table(r, live) {
    const list = available(r), groups = Object.keys(T.GROUPS).filter(k => list.some(s => s.group === k));
    return `<table class="sensors"><thead><tr><th>Messwert</th>${live ? '<th class="r">Jetzt</th>' : ''}<th class="r">Niedrigster</th><th class="r">Durchschnitt</th><th class="r">Höchster</th><th class="r">Verlauf</th></tr></thead><tbody>${groups.map(k => `<tr class="group${k === 'power' ? '' : ` c-${k}`}"><td colspan="6">${icon(k === 'power' ? 'power' : k)}${T.GROUPS[k]}</td></tr>${list.filter(s => s.group === k).map(s => `<tr data-id="${s.id}"><td data-tip="${esc(s.tip)}">${s.name}<span class="grade"></span></td>${live ? '<td class="r now"></td>' : ''}<td class="r min"></td><td class="r avg"></td><td class="r max"></td><td><canvas class="spark"></canvas></td></tr>`).join('')}`).join('')}</tbody></table>`;
  }
  function fill(r, live) {
    const ctx = { warn: r.warn, pressure: T.latest(r, 'pressure') };
    $$('tr[data-id]', box).forEach(tr => {
      const id = tr.dataset.id, s = T.byId[id], st = T.stats(r, id), now = T.latest(r, id), j = T.judge(id, live ? now : st && st.max, ctx), tag = $('.grade', tr), set = (c, v) => { const e = $('.' + c, tr); if (e) e.textContent = T.show(id, v); };
      set('now', now); set('min', st && st.min); set('avg', st && st.avg); set('max', st && st.max); tag.textContent = j ? j.text : ''; tag.className = 'grade' + (j ? ` s-${j.level}` : '');
      line($('canvas', tr), (live ? r.v[id].slice(-120) : T.thin(r, id, 120)).filter(x => x != null), { color: paint(s.group), top: s.top });
    });
  }
  function update() {
    if (!box || report || !rec) return; const key = available(rec).map(s => s.id).join();
    if (key !== rows) { rows = key; $('#t-table').innerHTML = table(rec, true); }
    fill(rec, true); const t = $('#t-time'); if (t) t.textContent = clock(T.duration(rec));
  }

  // ───────── Diagramme der Auswertung ─────────
  const CHARTS = [
    { title: 'Auslastung', unit: '%', lo: 0, hi: 100, ids: ['cpu_load', 'gpu_load', 'disk_busy'] }, { title: 'Temperatur', unit: '°C', ids: ['cpu_temp', 'gpu_temp', 'disk_temp', 'zone'] },
    { title: 'Takt', unit: 'GHz', lo: 0, ids: ['cpu_clock', 'gpu_clock'] }, { title: 'Stromverbrauch', unit: 'W', lo: 0, ids: ['power', 'cpu_power', 'gpu_power'] }
  ];
  const label = s => ({ cpu: 'Prozessor', gpu: 'Grafik', disk: 'Laufwerk', power: s.id === 'power' ? 'Ganzer Rechner' : 'Im Gerät' }[s.group]);
  function chart(host, def, r) {
    const list = def.ids.filter(id => T.has(r, id)).map(id => T.byId[id]); if (!list.length) { host.remove(); return; }
    const W = Math.max(240, host.clientWidth - 32), H = 150, L = 40, R = 6, top = 8, base = H - 20, count = Math.min(300, r.t.length), data = list.map(s => T.thin(r, s.id, count)), flat = data.flat().filter(x => x != null), lowest = Math.min(...flat), highest = Math.max(...flat);
    const step = highest > 40 ? 10 : highest > 10 ? 5 : highest > 2 ? 1 : .5, lo = def.lo != null ? def.lo : Math.max(0, Math.floor((lowest - 3) / 10) * 10), hi = def.hi || Math.max(lo + step, Math.ceil(highest * 1.04 / step) * step), secs = T.duration(r);
    const X = i => L + (W - L - R) * (count > 1 ? i / (data[0].length - 1 || 1) : 0), Y = v => base - (base - top) * (v - lo) / (hi - lo), grid = [lo, (lo + hi) / 2, hi];
    const path = d => { let s = '', open = false; d.forEach((v, i) => { if (v == null) { open = false; return; } s += `${open ? 'L' : 'M'}${X(i).toFixed(1)} ${Y(v).toFixed(1)}`; open = true; }); return s; };
    host.innerHTML = `<header><h3>${def.title}</h3><ul>${list.map(s => `<li><i style="background:${paint(s.group)}"></i>${label(s)} <span class="muted">höchstens ${T.show(s.id, T.stats(r, s.id).max)}</span></li>`).join('')}</ul></header>
      <svg width="${W}" height="${H}" role="img" aria-label="${def.title} im Verlauf der Aufzeichnung. Die Werte stehen auch in der Tabelle darunter.">${grid.map(v => `<line x1="${L}" x2="${W - R}" y1="${Y(v)}" y2="${Y(v)}" class="g"/><text x="${L - 7}" y="${Y(v) + 4}" text-anchor="end">${n(v, v % 1 ? 1 : 0)}</text>`).join('')}
        ${[[0, 'start'], [.5, 'middle'], [1, 'end']].map(([f, a]) => `<text x="${L + (W - L - R) * f}" y="${H - 4}" text-anchor="${a}">${clock(secs * f)}</text>`).join('')}
        ${data.map((d, i) => `<path d="${path(d)}" stroke="${paint(list[i].group)}"/>`).join('')}<line class="x" y1="${top}" y2="${base}" visibility="hidden"/><rect x="${L}" y="0" width="${W - L - R}" height="${base}" fill="transparent" data-tip=""/></svg>`;
    const hit = $('rect', host), cross = $('.x', host);
    hit.addEventListener('pointermove', e => {
      const b = hit.getBoundingClientRect(), i = Math.max(0, Math.min(data[0].length - 1, Math.round((e.clientX - b.left) / b.width * (data[0].length - 1))));
      cross.setAttribute('x1', X(i)); cross.setAttribute('x2', X(i)); cross.setAttribute('visibility', 'visible');
      hit.dataset.tip = [...list.map((s, k) => `${T.show(s.id, data[k][i])}  ${label(s)}`), `nach ${clock(secs * i / (data[0].length - 1 || 1))}`].join('\n');
    });
    hit.addEventListener('pointerleave', () => cross.setAttribute('visibility', 'hidden'));
  }
  const charts = () => { if (report && box) $$('.chart', box).forEach((h, i) => chart(h, CHARTS[+h.dataset.c], report.r)); };
  let resize = null; g.addEventListener('resize', () => { clearTimeout(resize); resize = setTimeout(charts, 150); });

  // ───────── Aufbau ─────────
  function draw() {
    if (!box) return; rows = '';
    if (report) {
      const r = report.r, apps = by => { const a = T.topApps(r, by, 6), top = Math.max(...a.map(x => x[by]), 1e-9), f = by === 'cpu' ? pct : ram; return a.map(x => `<tr><td>${esc(x.name)}</td><td style="width:42%"><div class="meter c-${by === 'cpu' ? 'cpu' : 'ram'}"><i style="width:${x[by] / top * 100}%"></i></div></td><td class="r">${f(x[by])}</td></tr>`).join(''); };
      box.innerHTML = `<div class="head"><div><h2>Auswertung</h2><p>${T.span(T.duration(r))} aufgezeichnet, Start am ${date(r.start)} Uhr. Bleibt hier, bis du sie verlässt oder Benchly beendest.</p></div><div class="row"><button class="btn" id="t-csv">Als CSV speichern</button><button class="btn primary" id="t-new">Zurück zu den Live-Werten</button></div></div>
        ${g.ViewKit.findings(report.findings)}<div class="charts gap">${CHARTS.map((c, i) => `<div class="panel chart" data-c="${i}"></div>`).join('')}</div>
        ${r.appSamples ? `<div class="comps gap"><div><h2>Das lief: Prozessor</h2><p class="muted small" style="margin:2px 0 10px">Durchschnittlicher Anteil am gesamten Prozessor</p><table>${apps('cpu')}</table></div><div><h2>Das lief: Arbeitsspeicher</h2><p class="muted small" style="margin:2px 0 10px">Höchster Verbrauch während der Aufzeichnung</p><table>${apps('mem')}</table></div></div>` : ''}
        <h2 class="gap" style="margin-bottom:8px">Alle Messwerte</h2>${table(r, false)}`;
      charts(); fill(r, false); return;
    }
    box.innerHTML = `<div class="panel recbar">${recording ? `<div><h2><i class="dot"></i>Aufzeichnung läuft <span class="num" id="t-time">${clock(T.duration(rec))}</span></h2><p>Nutze den Rechner jetzt ganz normal. Benchly misst im Hintergrund weiter und muss nur geöffnet bleiben.</p></div><button class="btn primary" id="t-stop">Beenden und auswerten</button>`
      : `<div><h2>Wird der Rechner beim Spielen oder Arbeiten langsam?</h2><p>Starte eine Aufzeichnung und nutze ihn wie gewohnt. Danach erklärt Benchly, was gebremst hat: Hitze, Speicher, Grafik oder ein bestimmtes Programm.</p></div><button class="btn primary" id="t-start">Aufzeichnung starten</button>`}</div>
      <div id="t-table"><div class="panel empty">Sensoren werden gelesen …</div></div>
      <p class="hint" style="margin-top:14px">${icon('info')}<span>${win ? 'Die Temperatur des Prozessors gibt Windows nur an Programme mit eigenem Treiber und Administratorrechten weiter. Benchly verzichtet darauf und erkennt eine Drosselung am Takt.' : 'Niedrigster, durchschnittlicher und höchster Wert gelten, seit du diese Seite geöffnet oder die Aufzeichnung gestartet hast.'}</span></p>`;
    if (rec && rec.t.length) update();
  }
  function render(el) {
    box = el; shown = true; if (!rec) rec = T.create(); sync(); draw();
    el.onclick = e => { const b = e.target.closest('button'); if (!b) return; if (b.id === 't-start') start(); if (b.id === 't-stop') stop(); if (b.id === 't-csv') save(); if (b.id === 't-new') { report = null; rec = T.create(); sync(); draw(); } if (b.dataset.f) g.ViewKit.act(report.findings[b.dataset.f]); };
  }

  g.TrackUI = { tab: 'check', render, leave, get recording() { return recording; }, get sensors() { return last && last.sensors; }, hold(on) { held += on ? 1 : -1; if (on) last = null; sync(); } };
})(window);
