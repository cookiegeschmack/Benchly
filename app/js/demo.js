// Demo-Modus: nur aktiv, wenn die Oberfläche ohne native Hülle im Browser läuft. Alle Werte sind simuliert.
(function (g) {
  'use strict';
  const sleep = ms => new Promise(r => setTimeout(r, ms)), saved = []; let cancel = false, load = .12, timer = null;
  const P = (pid, name, app, cpu, mem, o = {}) => Object.assign({ pid, ppid: 1, name, app, appPath: app ? `/Applications/${app}.app` : undefined, path: app ? `/Applications/${app}.app/Contents/MacOS/${name}` : `/usr/libexec/${name}`, cpu: cpu * (.8 + Math.random() * .4), mem: mem * 1e6, io: 0, start: 1000 + pid, mine: true, killable: true, system: !app }, o);
  const info = { platform: 'mac', model: 'Demo', cpu: 'Demo-Prozessor', gpu: 'Demo-Grafik', threads: 10, ram: 16e9, os: 'Demo-System' };
  const vols = [{ path: '/', name: 'Macintosh HD', total: 494e9, free: 31e9, isSystem: true, format: 'APFS', bus: 'Apple Fabric' }, { path: '/Volumes/STICK', name: 'STICK', total: 64e9, free: 51e9, external: true, isUSB: true, usbSpeed: 3, format: 'ExFAT', bus: 'USB' }];
  const apps = ['Firefox', 'Mail', 'Microsoft Word', 'Spotify'].map((name, i) => ({ pid: 700 + i, name, path: `/Applications/${name}.app`, asks: name === 'Microsoft Word' }));
  function metrics() { const cores = Array.from({ length: 10 }, () => Math.min(1, Math.max(0, load + (Math.random() - .5) * .2))); g.Bridge.emit('metrics', { cores, cpu: cores.reduce((a, b) => a + b) / 10, gpu: { load: Math.min(1, load * .8), memory: 1e9 }, memory: { total: 16e9, used: 11.8e9, swap: 4.6e9, pressure: 2 }, thermal: 0 }); }
  const cmds = {
    async startTest(a) {
      const t = g.Bench.byId[a.id], ref = (a.threads === 1 && t.ref1) || t.ref, k = t.lower ? 1.4 : .62, T = Math.min(a.seconds, t.id === 'disk_seq_write' ? 1 : 9) * (g.DEMO_SPEED || 1), t0 = performance.now(); cancel = false; load = a.threads === 1 ? .2 : .95; let value = ref * k;
      while (true) { const e = (performance.now() - t0) / 1000; if (e >= T || cancel) break; value = ref * k * (1 + .06 * Math.sin(e * 3) - .12 * e / T); g.Bridge.emit('live', { id: a.id, current: value, average: ref * k * .95, frameMs: 1000 / value, progress: e / T, elapsed: e, threads: a.threads || 10, bytesRead: /read/.test(a.id) ? e * 4e8 : 0, bytesWritten: /write/.test(a.id) ? e * 2e8 : 0 }); await sleep(50); }
      load = .12; return { id: a.id, ok: !cancel, cancelled: cancel, value: ref * k * .95, unit: t.unit, low1: t.unit === 'FPS' ? ref * k * .7 : undefined, threads: a.threads || 10, elapsed: T, verified: 1, bytesRead: /disk.*read/.test(a.id) ? 1.2e9 : 0, bytesWritten: /disk.*write/.test(a.id) ? 3e8 : 0 };
    },
    cancelTest() { cancel = true; return true; }, session: () => true, volumes: () => vols, saveSettings: () => true, listResults: () => saved, icon: () => null, reveal: () => true, openSettings: () => true, openData: () => true, openActivityMonitor: () => true,
    openApps: () => apps.filter(a => !a.closed), closeApps(a) { apps.forEach(x => { if (a.apps.some(y => y.pid === x.pid) && (!x.asks || x.asked)) x.closed = true; else if (a.apps.some(y => y.pid === x.pid)) x.asked = true; }); return sleep(300).then(() => ({ remaining: a.apps.filter(y => !apps.find(x => x.pid === y.pid).closed).map(y => y.name) })); },
    installToDrive: () => ({ ok: true, message: 'Demo: nichts kopiert.' }),
    saveResult(a) { saved.unshift(a.data); return true; }, deleteResult(a) { saved.splice(saved.findIndex(x => x.id === a.id), 1); return true; },
    facts: () => ({ uptime: 26 * 86400, thermal: 0, system: vols[0], lowPower: false, battery: { health: .77, cycles: 912, plugged: true }, autostart: [{ label: 'com.example.alt', missing: true }] }),
    processes: () => [P(400, 'Google Chrome', 'Google Chrome', 60, 700), P(401, 'Google Chrome Helper (Renderer)', 'Google Chrome', 140, 2900), P(410, 'Microsoft Teams', 'Microsoft Teams', 95, 1800), P(420, 'Spotify', 'Spotify', 6, 410), P(500, 'node', '', 82, 640, { path: '/usr/local/bin/node', system: false }), P(88, 'mds_stores', '', 22, 180, { mine: false, killable: false }), P(90, 'WindowServer', '', 35, 900, { mine: false, killable: false }), P(1, 'launchd', '', 1, 30, { mine: false, killable: false })],
    terminate: a => ({ ok: true, message: `Demo: Prozess ${a.pid} wurde nicht wirklich beendet.` })
  };
  g.Demo = { info, call: async (c, a) => { if (!timer) timer = setInterval(metrics, 500); if (!cmds[c]) throw new Error('Unbekannter Befehl: ' + c); return cmds[c](a); }, start() { if (!timer) timer = setInterval(metrics, 500); } };
})(window);
