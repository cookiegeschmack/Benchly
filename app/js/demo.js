// Demo-Modus: nur aktiv, wenn die Oberfläche ohne native Hülle im Browser läuft. Alle Werte sind simuliert.
(function (g) {
  'use strict';
  const sleep = ms => new Promise(r => setTimeout(r, ms)), saved = (g.opener && g.opener.Demo && g.opener.Demo.saved) || []; let cancel = false, load = .12, timer = null;
  const P = (pid, name, app, cpu, mem, o = {}) => Object.assign({ pid, ppid: 1, name, app, appPath: app ? `/Applications/${app}.app` : undefined, path: app ? `/Applications/${app}.app/Contents/MacOS/${name}` : `/usr/libexec/${name}`, cpu: cpu * (.8 + Math.random() * .4), mem: mem * 1e6, io: 0, start: 1000 + pid, mine: true, killable: true, system: !app }, o);
  const info = { platform: 'mac', model: 'Demo', cpu: 'Demo-Prozessor', gpu: 'Demo-Grafik', threads: 10, ram: 16e9, os: 'Demo-System' };
  const vols = [{ path: '/', name: 'Macintosh HD', total: 494e9, free: 31e9, isSystem: true, format: 'APFS', bus: 'Apple Fabric' }, { path: '/Volumes/STICK', name: 'STICK', total: 64e9, free: 51e9, external: true, isUSB: true, usbSpeed: 3, format: 'ExFAT', bus: 'USB' }];
  const apps = ['Firefox', 'Mail', 'Microsoft Word', 'Spotify'].map((name, i) => ({ pid: 700 + i, name, path: `/Applications/${name}.app`, asks: name === 'Microsoft Word' }));
  if (/[?&]stick=1/.test(g.location.search)) g.__BENCHLY__ = { portable: true, homeDrive: vols[1], machine: info };
  function metrics() { const cores = Array.from({ length: 10 }, () => Math.min(1, Math.max(0, load + (Math.random() - .5) * .2))); g.Bridge.emit('metrics', { cores, cpu: cores.reduce((a, b) => a + b) / 10, gpu: { load: Math.min(1, load * .8), memory: 1e9 }, memory: { total: 16e9, used: 11.8e9, swap: 4.6e9, pressure: 2 }, thermal: 0 }); }
  const cmds = {
    async startTest(a) {
      const t = g.Bench.byId[a.id], slow = a.volume && a.volume !== '/', ref = slow ? { disk_seq_write: 34, disk_seq_read: 210, disk_copy: 29, disk_rnd_write: 62, disk_rnd_read: 2900 }[t.id] : (a.threads === 1 && t.ref1) || t.ref, k = t.lower ? 1.4 : slow ? 1 : .62, T = Math.min(a.seconds, t.id === 'disk_seq_write' ? 1 : 9) * (g.DEMO_SPEED || 1), t0 = performance.now(); cancel = false; load = a.threads === 1 ? .2 : .95; let value = ref * k;
      while (true) { const e = (performance.now() - t0) / 1000; if (e >= T || cancel) break; value = ref * k * (1 + .06 * Math.sin(e * 3) - .12 * e / T); g.Bridge.emit('live', { id: a.id, current: value, average: ref * k * .95, frameMs: 1000 / value, progress: e / T, elapsed: e, threads: a.threads || 10, bytesRead: /read/.test(a.id) ? e * 4e8 : 0, bytesWritten: /write/.test(a.id) ? e * 2e8 : 0 }); await sleep(50); }
      load = .12; return { id: a.id, ok: !cancel, cancelled: cancel, value: ref * k * .95, unit: t.unit, low1: t.unit === 'FPS' ? ref * k * .7 : undefined, threads: a.threads || 10, elapsed: T, verified: 1, bytesRead: /disk.*(read|copy)/.test(a.id) ? 1.2e9 : 0, bytesWritten: /disk.*(write|copy)/.test(a.id) ? 3e8 : 0 };
    },
    cancelTest() { cancel = true; return true; }, session: () => true, volumes: () => vols, saveSettings: () => true, listResults: () => saved, icon: () => null, reveal: () => true, openSettings: () => true, openData: () => true, openActivityMonitor: () => true,
    importScan() {
      const mk = (id, date, machine, f) => ({ id, date, title: 'Gesamttest', version: '0.1.1', machine, conditions: {}, items: g.Bench.TESTS.flatMap(t => [{ id: t.id, ok: true, value: t.lower ? t.ref / f : t.ref * f }].concat(t.cores ? [{ id: t.id, ok: true, single: true, value: t.ref1 * f }] : [])) });
      const air = { cpu: 'Apple M1', model: 'MacBookAir10,1', modelName: 'MacBook Air', name: 'MacBook Air von Lisa', device: 'aaaaaaaaaaaa', ram: 8589934592, os: 'macOS 15.2' }, mini = { cpu: 'Apple M2', model: 'Mac14,3', modelName: 'Mac mini', ram: 17179869184, os: 'macOS 14.6' }, imac = { cpu: 'Intel Core i5-10500', model: 'iMac20,1', modelName: 'iMac', ram: 17179869184, os: 'macOS 13.7' };
      return sleep(300).then(() => ({ denied: [], sources: [{ name: 'STICK', broken: 1, results: [mk('2026-12-20_10-00-00', '2026-12-20T09:00:00.000Z', air, .42), mk('2026-12-21_10-00-00', '2026-12-21T09:00:00.000Z', air, .43), mk('2026-12-22_16-30-00', '2026-12-22T15:30:00.000Z', mini, .55), mk('2026-12-23_18-00-00', '2026-12-23T17:00:00.000Z', imac, .2)] }] }));
    },
    openResults: () => { g.open('?fenster=ergebnisse', 'benchly-ergebnisse', 'width=1400,height=860'); return true; },
    importChoose: () => ({ cancelled: true }),
    openApps: () => apps.filter(a => !a.closed), closeApps(a) { apps.forEach(x => { if (a.apps.some(y => y.pid === x.pid) && (!x.asks || x.asked)) x.closed = true; else if (a.apps.some(y => y.pid === x.pid)) x.asked = true; }); return sleep(300).then(() => ({ remaining: a.apps.filter(y => !apps.find(x => x.pid === y.pid).closed).map(y => y.name) })); },
    installToDrive: () => ({ ok: true, message: 'Demo: nichts kopiert.' }),
    saveResult(a) { saved.unshift(a.data); return true; }, deleteResult(a) { saved.splice(saved.findIndex(x => x.id === a.id), 1); return true; },
    facts: () => ({ uptime: 26 * 86400, thermal: 0, system: vols[0], lowPower: false, battery: { health: .77, cycles: 912, plugged: true }, autostart: [{ label: 'com.example.alt', missing: true }] }),
    processes: () => [P(400, 'Google Chrome', 'Google Chrome', 60, 700), P(401, 'Google Chrome Helper (Renderer)', 'Google Chrome', 140, 2900), P(410, 'Microsoft Teams', 'Microsoft Teams', 95, 1800), P(420, 'Spotify', 'Spotify', 6, 410), P(500, 'node', '', 82, 640, { path: '/usr/local/bin/node', system: false }), P(88, 'mds_stores', '', 22, 180, { mine: false, killable: false }), P(90, 'WindowServer', '', 35, 900, { mine: false, killable: false }), P(1, 'launchd', '', 1, 30, { mine: false, killable: false })],
    terminate: a => ({ ok: true, message: `Demo: Prozess ${a.pid} wurde nicht wirklich beendet.` })
  };
  g.Demo = { info, saved, call: async (c, a) => { if (!timer) timer = setInterval(metrics, 500); if (!cmds[c]) throw new Error('Unbekannter Befehl: ' + c); return cmds[c](a); }, start() { if (!timer) timer = setInterval(metrics, 500); } };
})(window);
