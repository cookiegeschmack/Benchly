// Testkatalog und Punkteberechnung. Reine Rechenlogik ohne Oberfläche, wird auch von scripts/test_web.mjs geprüft.
(function (g) {
  'use strict';
  const COMPONENTS = {
    gpu: { name: 'Grafik', long: 'Grafikkarte (GPU)', weight: .40 },
    cpu: { name: 'Prozessor', long: 'Prozessor (CPU)', weight: .35 },
    ram: { name: 'Arbeitsspeicher', long: 'Arbeitsspeicher (RAM)', weight: .10 },
    disk: { name: 'Laufwerk', long: 'Laufwerk (Lesen/Schreiben)', weight: .15 }
  };
  // ref: Mittelwerte mehrerer Läufe auf dem Referenzrechner (26.12.2026) = 10.000 Punkte. ref1: derselbe Test auf nur einem Kern.
  const REFERENCE = { name: 'MacBook Pro, Apple M4 Pro (14 Kerne), 24 GB', points: 10000 };
  const TESTS = [
    { id: 'gpu_shards', comp: 'gpu', name: 'Splittersturm', sec: 10, unit: 'FPS', stage: true, ref: 279, desc: '200.000 einzeln beleuchtete Splitter. Prüft Geometrie und Beleuchtung.' },
    { id: 'gpu_hall', comp: 'gpu', name: 'Kristallhalle', sec: 10, unit: 'FPS', stage: true, ref: 70, desc: 'Spiegelungen und weiche Schatten für jeden Bildpunkt. Prüft die reine Rechenkraft der Grafik.' },
    { id: 'gpu_particles', comp: 'gpu', name: 'Funkenflug', sec: 10, unit: 'FPS', stage: true, ref: 214, desc: '2 Millionen Teilchen, die auf der Grafikkarte simuliert werden.' },
    { id: 'cpu_raytrace', comp: 'cpu', name: 'Rendering', sec: 5, unit: 'Mrays/s', stage: true, cores: true, ref: 295, ref1: 27.4, desc: 'Berechnet ein Bild Strahl für Strahl, nur mit dem Prozessor.' },
    { id: 'cpu_vectors', comp: 'cpu', name: 'Vektorgenerierung', sec: 5, unit: 'MVec/s', stage: true, cores: true, ref: 14150, ref1: 1445, desc: 'Erzeugt, normiert und dreht 3D-Vektoren.' },
    { id: 'cpu_physics', comp: 'cpu', name: 'Physik', sec: 5, unit: 'MWW/s', stage: true, cores: true, ref: 38800, ref1: 3890, desc: 'Simuliert Galaxien, in denen jeder Stern jeden anderen anzieht.' },
    { id: 'cpu_hash', comp: 'cpu', name: 'Prüfsummen', sec: 5, unit: 'MB/s', cores: true, ref: 4440, ref1: 417, desc: 'Berechnet SHA-256-Prüfsummen, wie bei Downloads und Verschlüsselung.' },
    { id: 'cpu_compress', comp: 'cpu', name: 'Kompression', sec: 5, unit: 'MB/s', cores: true, ref: 15500, ref1: 1285, desc: 'Packt Daten zusammen, wie beim Erstellen einer ZIP-Datei.' },
    { id: 'ram_read', comp: 'ram', name: 'Lesen', sec: 3, unit: 'GB/s', ref: 250, desc: 'Liest große Datenmengen aus dem Arbeitsspeicher.' },
    { id: 'ram_write', comp: 'ram', name: 'Schreiben', sec: 3, unit: 'GB/s', ref: 219, desc: 'Schreibt große Datenmengen in den Arbeitsspeicher.' },
    { id: 'ram_copy', comp: 'ram', name: 'Kopieren', sec: 3, unit: 'GB/s', ref: 245, desc: 'Liest und schreibt gleichzeitig.' },
    { id: 'ram_latency', comp: 'ram', name: 'Reaktionszeit', sec: 3, unit: 'ns', lower: true, ref: 121, desc: 'Wie lange ein einzelner Zugriff dauert. Weniger ist besser.' },
    { id: 'disk_seq_write', comp: 'disk', name: 'Große Dateien schreiben', sec: 20, fixed: true, unit: 'MB/s', ref: 3900, desc: 'Wie beim Speichern eines Films.' },
    { id: 'disk_seq_read', comp: 'disk', name: 'Große Dateien lesen', sec: 4, unit: 'MB/s', ref: 4500, desc: 'Wie beim Öffnen eines Films.' },
    { id: 'disk_rnd_write', comp: 'disk', name: 'Viele kleine Dateien schreiben', sec: 4, unit: 'IOPS', ref: 21700, desc: 'Zufällige 4-KB-Blöcke, wie beim Installieren von Programmen.' },
    { id: 'disk_rnd_read', comp: 'disk', name: 'Viele kleine Dateien lesen', sec: 4, unit: 'IOPS', ref: 56700, desc: 'Zufällige 4-KB-Blöcke. Bestimmt, wie schnell Programme starten.' }
  ];
  // Nur im USB-Stick-Test. Gehört nicht zum Gesamttest und bekommt keine Punkte.
  const EXTRA = [{ id: 'disk_copy', comp: 'disk', name: 'Datei kopieren', sec: 20, fixed: true, unit: 'MB/s', desc: 'Kopiert eine große Datei auf dem Stick, liest und schreibt also gleichzeitig.' }];
  const byId = Object.fromEntries([...TESTS, ...EXTRA].map(t => [t.id, t]));

  /** Punkte eines Einzeltests: 10.000 = so schnell wie der Referenzrechner, 5.000 = halb so schnell */
  function testScore(item) {
    const t = byId[item.id]; if (!t || !item.ok || !(item.value > 0)) return null;
    const ref = item.single ? t.ref1 : t.ref; if (!ref) return null;
    return REFERENCE.points * (t.lower ? ref / item.value : item.value / ref);
  }
  const geo = a => (a.length ? Math.exp(a.reduce((s, x) => s + Math.log(x), 0) / a.length) : null);

  /** Komponente: geometrisches Mittel ihrer Tests. CPU: 65 % alle Kerne, 35 % ein Kern. */
  function componentScore(items, comp) {
    const of = single => geo(items.filter(i => byId[i.id] && byId[i.id].comp === comp && !!i.single === single).map(testScore).filter(x => x > 0));
    const multi = of(false), one = of(true);
    if (multi && one) return Math.exp(.65 * Math.log(multi) + .35 * Math.log(one));
    return multi || one;
  }
  /** Gesamtwertung wie bei 3DMark: gewichtetes harmonisches Mittel, damit eine schwache Komponente deutlich durchschlägt. */
  function score(items, kind) {
    if (kind === 'stick') return { components: {}, complete: {}, total: null };      // Punkte vergleichen Rechner, für Sticks zählen MB/s
    const components = {}, complete = {};
    for (const c in COMPONENTS) {
      const s = componentScore(items, c); if (!s) continue;
      components[c] = Math.round(s);
      complete[c] = TESTS.filter(t => t.comp === c).every(t => items.some(i => i.id === t.id && i.ok && !i.single));
    }
    const all = Object.keys(COMPONENTS).every(c => complete[c]);
    const total = all ? Math.round(1 / Object.entries(COMPONENTS).reduce((s, [c, d]) => s + d.weight / components[c], 0)) : null;
    return { components, complete, total };
  }
  const TIERS = [[12000, 'Spitzenklasse', 'Selbst schwere 3D-Arbeit, Videoschnitt in 4K und aktuelle Spiele laufen flüssig.'], [7500, 'Sehr schnell', 'Mehr als genug für Alltag, Fotobearbeitung, Videoschnitt und die meisten Spiele.'],
    [4500, 'Schnell', 'Alltag und Büro laufen mühelos, anspruchsvolle Programme gut.'], [2200, 'Solide', 'Gut für Alltag, Büro und Filme. Bei Spielen und Videoschnitt wird es eng.'],
    [1000, 'Einfach', 'Reicht für Internet, Büro und Videos. Große Programme brauchen Geduld.'], [0, 'Langsam', 'Schon im Alltag sind Wartezeiten zu erwarten.']];
  const tier = s => { const t = TIERS.find(x => s >= x[0]); return { name: t[1], text: t[2] }; };

  /** Reihenfolge für einen Testlauf. opts: {tests:Set|Array, cores:'both'|'all'|'one', length:.5|1|2.5} */
  function plan(opts) {
    const want = new Set(opts.tests), out = [], f = opts.length || 1;
    for (const t of TESTS) {
      if (!want.has(t.id)) continue;
      const sec = t.fixed ? t.sec : Math.max(1.5, t.sec * f);
      if (!t.cores || opts.cores !== 'one') out.push({ id: t.id, threads: 0, seconds: sec });
      if (t.cores && opts.cores !== 'all') out.push({ id: t.id, threads: 1, single: true, seconds: Math.max(1.5, sec * .6) });
    }
    return out;
  }
  /** USB-Stick-Test. Kopieren kommt vor den kleinen Zugriffen, weil diese die Testdatei zerstückeln und das Kopieren verfälschen würden. */
  const stickPlan = () => ['disk_seq_write', 'disk_seq_read', 'disk_copy', 'disk_rnd_write', 'disk_rnd_read'].map(id => ({ id, threads: 0, seconds: byId[id].fixed ? byId[id].sec : 5 }));
  const STICK_TIERS = [[200, 'Sehr schnell', 'So schnell wie eine externe SSD. Auch große Backups sind kein Problem.'], [80, 'Schnell', 'Filme und Fotosammlungen sind zügig kopiert.'], [25, 'Solide', 'Gut für Dokumente und Fotos. Bei Filmen dauert es etwas.'], [10, 'Langsam', 'Für Dokumente in Ordnung, große Dateien brauchen Geduld.'], [0, 'Sehr langsam', 'Schon mittelgroße Dateien dauern lange.']];
  /** Einordnung nach der Schreibgeschwindigkeit: Beim Lesen sind fast alle Sticks flott, beim Schreiben trennt sich die Spreu vom Weizen. */
  const stickTier = mbs => { const t = STICK_TIERS.find(x => mbs >= x[0]); return { name: t[1], text: t[2] }; };
  const duration = p => p.reduce((s, x) => s + (byId[x.id].fixed ? 3 : x.seconds) + 1, 0);

  g.Bench = { COMPONENTS, REFERENCE, TESTS, EXTRA, stickPlan, stickTier, byId, testScore, componentScore, score, tier, plan, duration };
  if (typeof module !== 'undefined') module.exports = g.Bench;
})(typeof window !== 'undefined' ? window : globalThis);
