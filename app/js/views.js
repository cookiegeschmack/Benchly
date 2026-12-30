// Bereiche der App: Benchmark, Analyse, Prozesse, Einstellungen (Ergebnisse: results.js)
(function (g) {
  'use strict';
  const { $, $$, esc, n, val, pct, bytes, ram, time, date, icon, color, ask, line } = g.UI, B = g.Bench, A = g.Analysis, boot = g.Bridge.boot, call = g.Bridge.call, V = {}; g.Views = V;
  const machine = boot.machine || g.Demo.info, comps = Object.keys(B.COMPONENTS), toast = t => g.UpdateFeature.toast(t), win = machine.platform === 'win';

  // ───────── Benchmark ─────────
  let volumes = [], stressResult = null;
  const sel = new Set(g.Store.get('tests', B.TESTS.map(t => t.id)).filter(id => B.byId[id]));
  const opt = k => g.Store.get(k, { length: 1, cores: 'both', stressTest: 'gpu_hall', stressMin: 5 }[k]);
  const seg = (key, items) => `<div class="seg" data-seg="${key}">${items.map(([v, l]) => `<button data-v="${v}" class="${String(opt(key)) === String(v) ? 'on' : ''}">${l}</button>`).join('')}</div>`;
  // Voreinstellung ist immer das Laufwerk dieses Rechners, auch vom USB-Stick gestartet. Eine andere Wahl gilt nur bis zum Beenden und nur für Einzeltests.
  let target = '/';
  const internal = () => volumes.find(v => v.isSystem) || volumes[0] || { path: '/', name: 'Laufwerk' }, drive = () => volumes.find(v => v.path === target) || internal(), fileMB = d => (d.external ? 256 : 1024);
  /** Der Stick, von dem Benchly gerade läuft. Nur dann gibt es den USB-Stick-Test. */
  const stick = () => (boot.portable && boot.homeDrive && boot.homeDrive.external ? volumes.find(v => v.path === boot.homeDrive.path) || boot.homeDrive : null);
  const LENGTH_NOTE = { 0.5: 'Kurz gibt einen schnellen Überblick, die Werte schwanken etwas mehr.', 1: 'Standard passt für die meisten Fälle.', 2.5: 'Gründlich nutzt dieselben Tests, misst aber länger. Das ist genauer, und Wärmeprobleme fallen eher auf.' };
  const cores = machine.perfCores ? `${machine.perfCores} schnelle + ${machine.effCores} sparsame Kerne` : machine.cores < machine.threads ? `${machine.cores} Kerne, ${machine.threads} Threads` : `${machine.threads} Kerne`;

  V.bench = async () => {
    if (!volumes.length) volumes = (await call('volumes')).filter(v => !v.readOnly);
    const el = $('#v-bench'), d = drive(), sub = { gpu: machine.gpu, cpu: `${machine.cpu}, ${cores}`, ram: ram(machine.ram), disk: d.model || d.name }, all = B.plan({ tests: B.TESTS.map(t => t.id), cores: 'both', length: opt('length') }), own = B.plan({ tests: sel, cores: opt('cores'), length: opt('length') });
    el.innerHTML = `
      <div class="hero"><div><h1>Wie schnell ist dieser Rechner?</h1><p>Der Gesamttest prüft Grafik, Prozessor, Arbeitsspeicher und Laufwerk nacheinander. Am Ende siehst du Punkte, Schwachstellen und Tipps.</p></div>
        <div class="side"><button class="btn primary big" data-run="all">Gesamttest starten</button><p>dauert etwa ${time(B.duration(all) + 3)}</p></div></div>
      ${stick() ? `<div class="panel stickcard c-disk">${icon('disk')}<div><h2>USB-Stick testen</h2><p>Wie schnell schreibt, liest und kopiert „${esc(stick().name)}“? Dauert meist unter einer Minute.</p></div><button class="btn" id="stick-run">Stick testen</button></div>` : ''}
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
    if (e.target.id === 'stick-run') {
      volumes = (await call('volumes')).filter(v => !v.readOnly); const s = stick(); if (!s) return toast('Der Stick ist nicht mehr angeschlossen.');      // freier Platz soll aktuell sein
      if (!await g.beforeTest()) return; const run = await g.Live.run(B.stickPlan(), { title: 'USB-Stick', kind: 'stick', label: 'USB-Stick', volume: s.path, drive: s, fileMB: fileMB(s) }); if (run) g.Results.open(run); else toast('Test abgebrochen'); return;
    }
    const b = e.target.closest('[data-run]'); if (!b) return; const k = b.dataset.run, tests = k === 'all' ? B.TESTS.map(t => t.id) : k === 'own' ? [...sel] : B.TESTS.filter(t => t.comp === k).map(t => t.id);
    const d = k === 'all' ? internal() : drive();      // der Gesamttest bewertet immer diesen Rechner
    if (!await g.beforeTest()) return;
    const run = await g.Live.run(B.plan({ tests, cores: k === 'all' ? 'both' : opt('cores'), length: opt('length') }), { title: k === 'all' ? 'Gesamttest' : k === 'own' ? 'Eigene Auswahl' : B.COMPONENTS[k].name, volume: d.path, drive: d, fileMB: fileMB(d) });
    if (run) g.Results.open(run); else toast('Test abgebrochen');
  });
  $('#v-bench').addEventListener('change', e => { if (e.target.dataset.test) { sel[e.target.checked ? 'add' : 'delete'](e.target.dataset.test); g.Store.set('tests', [...sel]); V.bench(); } if (e.target.id === 'vol') { target = e.target.value; V.bench(); } });

  // ───────── Hinweise (für Analyse und Ergebnisse) ─────────
  function findings(list) { return `<div class="findings">${list.map((f, i) => `<div class="finding s-${f.level}"><svg aria-label="${{ critical: 'Kritisch', warning: 'Warnung', info: 'Hinweis', good: 'In Ordnung' }[f.level]}"><use href="#i-${f.level}"/></svg><div><h3>${esc(f.title)}</h3><p>${esc(f.text)}</p>${f.advice ? `<p class="a">${esc(f.advice)}</p>` : ''}</div>${f.action ? `<button class="btn" data-f="${i}">${esc(f.action.label)}</button>` : ''}</div>`).join('')}</div>`; }
  function act(f) { const a = f.action; if (a.cmd) call(a.cmd, a.args || {}); else { if (a.app) openKeys.add(a.app); if (a.sort) sort = a.sort; focusKey = a.app || null; g.App.show(a.view || 'processes'); } }
  g.ViewKit = { findings, act, machine, comps, toast };

  // ───────── Analyse ─────────
  let report = null, checking = false; const threads = machine.threads || 1, sleep = ms => new Promise(r => setTimeout(r, ms));
  V.analysis = async () => {
    const el = $('#v-analysis'), live = g.TrackUI.tab === 'live', tabs = `<div class="seg tabs" role="tablist">${[['check', 'Schnellprüfung'], ['live', 'Live-Werte']].map(([v, l]) => `<button role="tab" aria-selected="${live === (v === 'live')}" data-tab="${v}" class="${live === (v === 'live') ? 'on' : ''}">${l}</button>`).join('')}</div>`;
    if (live) { el.innerHTML = `<div class="head"><div><h1>Analyse</h1><p>${win ? 'Auslastung, Takt und Grafiktemperatur' : 'Temperaturen, Takt, Verbrauch und Lüfter'} in Echtzeit, auf Wunsch mit Aufzeichnung und Auswertung.</p></div></div>${tabs}<div id="track"></div>`; return g.TrackUI.render($('#track')); }
    g.TrackUI.leave(); const head = `<div class="head"><div><h1>Analyse</h1><p>Benchly beobachtet den Rechner einige Sekunden und erklärt, was unnötig Leistung kostet.</p></div><button class="btn primary" id="check" ${checking ? 'disabled' : ''}>${checking ? 'Wird geprüft …' : report ? 'Erneut prüfen' : 'Rechner prüfen'}</button></div>${tabs}`;
    if (!report) { el.innerHTML = head + `<div class="panel empty">${checking ? `Prozesse, Speicher, Laufwerk${win ? '' : ', Temperatur'} und Autostart werden geprüft. Das dauert etwa 6 Sekunden.` : 'Schließe nichts vorher: Gerade der normale Zustand ist aufschlussreich.'}</div>`; return; }
    const top = (k, f) => { const a = report.apps.filter(x => !x.self).sort((x, y) => y[k] - x[k]).slice(0, 6), m = Math.max(...a.map(x => x[k]), 1e-9); return a.map(x => `<tr><td>${esc(x.name)}</td><td style="width:42%"><div class="meter c-${k === 'cpu' ? 'cpu' : 'ram'}" data-tip="${esc(x.name)}: ${f(x[k])}"><i style="width:${x[k] / m * 100}%"></i></div></td><td class="r">${f(x[k])}</td></tr>`).join(''); };
    const deg = t => (t ? `, ${n(t)} °C` : ''), s = report.metrics.sensors || {}, d = report.facts.disk || {}, mods = ((report.facts.memory || {}).modules) || [];
    const parts = [d.used != null && ['Zustand der SSD', `${n(Math.max(0, 100 - d.used))} %${deg((s.disk || {}).temp || d.temp)}`], d.written > 0 && ['Auf die SSD geschrieben', `${bytes(d.written)}${d.hours ? ` in ${n(d.hours)} Betriebsstunden` : ''}`], d.used == null && d.rotating != null && ['Laufwerk', `${d.rotating ? 'Festplatte' : 'SSD'}${deg(d.temp)}`],
      s.fans && s.fans.length && ['Lüfter', Math.max(...s.fans) > 0 ? `${n(Math.max(...s.fans))} U/min` : 'stehen, der Rechner ist kühl genug'], mods.length && ['Speicherriegel', A.modules(mods)]].filter(Boolean).map(([t, x]) => `<div><dt>${t}</dt><dd>${x}</dd></div>`).join('');
    const m = report.metrics, mem = m.memory, f = report.facts, auto = f.autostart || [];
    el.innerHTML = head + findings(report.findings) + `<div class="comps gap"><div><h2>Größte Verbraucher: Prozessor</h2><p class="muted small" style="margin:2px 0 10px">Anteil am gesamten Prozessor</p><table>${top('cpu', pct)}</table></div><div><h2>Größte Verbraucher: Arbeitsspeicher</h2><p class="muted small" style="margin:2px 0 10px">${ram(mem.used)} von ${ram(mem.total)} belegt</p><table>${top('mem', ram)}</table></div></div>
      <h2 class="gap" style="margin-bottom:12px">Zustand</h2><div class="panel pad"><dl class="facts" style="margin:0"><div><dt>Prozessor</dt><dd>${pct(m.cpu)} ausgelastet${deg((s.cpu || {}).temp)}</dd></div>${(s.gpu || {}).temp ? `<div><dt>Grafik</dt><dd>${m.gpu && m.gpu.load != null ? `${pct(m.gpu.load)} ausgelastet` : ''}${deg(s.gpu.temp)}</dd></div>` : ''}<div><dt>Ausgelagert (Swap)</dt><dd>${ram(mem.swap)}</dd></div><div><dt>Freier Speicherplatz</dt><dd>${bytes(f.system.free)} von ${bytes(f.system.total)}</dd></div><div><dt>Läuft seit</dt><dd>${f.uptime > 86400 ? `${Math.floor(f.uptime / 86400)} Tagen` : time(f.uptime)}</dd></div>${f.battery ? `<div><dt>Akku</dt><dd>${pct(f.battery.health)} Kapazität, ${n(f.battery.cycles)} Zyklen${deg(s.batteryTemp)}</dd></div>` : ''}${parts}</dl></div>
      ${auto.length ? `<h2 class="gap" style="margin-bottom:8px">Startet automatisch mit</h2><table>${auto.map(a => `<tr><td>${esc(a.label)}${a.missing ? ' <span class="muted">Programm fehlt</span>' : ''}</td><td class="r">${a.file ? `<button class="btn quiet" style="padding:2px 8px" data-reveal="${esc(a.file)}">Zeigen</button>` : ''}</td></tr>`).join('')}</table>` : ''}`;
  };
  /** Letzte Sensorwerte, aber mit der mittleren Prozessortemperatur: Einzelne Kerne schießen auch im Leerlauf kurz nach oben */
  function calmest(seen) { if (!seen.length) return undefined; const x = seen[seen.length - 1], t = seen.map(s => (s.cpu || {}).temp).filter(Boolean).sort((a, b) => a - b); return t.length ? Object.assign({}, x, { cpu: Object.assign({}, x.cpu, { temp: t[Math.floor(t.length / 2)] }) }) : x; }
  async function check() {
    if (checking) return; checking = true; V.analysis(); g.TrackUI.hold(true); const seen = [];
    try {
      await call('processes'); const samples = [], ms = []; for (let i = 0; i < 4; i++) { await sleep(1300); samples.push(await call('processes')); if (g.Live.metrics) ms.push(g.Live.metrics); if (g.TrackUI.sensors) seen.push(g.TrackUI.sensors); }
      const facts = await call('facts'), metrics = Object.assign({}, ms[ms.length - 1] || { memory: {}, cpu: 0 }, { cpu: ms.reduce((s, x) => s + x.cpu, 0) / (ms.length || 1), sensors: calmest(seen) }), apps = A.average(samples, threads); report = { facts, metrics, apps, findings: A.system(facts, metrics, apps, threads, machine.platform) };
    } catch (e) { toast('Die Analyse ist fehlgeschlagen: ' + (e.message || e)); } finally { checking = false; g.TrackUI.hold(false); if ($('#v-analysis').classList.contains('on') && g.TrackUI.tab === 'check') V.analysis(); }
  }
  $('#v-analysis').addEventListener('click', e => { const b = e.target.closest('button'); if (!b) return; if (b.dataset.tab) { g.TrackUI.tab = b.dataset.tab; return V.analysis(); } if (g.TrackUI.tab === 'live') return; if (b.id === 'check') check(); if (b.dataset.f) act(report.findings[b.dataset.f]); if (b.dataset.reveal) call('reveal', { path: b.dataset.reveal }); });

  // ───────── Prozesse ─────────
  let sort = 'cpu', query = '', showSystem = false, groups = [], order = [], focusKey = null, down = false, loading = false; const openKeys = new Set(), icons = new Map();
  $('#v-processes').innerHTML = `<div class="head"><div><h1>Prozesse</h1><p>Alles, was gerade läuft, nach Programmen sortiert und erklärt.</p></div><button class="btn" id="am">${win ? 'Task-Manager' : 'Aktivitätsanzeige'} öffnen</button></div>
    <div class="tools"><input type="search" id="q" placeholder="Programm suchen" aria-label="Programm suchen"><label><input type="checkbox" id="sys"> Teile des Betriebssystems zeigen</label><span class="spacer"></span><span class="muted small num" id="sum"></span></div>
    <div class="panel procs"><div class="ph"><span></span><span>Programm</span><button data-sort="cpu">Prozessor</button><button data-sort="mem">Speicher</button><button data-sort="io" ${win ? 'title="Gelesene und geschriebene Daten pro Sekunde, auch aus dem Zwischenspeicher"' : ''}>${win ? 'Daten/s' : 'Laufwerk/s'}</button></div><div id="plist"></div></div>`;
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
      <div class="set"><div><h2>Updates</h2></div><div class="stack"><p id="upd">${esc(status || 'Benchly prüft beim Start selbst, ob es eine neue Version gibt.')}</p>${boot.prototype ? `<p class="muted">Das ist ein Prototyp zum Testen. Neue Prototypen baust du mit <span class="sel">scripts/${win ? 'build_windows.ps1' : 'prototype.sh'}</span>, alle anderen Nutzer bekommen erst das fertige Release.</p>` : ''}<div class="row"><button class="btn" id="updcheck">Nach Updates suchen</button><button class="btn quiet" id="news">Was ist neu?</button></div></div></div>
      <div class="set"><div><h2>USB-Stick</h2></div><div class="stack">${boot.portable && h.external ? `<p>Benchly läuft gerade von „${esc(h.name)}“ (${esc([h.format, usb(h.usbSpeed)].filter(Boolean).join(', '))}). Ergebnisse und Einstellungen bleiben auf dem Stick.</p>` : `<p>Kopiere Benchly auf einen Stick und starte es dann an jedem ${win ? 'Windows-PC' : 'Mac oder Windows-PC'} ohne Installation. Ergebnisse bleiben auf dem Stick.</p><div class="row">${ext.length ? ext.map(v => `<button class="btn" data-install="${esc(v.path)}">Auf „${esc(v.name)}“ kopieren</button>`).join('') : '<span class="muted">Kein externes Laufwerk angeschlossen.</span>'}<button class="btn quiet" id="rescan">Neu suchen</button></div>`}
        <ul><li><b>Platz:</b> mindestens 1 GB frei. Benchly selbst braucht unter 10 MB, ein Test des Sticks selbst vorübergehend etwa 600 MB.</li><li><b>Format:</b> ${win ? 'exFAT, wenn der Stick auch an Macs soll. Nur für Windows geht auch NTFS.' : 'exFAT, wenn der Stick auch an Windows-Rechner soll. Nur für Macs geht auch APFS. NTFS ist am Mac schreibgeschützt.'}</li><li><b>Anschluss:</b> USB 3 empfohlen. USB 2 funktioniert, startet aber langsamer.</li><li><b>Rechner:</b> ${win ? 'Windows 10 oder 11 (64 Bit). Mac- und Windows-Version dürfen im selben Ordner liegen und teilen sich die Ergebnisse.' : 'macOS 12 oder neuer mit Apple-Chip oder Intel, Windows 10 oder 11 (64 Bit). Die Windows-Version lädt Benchly beim Kopieren aus dem Internet.'}</li></ul></div></div>
      <div class="set"><div><h2>Gespeicherte Daten</h2></div><div class="stack"><p class="sel" style="overflow-wrap:anywhere">${esc(boot.dataDir || 'Demo-Modus: nichts wird gespeichert')}</p><div class="row"><button class="btn" id="data">Ordner öffnen</button></div></div></div>
      <div class="set"><div><h2>So wird bewertet</h2></div><div class="stack muted"><p>10.000 Punkte entsprechen dem Referenzrechner (${B.REFERENCE.name}). 5.000 Punkte heißt: halb so schnell.</p><p>Die Testdauer zählt nicht mit, weil Benchly die Leistung pro Sekunde misst. Nur wenn ein Rechner heiß wird und langsamer läuft, kann ein längerer Test niedriger ausfallen.</p><p>Die Gesamtwertung ist wie bei 3DMark ein gewichtetes harmonisches Mittel: Grafik 40 %, Prozessor 35 %, Laufwerk 15 %, Arbeitsspeicher 10 %. Eine einzelne Schwachstelle zieht die Wertung dadurch spürbar nach unten.</p><p>Grafiktests rechnen immer in 2560 × 1440 Bildpunkten, egal wie groß dein Bildschirm ist. So bleiben Ergebnisse vergleichbar.</p></div></div>
      <div class="set"><div><h2>Über</h2></div><div class="muted"><p>Benchly ${esc(g.UpdateFeature.currentVersion())}${boot.prototype ? ' Prototyp' : ''}${boot.build ? `, gebaut ${esc(boot.build)}` : ''}</p></div></div></div>`;
  };
  $('#v-settings').addEventListener('click', async e => {
    const b = e.target.closest('button'); if (!b) return; if (b.id === 'updcheck') g.UpdateFeature.check({ manual: true }); if (b.id === 'news') g.WhatsNew.show(true); if (b.id === 'data') call('openData'); if (b.id === 'rescan') V.settings();
    if (b.dataset.install) { const v = volumes.find(x => x.path === b.dataset.install); if (!await ask(`Benchly auf „${v.name}“ kopieren?`, `Benchly legt dort den Ordner „Benchly“ an${win ? '' : ', mit der Mac-Version und der aktuellen Windows-Version'}. Andere Dateien auf dem Laufwerk bleiben unberührt. Eine ältere Benchly-Kopie in diesem Ordner wird ersetzt.`, [{ value: 'y', label: 'Kopieren', kind: 'primary' }])) return; b.disabled = true; b.textContent = 'Wird kopiert …'; const r = await call('installToDrive', { volume: v.path }); toast(r.message); V.settings(); }
  });
})(window);
