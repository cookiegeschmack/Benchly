// Ergebnisse von anderen Geräten übernehmen: prüfen, Doppelte erkennen, nach Geräten ordnen.
// Reine Logik ohne Oberfläche, wird von scripts/test_web.mjs geprüft.
(function (g) {
  'use strict';
  const B = g.Bench || require('./tests.js');
  const num = (x, max = 1e18) => (typeof x === 'number' && isFinite(x) && x >= 0 && x <= max ? x : undefined), str = (x, n) => (typeof x === 'string' && x.trim() ? x.trim().slice(0, n) : undefined), bool = x => (typeof x === 'boolean' ? x : undefined);
  const pick = (o, spec) => { const r = {}; if (o && typeof o === 'object') for (const k in spec) { const v = spec[k](o[k]); if (v !== undefined) r[k] = v; } return r; };
  const S = n => x => str(x, n), ID = /^\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}(-\d{1,3})?$/;

  /** Fremde Datei auf bekannte Felder reduzieren. Der Stick war an anderen Rechnern, deshalb wird nichts ungeprüft übernommen. → Ergebnis oder null */
  function clean(raw) {
    if (!raw || typeof raw !== 'object' || raw.demo || !ID.test(raw.id) || !Array.isArray(raw.items) || typeof raw.date !== 'string') return null;
    const t = Date.parse(raw.date); if (!(t > Date.UTC(2026, 0, 1) && t < Date.now() + 7 * 864e5)) return null;
    const seen = new Set(), items = [];
    for (const x of raw.items.slice(0, 60)) {
      if (!x || !Object.prototype.hasOwnProperty.call(B.byId, x.id)) continue; const k = x.id + !!x.single; if (seen.has(k)) continue; seen.add(k);
      const i = pick(x, { value: num, low1: num, min: num, max: num, frames: num, elapsed: num, threads: num, drop: v => num(v, 1), bytesRead: num, bytesWritten: num, deviceRead: num, deviceWritten: num, ok: bool, error: S(300), verified: v => ([-1, 0, 1].includes(v) ? v : undefined) });
      i.id = x.id; i.single = !!x.single; i.unit = B.byId[x.id].unit; i.ok = !!i.ok && i.value > 0; if (Array.isArray(x.history)) i.history = x.history.slice(0, 200).filter(v => num(v) !== undefined); items.push(i);
    }
    if (!items.some(i => i.ok)) return null;
    const machine = pick(raw.machine, { platform: v => (v === 'win' ? 'win' : 'mac'), model: S(60), modelName: S(60), name: S(80), device: v => (/^[0-9a-f]{12}$/.test(v) ? v : undefined), cpu: S(80), gpu: S(80), gpuMemory: num, gpuDriver: S(40), os: S(60), ram: num, threads: num, cores: num, perfCores: num, effCores: num });
    if (!machine.cpu || !machine.ram) return null;
    const r = { id: raw.id, date: new Date(t).toISOString(), title: str(raw.title, 60) || 'Benchmark', version: str(raw.version, 20) || '', machine, items, conditions: pick(raw.conditions, { idleCpu: v => num(v, 1), lowPower: bool, thermalEnd: v => num(v, 3) }), data: pick(raw.data, { read: num, written: num, deviceRead: num, deviceWritten: num }) };
    const bat = raw.conditions && raw.conditions.battery; if (bat && typeof bat === 'object') r.conditions.battery = { plugged: !!bat.plugged };
    if (raw.drive && typeof raw.drive === 'object') r.drive = pick(raw.drive, { name: S(80), model: S(80), bus: S(40), format: S(60), total: num, free: num, external: bool, isUSB: bool, usbSpeed: num });
    if (raw.stick && typeof raw.stick === 'object') r.stick = pick(raw.stick, { name: S(80), read: num, written: num });
    if (raw.kind === 'stick') r.kind = 'stick'; r.score = B.score(items, r.kind); r.findings = []; return r;
  }

  /** Inhaltlicher Fingerabdruck: Zeitpunkt, Gerät und Messwerte. Unabhängig vom Dateinamen, erkennt also auch umbenannte Kopien. */
  const key = r => [Date.parse(r.date), r.machine.cpu, r.machine.model || '', r.machine.ram, ...r.items.map(i => `${i.id}${i.single ? '1' : ''}:${i.ok ? Number(i.value).toPrecision(6) : 'x'}`).sort()].join('|');

  const type = m => [m.cpu, m.model || '', m.ram].join('|');
  /** Ergebnisse nach Geräten ordnen. Ältere ohne Gerätekennung zählen zum einzigen passenden Gerät, sonst bilden sie eine eigene Gruppe. */
  function devices(results, own) {
    const ids = new Map(), note = m => { if (m && m.device) { const s = ids.get(type(m)) || new Set(); s.add(m.device); ids.set(type(m), s); } }; note(own); results.forEach(r => note(r.machine));
    const keyOf = m => { const s = ids.get(type(m)); return m.device || (s && s.size === 1 ? [...s][0] : type(m)); }, map = new Map(), mine = own && own.cpu ? keyOf(own) : null;
    for (const r of results) { const k = keyOf(r.machine); let d = map.get(k); if (!d) map.set(k, d = { key: k, results: [], own: k === mine }); d.results.push(r); }
    for (const d of map.values()) {
      d.results.sort((a, b) => Date.parse(b.date) - Date.parse(a.date)); const m = d.machine = Object.assign({}, d.own ? { name: own.name, modelName: own.modelName } : {}, ...d.results.map(r => r.machine).reverse());
      d.name = m.name || [m.modelName || (m.platform === 'win' ? 'Windows-PC' : 'Mac'), m.cpu].join(' mit ');
    }
    return [...map.values()].sort((a, b) => b.own - a.own || Date.parse(b.results[0].date) - Date.parse(a.results[0].date));
  }

  /** Rohdaten der Quellen gegen den Bestand prüfen. → {devices:[{…, fresh, known}], fresh, known, broken} */
  function split(rawList, existing, own) {
    const have = new Set(existing.map(key)), seen = new Set(), all = []; let broken = 0;
    for (const raw of rawList) { const r = clean(raw); if (!r) { broken++; continue; } const k = key(r); if (seen.has(k)) continue; seen.add(k); r.known = have.has(k); all.push(r); }
    // Geräte zusammen mit dem Bestand bestimmen, damit Namen und Zuordnung überall gleich sind
    const mark = new Set(all), list = devices([...existing, ...all], own).map(d => { const mineOnly = d.results.filter(r => mark.has(r)); return Object.assign(d, { fresh: mineOnly.filter(r => !r.known), known: mineOnly.filter(r => r.known).length }); }).filter(d => d.fresh.length || d.known);
    return { devices: list, fresh: all.filter(r => !r.known).length, known: all.filter(r => r.known).length, broken };
  }

  /** Freie Kennung finden, damit nie ein vorhandenes Ergebnis überschrieben wird */
  function freeId(id, used) { if (!used.has(id)) return id; const base = id.replace(/^(\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}).*$/, '$1'); let n = 2; while (used.has(`${base}-${n}`)) n++; return `${base}-${n}`; }

  /** Liste filtern und sortieren. rows: [{r, device, points}], f: {device, title, days, sort}. days: '' = alle, 0 = heute, sonst Anzahl Tage */
  function filter(rows, f, now = Date.now()) {
    const today = new Date(now); today.setHours(0, 0, 0, 0); const from = f.days === '' || f.days == null ? -Infinity : +f.days === 0 ? +today : now - f.days * 864e5, t = x => Date.parse(x.r.date);
    const by = { new: (a, b) => t(b) - t(a), old: (a, b) => t(a) - t(b), high: (a, b) => (b.points || -1) - (a.points || -1) || t(b) - t(a), low: (a, b) => (a.points || Infinity) - (b.points || Infinity) || t(b) - t(a) };
    return rows.filter(x => (!f.device || x.device === f.device) && (!f.title || x.r.title === f.title) && t(x) >= from).sort(by[f.sort] || by.new);
  }

  g.Import = { clean, key, devices, split, freeId, filter };
  if (typeof module !== 'undefined') module.exports = g.Import;
})(typeof window !== 'undefined' ? window : globalThis);
