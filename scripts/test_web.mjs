// Prüft Punkteberechnung, Analyse-Regeln und Prozess-Zuordnung ohne Oberfläche. Aufruf: node scripts/test_web.mjs
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
const req = createRequire(import.meta.url), B = req('../app/js/tests.js'); globalThis.ProcessDB = req('../app/js/processes-db.js'); const A = req('../app/js/analysis.js');
const items = f => B.TESTS.flatMap(t => [{ id: t.id, ok: true, value: t.lower ? t.ref / f : t.ref * f }, ...(t.cores ? [{ id: t.id, ok: true, single: true, value: t.ref1 * f }] : [])]);

// Referenzrechner = 10.000, halb so schnell = 5.000
assert.equal(B.score(items(1)).total, 10000); assert.equal(B.score(items(.5)).total, 5000);
// Fehlt ein Test, gibt es keine Gesamtwertung
assert.equal(B.score(items(1).filter(i => i.id !== 'gpu_hall')).total, null);
// Eine schwache Komponente zieht stärker als im normalen Durchschnitt
const weak = B.score(items(1).map(i => (i.id.startsWith('gpu') ? { ...i, value: i.value * .25 } : i))); assert.equal(weak.components.gpu, 2500); assert.ok(weak.total < 7000 && weak.total > 2500);
// Fehlgeschlagene Tests zählen nicht
assert.equal(B.testScore({ id: 'gpu_hall', ok: false, value: 75 }), null);
// Testplan
const all = B.plan({ tests: B.TESTS.map(t => t.id), cores: 'both', length: 1 }); assert.equal(all.length, 21); assert.equal(B.plan({ tests: ['cpu_hash'], cores: 'one' }).length, 1); assert.equal(B.plan({ tests: ['cpu_hash'], cores: 'one' })[0].threads, 1);

// Gruppierung: Hilfsprozesse gehören zum Programm, Beenden zielt auf den Hauptprozess
const P = (pid, name, app, cpu, mem, o = {}) => ({ pid, name, app, appPath: app && `/Applications/${app}.app`, path: app ? `/Applications/${app}.app/Contents/${o.sub || 'MacOS'}/${name}` : '/usr/libexec/' + name, cpu, mem, io: 0, killable: true, system: !app, ...o });
const list = [P(1, 'X Helper', 'X', 300, 1e9, { sub: 'Frameworks' }), P(2, 'X', 'X', 100, 1e9), P(3, 'logd', '', 50, 1e8, { killable: false })], g = A.group(list, 10), x = g.find(e => e.name === 'X');
assert.equal(x.main.pid, 2); assert.ok(Math.abs(x.cpu - .4) < 1e-9); assert.equal(x.mem, 2e9); assert.equal(g.find(e => e.key === '§system').killable, false);
assert.equal(A.group([P(9, 'Benchly', 'Benchly', 1, 1, { self: true })], 10)[0].killable, false);
// Mehrere gleichnamige Werkzeuge ohne Programmpaket: nicht pauschal beenden
const tool = pid => P(pid, 'node', '', 50, 1e8, { system: false, path: '/usr/local/bin/node', startedBy: 'Terminal' }); assert.equal(A.group([tool(5)], 10)[0].killable, true); assert.equal(A.group([tool(5), tool(6)], 10)[0].killable, false); assert.equal(A.group([tool(5), tool(6)], 10)[0].name, 'node');
// Windows: Die Hülle kennzeichnet den Hauptprozess, alle Prozesse eines Programms teilen sich den Pfad
const W = (pid, name, main, cpu, o = {}) => ({ pid, name, app: 'Google Chrome', appPath: 'C:\\Chrome\\chrome.exe', path: 'C:\\Chrome\\chrome.exe', main, cpu, mem: 1e8, io: 0, killable: true, system: false, ...o });
const chrome = A.group([W(11, 'chrome.exe', false, 90), W(10, 'chrome.exe', true, 5), W(12, 'chrome.exe', false, 50)], 12); assert.equal(chrome.length, 1); assert.equal(chrome[0].main.pid, 10); assert.equal(chrome[0].killable, true);
assert.equal(A.group([W(10, 'chrome.exe', true, 5), W(20, 'chrome.exe', true, 5)], 12)[0].killable, false);      // zwei unabhängige Fenster: einzeln beenden
assert.equal(A.group([W(10, 'chrome.exe', true, 5, { killable: false })], 12)[0].killable, false);
const DB = globalThis.ProcessDB; assert.match(DB.explain({ name: 'MsMpEng.exe', system: true }, 'win').text, /Defender/); assert.match(DB.explain({ name: 'CHROME.EXE' }, 'win').text, /Google/); assert.equal(DB.explain({ name: 'Safari' }, 'win').known, false); assert.match(DB.explain({ name: 'Safari' }, 'mac').text, /Apple/);
// Kurze Spitze ist kein Problem, Dauerlast schon
const facts = { uptime: 3600, thermal: 0, system: { total: 1e12, free: 5e11 }, autostart: [] }, m = { memory: { total: 16e9, used: 8e9, swap: 0, pressure: 1 } }, idle = [P(2, 'X', 'X', 0, 1e9)], busy = [P(2, 'X', 'X', 400, 1e9)];
const run = s => A.system(facts, m, A.average(s, 10), 10); assert.deepEqual(run([idle, busy, idle]).map(f => f.level), ['good']); assert.ok(run([busy, busy, busy]).some(f => f.title.includes('X braucht dauerhaft')));
assert.equal(A.system({ ...facts, system: { total: 1e12, free: 2e10 } }, m, [], 10)[0].level, 'critical');
// Ohne Temperaturfühler wird keine Aussage dazu gemacht, und Hinweise passen zum System
const { thermal, ...cold } = facts; assert.match(A.system(facts, m, [], 10)[0].text, /Temperatur/); assert.doesNotMatch(A.system(cold, m, [], 12, 'win')[0].text, /Temperatur/);
const long = { ...cold, uptime: 20 * 86400, autostart: [{ label: 'x', missing: true }] }, hints = p => JSON.stringify(A.system(long, m, [], 12, p)); assert.match(hints('win'), /Herunterfahren.*Autostart öffnen/); assert.match(hints('mac'), /Anmeldeobjekte öffnen/); assert.doesNotMatch(hints('mac'), /Windows|Herunterfahren/);
// Verlauf und Stabilität
assert.ok(Math.abs(A.drop([...Array(10).fill(100), ...Array(10).fill(90), ...Array(10).fill(70)]) - .3) < 1e-9); assert.equal(A.drop([1, 2, 3]), 0);
assert.equal(A.stability(Array(120).fill(50), 12).value, 1); assert.ok(A.stability([...Array(60).fill(100), ...Array(60).fill(80)], 12).value < .97);
// Rechenfehler werden gemeldet
const bad = A.benchmark({ items: [{ id: 'cpu_hash', ok: false, verified: -1 }], score: { components: {} }, conditions: {} }, B); assert.equal(bad[0].level, 'critical');
// Externes Laufwerk im Gesamttest verfälscht die Wertung des Rechners und wird gemeldet
const onStick = { items: items(1), score: B.score(items(1)), conditions: {}, drive: { name: 'STICK', external: true } }; assert.ok(A.benchmark(onStick, B).some(f => f.level === 'warning' && f.title.includes('nicht gemessen')));
assert.ok(!A.benchmark({ ...onStick, drive: { name: 'Macintosh HD', external: false } }, B).some(f => f.title.includes('nicht gemessen')));
// Import: Prüfen, Doppelte, Geräte
const I = req('../app/js/import.js'), mac = { cpu: 'Apple M1', model: 'MacBookAir10,1', ram: 8589934592 }, res = (id, o = {}) => ({ id, date: '2026-12-27T10:00:00.000Z', title: 'Gesamttest', version: '0.1.1', machine: mac, items: items(.4), conditions: {}, ...o });
const a1 = res('2026-12-27_11-00-00'), same = structuredClone({ ...a1, id: '2026-12-27_11-00-00-2' }), later = res('2026-12-27_12-00-00', { date: '2026-12-27T11:00:00.000Z' });
let sp = I.split([a1, same, later], [], null); assert.equal(sp.fresh, 2); assert.equal(sp.devices.length, 1);                      // gleiche Messung unter anderem Namen zählt einmal
sp = I.split([a1, later], [I.clean(a1)], null); assert.deepEqual([sp.fresh, sp.known, sp.devices[0].fresh.length, sp.devices[0].known], [1, 1, 1, 1]);
sp = I.split([a1], [I.clean(a1)], null); assert.equal(sp.fresh, 0); assert.equal(sp.devices[0].known, 1);
assert.equal(I.split([a1, res('2026-12-27_11-00-00', { machine: { ...mac, cpu: 'Apple M2' } })], [], null).devices.length, 2);         // gleiche Uhrzeit, anderes Gerät
const dev = (d, id, t) => res(id, { date: t, machine: { ...mac, device: d, name: 'Mac ' + d[0] } }), x1 = dev('aaaaaaaaaaaa', '2026-12-27_13-00-00', '2026-12-27T12:00:00.000Z'), x2 = dev('bbbbbbbbbbbb', '2026-12-27_14-00-00', '2026-12-27T13:00:00.000Z');
assert.equal(I.devices([x1, a1].map(I.clean)).length, 1); assert.equal(I.devices([x1, x2].map(I.clean)).length, 2); assert.equal(I.devices([x1, x2, a1].map(I.clean)).length, 3); assert.equal(I.devices([I.clean(a1)], { ...mac, device: 'aaaaaaaaaaaa' })[0].own, true);
// Kaputtes und Untergeschobenes
for (const bad of [null, {}, res('../../x'), res('2026-12-27_11-00-00', { demo: true }), res('2026-12-27_11-00-00', { items: [] }), res('2026-12-27_11-00-00', { items: [{ id: '__proto__', ok: true, value: 1 }] }), res('2026-12-27_11-00-00', { date: 'gestern' }), res('2026-12-27_11-00-00', { machine: {} })]) assert.equal(I.clean(bad), null);
const odd = I.clean(res('2026-12-27_11-00-00', { evil: 1, title: 'x'.repeat(500), items: [{ id: 'gpu_hall', ok: true, value: 70, unit: '<b>', history: [1, 'x', null, 2] }, { id: 'cpu_hash', ok: true, value: 'viel' }] })); assert.equal(odd.evil, undefined); assert.equal(odd.title.length, 60); assert.equal(odd.items[0].unit, 'FPS'); assert.deepEqual(odd.items[0].history, [1, 2]); assert.equal(odd.items[1].ok, false);
assert.equal(I.freeId('2026-12-27_11-00-00', new Set(['2026-12-27_11-00-00', '2026-12-27_11-00-00-2'])), '2026-12-27_11-00-00-3');
// Ergebnisse von Windows-PCs: Kerne und Threads bleiben erhalten, ohne Temperatur, auch neben Mac-Ergebnissen
const pc = { platform: 'win', cpu: 'AMD Ryzen 5 3600', model: 'B450', ram: 25769803776, cores: 6, threads: 12, os: 'Windows 11' }, fromPc = I.clean(res('2026-12-27_15-00-00', { machine: pc, conditions: { idleCpu: .01, thermalEnd: null }, drive: { name: 'Laufwerk C:', bus: 'NVMe', external: false } }));
assert.equal(fromPc.machine.platform, 'win'); assert.equal(fromPc.machine.cores, 6); assert.equal(fromPc.conditions.thermalEnd, undefined); assert.equal(I.split([a1, res('2026-12-27_15-00-00', { machine: pc })], [], null).devices.map(d => d.name).sort().join(), 'Mac mit Apple M1,Windows-PC mit AMD Ryzen 5 3600');
// Filter und Sortierung
const now = Date.parse('2026-12-28T12:00:00'), row = (d, device, title, points) => ({ r: { id: d, date: new Date(d).toISOString(), title }, device, points }), rows = [row('2026-12-28T08:00:00', 'a', 'Gesamttest', 9000), row('2026-12-27T23:00:00', 'b', 'Grafik', null), row('2026-12-10T10:00:00', 'a', 'Grafik', 12000), row('2025-06-01T10:00:00', 'b', 'Gesamttest', 4000)], ids = f => I.filter(rows, { device: '', title: '', days: '', sort: 'new', ...f }, now).map(x => rows.indexOf(x));
assert.deepEqual(ids({}), [0, 1, 2, 3]); assert.deepEqual(ids({ days: '0' }), [0]); assert.deepEqual(ids({ days: '7' }), [0, 1]); assert.deepEqual(ids({ days: '30' }), [0, 1, 2]); assert.deepEqual(ids({ device: 'a', title: 'Grafik' }), [2]); assert.deepEqual(ids({ sort: 'old' }), [3, 2, 1, 0]); assert.deepEqual(ids({ sort: 'high' }), [2, 0, 3, 1]); assert.deepEqual(ids({ sort: 'low' }), [3, 0, 2, 1]); assert.deepEqual(ids({ device: 'x' }), []);
// USB-Stick-Test: keine Punkte, eigener Ablauf, eigene Hinweise, bleibt beim Import erhalten
assert.equal(B.plan({ tests: B.TESTS.map(t => t.id), cores: 'both' }).some(x => x.id === 'disk_copy'), false); const sp2 = B.stickPlan().map(x => x.id); assert.ok(sp2.indexOf('disk_copy') < sp2.indexOf('disk_rnd_write') && sp2.indexOf('disk_copy') > sp2.indexOf('disk_seq_write'));
const usb = (w, r, c, d = {}) => ({ id: '2026-12-29_10-00-00', date: '2026-12-29T09:00:00.000Z', title: 'USB-Stick', kind: 'stick', machine: mac, conditions: {}, drive: { name: 'STICK', external: true, isUSB: true, usbSpeed: 3, total: 64e9, free: 40e9, format: 'ExFAT', ...d }, items: [['disk_seq_write', w], ['disk_seq_read', r], ['disk_copy', c], ['disk_rnd_write', 900], ['disk_rnd_read', 3000]].map(([id, value]) => ({ id, ok: true, value })) }), has = (r, t) => A.benchmark(r, B).some(f => f.title.includes(t));
assert.deepEqual(B.score(usb(30, 100, 25).items, 'stick').components, {}); assert.deepEqual([250, 100, 30, 12, 3].map(x => B.stickTier(x).name), ['Sehr schnell', 'Schnell', 'Solide', 'Langsam', 'Sehr langsam']);
assert.equal(A.benchmark(usb(120, 200, 90), B)[0].level, 'good'); assert.ok(has(usb(5, 30, 4), 'schreibt sehr langsam')); assert.ok(has(usb(30, 35, 20, { usbSpeed: 2 }), 'nur mit USB 2')); assert.ok(has(usb(30, 40, 20, { format: 'MS-DOS (FAT32)' }), 'über 4 GB')); assert.ok(!has(usb(120, 200, 90), 'Laufwerk dieses Rechners'));
const im = I.clean(usb(30, 100, 25)); assert.equal(im.kind, 'stick'); assert.equal(im.score.total, null); assert.equal(im.items.length, 5); assert.equal(im.drive.format, 'ExFAT');
// Derselbe Test unter Windows: Laufwerksangaben der Windows-Hülle, Hinweise passen zum System
const winStick = (d = {}) => ({ ...usb(30, 100, 25, { path: 'E:\\', name: 'STICK (E:)', bus: 'USB', format: 'FAT32', ...d }), machine: pc }), broken = r => ({ ...r, items: r.items.map(i => (i.id === 'disk_copy' ? { id: i.id, ok: false, error: 'Schreibfehler: Fehlercode 1117' } : i)) }), tip = r => A.benchmark(broken(r), B).find(f => f.title === 'Ein Test ist fehlgeschlagen').advice;
assert.ok(has(winStick(), 'über 4 GB')); assert.match(tip(winStick()), /Explorer/); assert.doesNotMatch(tip(winStick()), /Festplattendienstprogramm/); assert.match(tip(usb(30, 100, 25)), /Festplattendienstprogramm/); const wi = I.clean(winStick()); assert.equal(wi.kind, 'stick'); assert.equal(wi.machine.platform, 'win'); assert.equal(wi.drive.name, 'STICK (E:)');
console.log('✓ Oberflächenlogik');
