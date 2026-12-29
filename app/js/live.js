// Testablauf und Live-Ansicht
(function (g) {
  'use strict';
  const { $, n, val, pct, bytes, ram, time, icon, color, line } = g.UI, B = g.Bench, pc = g.Bridge.boot.machine || {}, sleep = ms => new Promise(r => setTimeout(r, ms));
  let active = null, metrics = null, last = null;
  g.Live = { get running() { return !!active; }, get metrics() { return metrics; }, run, stress, cancel };

  function cancel() { if (!active || active.cancelled) return; active.cancelled = true; $('#l-phase').textContent = 'Wird beendet …'; g.Bridge.call('cancelTest'); }
  $('#l-cancel').onclick = cancel; document.addEventListener('keydown', e => { if (e.key === 'Escape' && active) { e.preventDefault(); cancel(); } });

  g.Bridge.on('metrics', m => { metrics = m; if (active) { active.metrics.push(m); panel(); } });
  g.Bridge.on('live', d => {
    if (!active || !active.step || d.id !== active.step.id) return; last = d;
    if (d.progress > 0 && d.current > 0) active.history.push(d.current);
    active.p = d.progress;
  });

  function open(plan, title) {
    $('#live').hidden = false; $('#app').inert = true; document.body.classList.add('live');
    $('#l-panel').innerHTML = `<div class="m"><div><span id="p-title">Verlauf</span><b id="p-avg"></b></div><canvas id="p-line"></canvas></div>
      <div class="m c-cpu"><div><span>Prozessor</span><b id="p-cpu">–</b></div><div class="cores" id="p-cores"></div></div>
      <div class="m c-gpu"><div><span>Grafik</span><b id="p-gpu">–</b></div><div class="meter"><i id="p-gpu-m"></i></div></div>
      <div class="m c-ram"><div><span>Arbeitsspeicher</span><b id="p-ram">–</b></div><div class="meter"><i id="p-ram-m"></i></div></div>
      <div class="m"><div><span>Temperatur</span><b id="p-temp">–</b></div></div><div class="m" id="p-data" hidden><div><span id="p-data-l">Daten</span><b id="p-data-v"></b></div></div>`;
    $('#l-track').innerHTML = plan.map(s => `<i class="c-${B.byId[s.id].comp}" style="flex:${B.byId[s.id].fixed ? 3 : s.seconds}"></i>`).join(''); $('#l-phase').textContent = title; panel();
  }
  function close() { $('#live').hidden = true; $('#app').inert = false; document.body.classList.remove('stage', 'live'); active = null; last = null; }

  function panel() {
    if (!metrics || !$('#p-cpu')) return; const m = metrics, mem = m.memory || {};
    $('#p-cpu').textContent = pct(m.cpu); const c = $('#p-cores'); if (c.children.length !== m.cores.length) c.innerHTML = m.cores.map(() => '<i></i>').join(''); m.cores.forEach((v, i) => c.children[i].style.setProperty('--v', v));
    $('#p-gpu').textContent = m.gpu && m.gpu.load != null ? pct(m.gpu.load) : 'nicht messbar'; $('#p-gpu-m').style.width = ((m.gpu && m.gpu.load) || 0) * 100 + '%';
    $('#p-ram').textContent = `${ram(mem.used)} von ${ram(mem.total)}`; $('#p-ram-m').style.width = mem.used / mem.total * 100 + '%'; $('#p-temp').textContent = m.thermal == null ? 'nicht messbar' : ['normal', 'leicht erhöht', 'hoch, Leistung gedrosselt', 'kritisch'][m.thermal] || 'normal';
  }

  function frame(now) {
    if (!active) return; const s = active.step;
    if (s && last) {
      const t = B.byId[s.id], fps = t.unit === 'FPS', measuring = last.progress > 0;
      $('#l-value').textContent = measuring ? val(last.current) : '–'; $('#l-unit').textContent = t.unit;
      $('#l-sub').textContent = measuring ? `Durchschnitt ${val(last.average)} ${t.unit}` + (fps && last.frameMs ? `  ·  ${n(last.frameMs, 1)} ms pro Bild` : '') + (t.cores ? `  ·  ${last.threads === 1 ? '1 Kern' : last.threads + (pc.cores < pc.threads ? ' Threads' : ' Kerne')}` : '') : 'Aufwärmen …';
      $('#p-title').textContent = `Verlauf (${t.unit})`; if (now - (active.drawn || 0) > 90) { active.drawn = now; line($('#p-line'), active.history.slice(-240), { color: color(t.comp) }); }
      if (t.comp === 'disk') { $('#p-data').hidden = false; $('#p-data-l').textContent = 'Gelesen / geschrieben'; $('#p-data-v').textContent = `${bytes(active.read + (last.bytesRead || 0))} / ${bytes(active.written + (last.bytesWritten || 0))}`; }
      $('#l-track').children[active.i].style.setProperty('--p', active.p || 0);
      const rest = B.duration(active.plan.slice(active.i + 1)) + (1 - (active.p || 0)) * (t.fixed ? 3 : s.seconds); if (!active.cancelled) $('#l-left').textContent = `noch etwa ${time(rest)}`;
      if (!t.stage && now - (active.mosaic || 0) > 33) { active.mosaic = now; mosaic(t.comp, active.p || 0, now); }
    }
    requestAnimationFrame(frame);
  }

  // Splitter-Mosaik für Tests ohne eigenes Bild: Jede gefüllte Kachel steht für erledigte Arbeit
  function mosaic(comp, p, now) {
    const cv = $('#mosaic'), w = innerWidth, h = innerHeight; if (cv.width !== w || cv.height !== h) { cv.width = w; cv.height = h; }
    const c = cv.getContext('2d'), s = 46, cols = Math.ceil(w / s) + 1, rows = Math.ceil(h / s) + 1; c.fillStyle = color('bg'); c.fillRect(0, 0, w, h); c.fillStyle = color(comp);
    for (let y = 0; y < rows; y++) for (let x = 0; x < cols; x++) for (let k = 0; k < 2; k++) {
      const r = Math.abs(Math.sin((x * 127.1 + y * 311.7 + k * 74.7)) * 43758.5453) % 1, done = r < p, wave = Math.max(0, Math.sin(now / 420 + r * 40 + x * .35 - y * .22));
      c.globalAlpha = done ? .16 + .34 * wave * wave : .035 + .05 * wave * wave; const X = x * s, Y = y * s, q = 1.5; c.beginPath();
      if (k) { c.moveTo(X + q, Y + q); c.lineTo(X + s - q * 2, Y + q); c.lineTo(X + q, Y + s - q * 2); } else { c.moveTo(X + s - q, Y + q * 2); c.lineTo(X + s - q, Y + s - q); c.lineTo(X + q * 2, Y + s - q); } c.fill();
    }
    c.globalAlpha = 1;
  }

  async function step(plan, i, opts) {
    const s = plan[i], t = B.byId[s.id]; Object.assign(active, { step: s, i, history: [], p: 0 }); last = null;
    document.body.classList.toggle('stage', !!t.stage && g.Bridge.native);
    $('#l-step').innerHTML = `<span class="c-${t.comp}" style="display:flex">${icon(t.comp)}</span>${opts.label || B.COMPONENTS[t.comp].name}  ·  Test ${i + 1} von ${plan.length}`; $('#l-name').textContent = t.name + (t.cores ? (s.single ? ' (ein Kern)' : ' (alle Kerne)') : ''); $('#l-desc').textContent = t.desc; $('#l-value').textContent = '–'; $('#l-sub').textContent = 'Wird vorbereitet …';
    const r = await g.Bridge.call('startTest', { id: s.id, threads: s.threads, seconds: s.seconds, volume: opts.volume || '/', fileMB: opts.fileMB || 1024 });
    const h = active.history, k = Math.max(1, Math.ceil(h.length / 120)), thin = []; for (let j = 0; j < h.length; j += k) { const a = h.slice(j, j + k); thin.push(+(a.reduce((x, y) => x + y, 0) / a.length).toPrecision(5)); }
    active.read += r.bytesRead || 0; active.written += r.bytesWritten || 0; $('#l-track').children[i].style.setProperty('--p', r.ok ? 1 : active.p);
    return Object.assign(r, { id: s.id, single: !!s.single, history: thin, drop: g.Analysis.drop(thin), full: h });
  }

  async function begin(plan, title) {
    active = { plan, metrics: [], history: [], read: 0, written: 0, i: 0 }; open(plan, title); requestAnimationFrame(frame);
    await g.Bridge.call('session', { on: true });
    $('#l-name').textContent = 'Einen Moment …'; $('#l-desc').textContent = 'Benchly misst kurz, was im Hintergrund läuft.'; $('#l-step').textContent = 'Vorbereitung'; $('#l-value').textContent = ''; $('#l-unit').textContent = ''; $('#l-sub').textContent = '';
    const facts = await g.Bridge.call('facts'); active.metrics = []; await sleep(1700);
    const m = active.metrics.map(x => x.cpu); return { idleCpu: m.length ? m.reduce((a, b) => a + b, 0) / m.length : 0, battery: facts.battery, lowPower: facts.lowPower };
  }

  /** Führt den Plan aus. → fertiges Ergebnis oder null bei Abbruch */
  async function run(plan, opts) {
    if (active || !plan.length) return null;
    const now = new Date(), pad = x => String(x).padStart(2, '0'); let conditions, items = [], thermal = 0;
    try {
      conditions = await begin(plan, opts.title || 'Benchmark');
      for (let i = 0; i < plan.length && !active.cancelled; i++) { const r = await step(plan, i, opts); delete r.full; if (r.cancelled) { active.cancelled = true; break; }      // auch wenn die Hülle abbricht, etwa beim Schließen: nichts Halbes speichern
        items.push(r); thermal = Math.max(thermal, (metrics && metrics.thermal) || 0); if (i < plan.length - 1) await sleep(350); }
      if (active.cancelled) return null;
      if (!metrics || metrics.thermal != null) conditions.thermalEnd = thermal; const boot = g.Bridge.boot, sum = k => items.reduce((s, x) => s + (x[k] || 0), 0), disk = plan.some(s => /^disk/.test(s.id));
      const run = { id: `${now.getFullYear()}-${pad(now.getMonth() + 1)}-${pad(now.getDate())}_${pad(now.getHours())}-${pad(now.getMinutes())}-${pad(now.getSeconds())}`, date: now.toISOString(), title: opts.title || 'Benchmark', kind: opts.kind, version: g.UpdateFeature.currentVersion(), demo: !g.Bridge.native || undefined, machine: boot.machine || g.Demo.info, conditions, items,
        drive: disk ? opts.drive : undefined, data: { read: sum('bytesRead'), written: sum('bytesWritten'), deviceRead: sum('deviceRead'), deviceWritten: sum('deviceWritten') } };
      run.score = B.score(items, run.kind); run.findings = g.Analysis.benchmark(run, B);
      const s = metrics && metrics.stick; if (s) run.stick = { name: (boot.homeDrive || {}).name, read: s.read, written: s.written };
      await g.Bridge.call('saveResult', { id: run.id, data: run }); return run;
    } finally { await g.Bridge.call('session', { on: false }); close(); }
  }

  /** Dauertest: eine Szene minutenlang, danach Stabilität in Prozent */
  async function stress(id, seconds) {
    if (active) return null; const plan = [{ id, threads: 0, seconds }];
    try { await begin(plan, 'Dauertest'); if (active.cancelled) return null; const r = await step(plan, 0, {}); if (r.cancelled || !r.ok) return r.ok ? null : r; return Object.assign(r, { stability: g.Analysis.stability(r.full, Math.max(6, Math.round(seconds / 10))), thermal: metrics ? metrics.thermal : 0, seconds }); }
    finally { await g.Bridge.call('session', { on: false }); close(); }
  }
})(window);
