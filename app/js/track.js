// Live-Werte: Messreihen sammeln und nach einer Aufzeichnung erklären, was gebremst hat. Nur Rechenregeln, die Anzeige steht in track-ui.js.
(function (g) {
  'use strict';
  const n = (x, d = 0) => Number(x).toLocaleString('de-DE', { minimumFractionDigits: d, maximumFractionDigits: d }), num = v => (typeof v === 'number' && isFinite(v) ? v : null), at = (o, ...k) => k.reduce((x, y) => (x == null ? x : x[y]), o);
  const UNIT = { '%': v => n(v) + ' %', '°C': v => n(v) + ' °C', GHz: v => n(v, 2) + ' GHz', W: v => n(v, v < 10 ? 1 : 0) + ' W', 'U/min': v => n(v) + ' U/min', 'MB/s': v => n(v, v < 10 && v > 0 ? 1 : 0) + ' MB/s' };
  const GROUPS = { cpu: 'Prozessor', gpu: 'Grafik', ram: 'Arbeitsspeicher', disk: 'Laufwerk', power: 'Strom und Kühlung' };
  const k = (f, x) => v => { const r = num(f(v)); return r == null ? null : r * x; };
  /** Angezeigte Messreihen. Fehlt ein Wert auf einem Rechner, blendet die Oberfläche die Zeile aus. */
  const SERIES = [
    { id: 'cpu_load', group: 'cpu', name: 'Auslastung', unit: '%', top: 100, get: k(m => m.cpu, 100), tip: 'Durchschnitt über alle Kerne.' },
    { id: 'cpu_temp', group: 'cpu', name: 'Temperatur', unit: '°C', get: m => num(at(m, 'sensors', 'cpu', 'temp')), tip: 'Der heißeste Kern. Kurze Spitzen sind normal, unter Volllast sind auch 90 bis 100 °C möglich.' },
    { id: 'cpu_clock', group: 'cpu', name: 'Takt', unit: 'GHz', get: k(m => at(m, 'sensors', 'cpu', 'clock'), 1e-9), tip: 'Tempo der schnellen Kerne, während sie arbeiten. Sinkt der Takt unter Last, bremst sich der Prozessor. Ein Strich heißt: Sie schlafen gerade.' },
    { id: 'cpu_power', group: 'cpu', name: 'Verbrauch', unit: 'W', get: m => num(at(m, 'sensors', 'cpu', 'power')), tip: 'Nur der Prozessor.' },
    { id: 'gpu_load', group: 'gpu', name: 'Auslastung', unit: '%', top: 100, get: k(m => at(m, 'gpu', 'load'), 100), tip: 'In Spielen sind 95 bis 100 % normal: Dann bestimmt die Grafik das Tempo.' },
    { id: 'gpu_temp', group: 'gpu', name: 'Temperatur', unit: '°C', get: m => num(at(m, 'sensors', 'gpu', 'temp')), tip: 'Unter Last sind 60 bis 80 °C üblich.' },
    { id: 'gpu_clock', group: 'gpu', name: 'Takt', unit: 'GHz', get: k(m => at(m, 'sensors', 'gpu', 'clock'), 1e-9), tip: 'Im Leerlauf niedrig, um Strom zu sparen.' },
    { id: 'gpu_power', group: 'gpu', name: 'Verbrauch', unit: 'W', get: m => num(at(m, 'sensors', 'gpu', 'power')), tip: 'Nur die Grafik.' },
    { id: 'gpu_fan', group: 'gpu', name: 'Lüfter', unit: 'U/min', get: m => num(at(m, 'sensors', 'gpu', 'fan')), tip: 'Lüfter der Grafikkarte.' },
    { id: 'ram_used', group: 'ram', name: 'Belegt', unit: '%', top: 100, get: m => { const x = m.memory || {}; return x.total ? x.used / x.total * 100 : null; }, tip: 'Ein hoher Wert allein ist kein Problem. Entscheidend ist, ob das System auslagern muss.' },
    { id: 'disk_read', group: 'disk', name: 'Lesen', unit: 'MB/s', get: k(m => at(m, 'sensors', 'disk', 'read'), 1e-6), tip: 'Was gerade vom Laufwerk des Systems geladen wird.' },
    { id: 'disk_write', group: 'disk', name: 'Schreiben', unit: 'MB/s', get: k(m => at(m, 'sensors', 'disk', 'written'), 1e-6), tip: 'Was gerade auf das Laufwerk des Systems gespeichert wird.' },
    { id: 'disk_busy', group: 'disk', name: 'Auslastung', unit: '%', top: 100, get: k(m => at(m, 'sensors', 'disk', 'busy'), 100), tip: 'Anteil der Zeit, in der das Laufwerk beschäftigt war. Dauerhaft 100 % machen den ganzen Rechner zäh.' },
    { id: 'disk_temp', group: 'disk', name: 'Temperatur', unit: '°C', get: m => num(at(m, 'sensors', 'disk', 'temp')), tip: 'SSDs bremsen sich meist ab etwa 70 °C.' },
    { id: 'power', group: 'power', name: 'Ganzer Rechner', unit: 'W', get: m => num(at(m, 'sensors', 'power')), tip: 'Stromverbrauch des gesamten Rechners. Unter Windows nur im Akkubetrieb messbar.' },
    { id: 'fan', group: 'power', name: 'Lüfter', unit: 'U/min', get: m => { const f = at(m, 'sensors', 'fans'); return f && f.length ? Math.max(...f) : null; }, tip: 'Der schnellste Lüfter. 0 heißt: Er steht, weil der Rechner kühl genug ist.' },
    { id: 'zone', group: 'power', name: 'Temperatur im Gerät', unit: '°C', get: m => num(at(m, 'sensors', 'zone')), tip: 'Fühler auf der Hauptplatine. Wo er sitzt, legt der Hersteller fest.' },
    { id: 'battery_temp', group: 'power', name: 'Akkutemperatur', unit: '°C', get: m => num(at(m, 'sensors', 'batteryTemp')), tip: 'Dauerhaft über 40 °C lässt den Akku schneller altern.' }
  ];
  /** Zusätzliche Reihen nur für die Auswertung */
  const HIDDEN = { core: m => (m.cores && m.cores.length ? Math.max(...m.cores) * 100 : null), thermal: m => num(m.thermal), limit: k(m => at(m, 'sensors', 'cpu', 'limit'), 100), gpu_hot: m => (at(m, 'sensors', 'gpu', 'hot') == null ? null : +m.sensors.gpu.hot), pressure: m => num(at(m, 'memory', 'pressure')), battery: m => (at(m, 'sensors', 'onBattery') == null ? null : +m.sensors.onBattery) };
  const byId = Object.fromEntries(SERIES.map(s => [s.id, s])), LIMIT = 12 * 3600;      // nach zwölf Stunden ist Schluss, damit der Speicher nicht volläuft

  // ───────── Sammeln ─────────
  const create = () => ({ start: null, t: [], v: Object.fromEntries([...SERIES.map(s => s.id), ...Object.keys(HIDDEN)].map(id => [id, []])), warn: {}, apps: new Map(), appSamples: 0 });
  function add(r, m, now) {
    if (r.start == null) r.start = now; r.t.push((now - r.start) / 1000);
    for (const s of SERIES) r.v[s.id].push(s.get(m)); for (const id in HIDDEN) r.v[id].push(HIDDEN[id](m));
    const g1 = at(m, 'sensors', 'gpu', 'warn'), d1 = at(m, 'sensors', 'disk', 'warn'); if (g1) r.warn.gpu = g1; if (d1) r.warn.disk = d1; return r.t.length < LIMIT;
  }
  /** Programme mitzählen, damit die Auswertung den Verursacher nennen kann. `groups` kommt aus Analysis.group. */
  function addApps(r, groups) {
    r.appSamples++;
    for (const e of groups) { if (e.self) continue; let a = r.apps.get(e.key); if (!a) r.apps.set(e.key, a = { key: e.key, name: e.name, system: e.system, cpu: 0, mem: 0 }); a.cpu += e.cpu; a.mem = Math.max(a.mem, e.mem); }
  }
  const topApps = (r, by = 'cpu', count = 6) => [...r.apps.values()].map(a => Object.assign({}, a, { cpu: a.cpu / (r.appSamples || 1) })).sort((a, b) => b[by] - a[by]).slice(0, count);

  const has = (r, id) => r.v[id].some(x => x != null), latest = (r, id) => { const a = r.v[id]; return a.length ? a[a.length - 1] : null; };
  const duration = r => (r.t.length ? r.t[r.t.length - 1] - r.t[0] : 0);
  function stats(r, id) { let min = Infinity, max = -Infinity, sum = 0, c = 0; for (const x of r.v[id]) if (x != null) { if (x < min) min = x; if (x > max) max = x; sum += x; c++; } return c ? { min, max, avg: sum / c, count: c } : null; }
  /** Auf höchstens `count` Punkte verdichten. Gibt je Abschnitt den Mittelwert, bei `peak` den höchsten Wert. */
  function thin(r, id, count, peak) {
    const a = r.v[id], step = Math.max(1, a.length / count), out = [];
    for (let i = 0; i < a.length; i += step) { const p = a.slice(Math.floor(i), Math.max(Math.floor(i) + 1, Math.floor(i + step))).filter(x => x != null); out.push(p.length ? (peak ? Math.max(...p) : p.reduce((x, y) => x + y, 0) / p.length) : null); }
    return out;
  }

  // ───────── Bewerten ─────────
  const HOT = { cpu: 95, gpu: 85, disk: 70, hdd: 55, battery: 45 };
  const limits = (warn = {}, rotating) => ({ gpu: warn.gpu || HOT.gpu, disk: warn.disk || (rotating ? HOT.hdd : HOT.disk) });
  /** Einordnung eines einzelnen Werts für die Live-Ansicht: {level, text} oder null */
  function judge(id, v, ctx = {}) {
    if (v == null) return null; const l = limits(ctx.warn, ctx.rotating), grade = (warm, hot) => (v >= hot ? { level: 'warning', text: 'heiß' } : v >= warm ? { level: 'info', text: 'warm' } : { level: 'good', text: 'normal' });
    return id === 'cpu_temp' ? grade(80, HOT.cpu) : id === 'gpu_temp' ? grade(l.gpu - 8, l.gpu) : id === 'disk_temp' ? grade(l.disk - 10, l.disk) : id === 'battery_temp' ? grade(38, HOT.battery) : id === 'ram_used' && ctx.pressure ? (ctx.pressure >= 4 ? { level: 'critical', text: 'voll' } : ctx.pressure === 2 ? { level: 'warning', text: 'knapp' } : { level: 'good', text: 'normal' }) : null;
  }

  const pct = x => (x > 0 && x < .01 ? 'unter 1 %' : n(x * 100) + ' %'), ORDER = { critical: 0, warning: 1, info: 2, good: 3 };
  const span = s => (s < 90 ? `${Math.max(1, Math.round(s))} Sekunden` : s < 5400 ? `${Math.round(s / 60)} Minuten` : `${n(s / 3600, 1)} Stunden`);
  const part = x => (x > .985 ? 'die ganze Zeit' : `${pct(x)} der Zeit`);
  function hours(h) { if (h < .95) return `${Math.max(5, Math.round(h * 12) * 5)} Minuten`; const x = Math.round(h * 2) / 2; return x === 1 ? 'eine Stunde' : `${n(x, x % 1 ? 1 : 0)} Stunden`; }
  /** Aufzeichnung → verständliche Hinweise. ctx: {facts} aus dem Befehl „facts“ */
  function evaluate(r, ctx = {}) {
    const out = [], add = (level, title, text, advice, action) => out.push({ level, title, text, advice, action }), v = r.v, len = r.t.length, secs = duration(r), per = len > 1 ? secs / (len - 1) : 1, facts = ctx.facts || {}, l = limits(r.warn, at(facts, 'disk', 'rotating'));
    const share = (id, f) => { let hit = 0, c = 0; for (const x of v[id]) if (x != null) { c++; if (f(x)) hit++; } return c ? hit / c : 0; }, time = (id, f) => share(id, f) * secs;
    if (len < 10) return [{ level: 'info', title: 'Zu kurz für eine Auswertung', text: 'Benchly braucht mindestens zehn Sekunden.', advice: 'Starte die Aufzeichnung, bevor du ein Spiel oder ein Programm öffnest, und beende sie erst danach.' }];
    const main = topApps(r).find(a => !a.system && a.cpu > .05), blame = main ? { app: main.key, label: `${main.name.length > 18 ? 'Programm' : main.name} ansehen` } : undefined;

    // Gebremst: Der Rechner hat seine Leistung selbst verringert
    const heat = time('thermal', x => x >= 2), hotGpu = time('gpu_hot', x => x > 0), capped = share('limit', x => x < 98);
    if (heat >= 3) add('warning', 'Der Rechner hat wegen Hitze gebremst', `Das System hat die Leistung ${part(heat / secs)} verringert, zusammen ${span(heat)}.`, 'Lüftungsschlitze freihalten und den Rechner auf eine harte Unterlage stellen. Hilft das nicht, sitzt oft Staub im Lüfter.');
    if (hotGpu >= 3) add('warning', 'Die Grafikkarte hat wegen Hitze gebremst', `Sie lief ${part(hotGpu / secs)} langsamer als möglich, bei bis zu ${n((stats(r, 'gpu_temp') || { max: 0 }).max)} °C.`, 'Gehäuselüfter und Staubfilter prüfen. Eine Begrenzung der Bildrate senkt die Wärme sofort.');
    if (capped > .05) add('info', 'Der Prozessor durfte nicht mit voller Leistung laufen', `Windows hat ihn ${part(capped)} begrenzt.`, share('battery', x => x > 0) > .5 ? 'Im Akkubetrieb ist das normal. Mit Netzteil läuft er schneller.' : 'Ursache ist meist Wärme oder ein sparsamer Energiemodus. Prüfe den Energiemodus in den Einstellungen unter „System → Netzbetrieb“.');
    const busy = v.cpu_load.map((x, i) => (x >= 80 && v.cpu_clock[i] != null ? v.cpu_clock[i] : null)).filter(x => x != null), third = Math.floor(busy.length / 3), mean = a => a.reduce((x, y) => x + y, 0) / a.length;
    if (busy.length >= 60 && heat < 3) { const from = mean(busy.slice(0, third)), to = mean(busy.slice(-third)), lost = 1 - to / from; if (lost > .1) add('warning', 'Der Prozessor wurde unter Last langsamer', `Der Takt sank von ${n(from, 1)} auf ${n(to, 1)} GHz, das sind ${pct(lost)} weniger.`, 'Meist reicht die Kühlung für lange Last nicht aus. Bei dünnen Notebooks ist das normal.'); }

    // Temperaturen
    const cpuHot = share('cpu_temp', x => x >= HOT.cpu), cpu = stats(r, 'cpu_temp'), fan = stats(r, 'fan');
    if (cpuHot * secs >= 60 && cpuHot > .2) {
      const still = fan && v.cpu_temp.every((x, i) => x == null || x < HOT.cpu || !v.fan[i]);
      if (still) add('warning', 'Sehr heiß, aber der Lüfter stand', `Der Prozessor lag ${span(cpuHot * secs)} über ${HOT.cpu} °C, ohne dass sich ein Lüfter gedreht hat.`, 'Starte den Rechner neu. Bleibt der Lüfter stehen, ist er möglicherweise defekt.');
      else add(heat >= 3 ? 'warning' : 'info', 'Der Prozessor lief lange sehr heiß', `Bis zu ${n(cpu.max)} °C, ${part(cpuHot)} über ${HOT.cpu} °C.`, heat >= 3 ? '' : 'Gebremst hat er dabei nicht. Unter Volllast ist das erlaubt, freie Lüftungsschlitze helfen trotzdem.');
    }
    const calm = v.cpu_temp.filter((x, i) => x != null && v.cpu_load[i] < 10 && !(v.gpu_load[i] >= 10)); if (calm.length * per >= 60) { const s = calm.sort((a, b) => a - b), mid = s[Math.floor(s.length / 2)]; if (mid >= 70) add('warning', 'Schon ohne Last ungewöhnlich warm', `Bei kaum Auslastung lag der Prozessor meist bei ${n(mid)} °C.`, 'Häufig verstopft Staub den Lüfter, oder der Rechner bekommt zu wenig Luft.'); }
    const gpu = stats(r, 'gpu_temp'), gpuHot = share('gpu_temp', x => x >= l.gpu); if (gpu && hotGpu < 3 && gpuHot * secs >= 20 && gpuHot > .1) add('warning', 'Die Grafik wurde sehr heiß', `Bis zu ${n(gpu.max)} °C, ${part(gpuHot)} über ${n(l.gpu)} °C.`, 'Sorge für mehr Luft im Gehäuse oder begrenze die Bildrate.');
    const disk = stats(r, 'disk_temp'), diskHot = share('disk_temp', x => x >= l.disk); if (disk && diskHot * secs >= 20) add('warning', 'Das Laufwerk wurde zu heiß', `Bis zu ${n(disk.max)} °C. Ab etwa ${n(l.disk)} °C bremst es sich zum Schutz.`, 'Bei Desktop-PCs hilft ein Kühlkörper auf der SSD, bei Notebooks eine kühlere Umgebung.');
    const cell = stats(r, 'battery_temp'); if (cell && share('battery_temp', x => x >= HOT.battery) * secs >= 60) add('warning', 'Der Akku wurde sehr warm', `Bis zu ${n(cell.max)} °C. Das lässt ihn schneller altern.`, 'Bei langer Last nicht auf weichen Unterlagen betreiben und nicht gleichzeitig laden.');

    // Engpass: Welcher Teil hat das Tempo bestimmt?
    const full = time('pressure', x => x >= 4), tight = share('pressure', x => x >= 2), hog = topApps(r, 'mem').find(a => !a.system);
    if (full >= 3) add('critical', 'Der Arbeitsspeicher war voll', `Zusammen ${span(full)} lang musste das System auf das langsame Laufwerk ausweichen.`, hog ? `Am meisten belegte „${hog.name}“. Schließe, was du nicht brauchst.` : 'Schließe Programme, die du nicht brauchst.', { view: 'processes', sort: 'mem', label: 'Verbraucher zeigen' });
    else if (tight > .2) add('warning', 'Der Arbeitsspeicher war knapp', `Er war ${part(tight)} am Limit.`, hog ? `Am meisten belegte „${hog.name}“.` : '', { view: 'processes', sort: 'mem', label: 'Verbraucher zeigen' });
    const diskFull = share('disk_busy', x => x >= 95); if (diskFull > .2) add('warning', 'Das Laufwerk war der Engpass', `Es war ${part(diskFull)} voll beschäftigt. Alles andere musste warten.`, at(facts, 'disk', 'rotating') ? 'Eine SSD statt der Festplatte macht hier den größten Unterschied.' : 'Prüfe, ob gerade ein Update, eine Sicherung oder ein Virenscan läuft.');
    const gpuFull = share('gpu_load', x => x >= 95), cpuFull = share('cpu_load', x => x >= 90), coreOnly = v.core.filter((x, i) => x >= 97 && v.cpu_load[i] < 70 && !(v.gpu_load[i] >= 80)).length / len;
    if (gpuFull > .4) add('info', 'Die Grafik hat das Tempo bestimmt', `Sie war ${part(gpuFull)} voll ausgelastet.`, 'In Spielen ist das normal. Mehr Bilder pro Sekunde bringen eine niedrigere Auflösung oder weniger Details.');
    if (cpuFull > .3) add('info', 'Der Prozessor war am Anschlag', `Alle Kerne zusammen waren ${part(cpuFull)} fast voll ausgelastet.`, main ? `Am meisten brauchte „${main.name}“ mit im Schnitt ${pct(main.cpu)} des gesamten Prozessors.` : '', blame);
    else if (coreOnly > .4 && gpuFull <= .4) add('info', 'Ein einzelner Kern hat das Tempo bestimmt', `Ein Kern war ${part(coreOnly)} voll ausgelastet, während die übrigen Luft hatten.`, 'Viele Programme und Spiele nutzen vor allem einen Kern. Schließe andere Programme, damit er frei bleibt.', blame);

    // Akkulaufzeit bei dieser Nutzung
    const watts = v.power.filter((x, i) => x != null && v.battery[i]), wh = at(facts, 'battery', 'wattHours');
    if (watts.length * per >= 60 && wh) { const w = mean(watts), h = wh / w; add('info', `Bei dieser Nutzung hält der Akku etwa ${hours(h)}`, `Der Rechner brauchte im Schnitt ${n(w, 1)} W. Voll geladen speichert der Akku rund ${n(wh)} Wh.`, ''); }

    const bad = out.some(f => f.level === 'critical' || f.level === 'warning'), known = has(r, 'thermal') || has(r, 'cpu_temp') || has(r, 'gpu_temp');
    if (!bad) add('good', out.length ? 'Keine Probleme gefunden' : 'Nichts hat den Rechner ausgebremst', known ? 'Keine Drosselung, keine Überhitzung und genug Arbeitsspeicher.' : 'Arbeitsspeicher und Laufwerk hatten genug Reserven. Temperaturen lassen sich auf diesem Rechner nicht messen.', '');
    return out.sort((a, b) => ORDER[a.level] - ORDER[b.level]);
  }

  /** Alle Messwerte als Tabelle für Excel oder Numbers: Semikolon und Dezimalkomma wie im Deutschen üblich */
  function csv(r) {
    const cols = SERIES.filter(s => has(r, s.id)), cell = x => (x == null ? '' : String(+x.toFixed(3)).replace('.', ','));
    return '\ufeff' + [['Sekunden', ...cols.map(s => `${GROUPS[s.group]} ${s.name} (${s.unit})`)], ...r.t.map((t, i) => [cell(t), ...cols.map(s => cell(r.v[s.id][i]))])].map(z => z.join(';')).join('\r\n') + '\r\n';
  }

  g.Track = { span, SERIES, GROUPS, byId, create, add, addApps, topApps, has, latest, duration, stats, thin, judge, evaluate, csv, show: (id, v) => (v == null ? '–' : UNIT[byId[id].unit](v)) };
  if (typeof module !== 'undefined') module.exports = g.Track;
})(typeof window !== 'undefined' ? window : globalThis);
