// Regeln, die Messwerte in verständliche Hinweise übersetzen. Ein Hinweis: {level, title, text, advice, action}
// level: critical | warning | info | good
(function (g) {
  'use strict';
  const GB = 1e9, gb = x => (x / GB).toLocaleString('de-DE', { maximumFractionDigits: x < 10 * GB ? 1 : 0 }) + ' GB', pct = x => Math.round(x * 100) + ' %';
  const ram = x => gb(x * GB / 1073741824);   // Arbeitsspeicher zählt in 1024er-Schritten
  const ORDER = { critical: 0, warning: 1, info: 2, good: 3 };
  const sort = a => a.sort((x, y) => ORDER[x.level] - ORDER[y.level]);
  const avg = a => a.reduce((s, x) => s + x, 0) / (a.length || 1);

  /** Prozesse zu Programmen zusammenfassen. cpu wird zum Anteil am ganzen Prozessor (0…1). */
  function group(list, threads) {
    const m = new Map();
    for (const p of list) {
      const key = p.appPath || (p.system ? '§system' : p.path || p.name);
      let e = m.get(key);
      if (!e) m.set(key, e = { key, name: p.appPath ? p.app : p.system ? 'Betriebssystem' : p.name, path: p.appPath || (p.system ? '' : p.path), system: !p.appPath && p.system || /^\/System\//.test(p.appPath || ''), cpu: 0, mem: 0, io: 0, procs: [], self: false });
      e.cpu += p.cpu / 100 / threads; e.mem += p.mem; e.io += p.io || 0; e.procs.push(p); if (p.self) e.self = true;
    }
    for (const e of m.values()) {
      e.procs.sort((a, b) => b.cpu - a.cpu || b.mem - a.mem);
      const mains = e.procs.filter(p => p.main);           // Windows: Die Hülle kennzeichnet den Hauptprozess
      e.main = mains[0] || e.procs.find(p => p.appPath && p.path.startsWith(p.appPath + '/Contents/MacOS/')) || e.procs[0];
      e.killable = e.key !== '§system' && !e.self && !!e.main.killable && mains.length < 2 && (!!e.main.appPath || e.procs.length === 1);   // mehrere gleichnamige Werkzeuge einzeln beenden
      e.translated = !!(e.main && e.main.translated);
    }
    return [...m.values()];
  }
  /** Mehrere Stichproben mitteln, damit kurze Spitzen nicht als Problem gelten */
  function average(samples, threads) {
    const all = new Map();
    samples.forEach(s => group(s, threads).forEach(e => { let a = all.get(e.key); if (!a) all.set(e.key, a = { e, cpu: [], mem: [], io: [] }); a.e = e; a.cpu.push(e.cpu); a.mem.push(e.mem); a.io.push(e.io); }));
    return [...all.values()].map(a => Object.assign({}, a.e, { cpu: a.cpu.reduce((s, x) => s + x, 0) / samples.length, mem: avg(a.mem), io: avg(a.io), steady: a.cpu.length === samples.length ? Math.min(...a.cpu) : 0 }));
  }

  function system(f, metrics, apps, threads, platform) {
    const out = [], add = (level, title, text, advice, action) => out.push({ level, title, text, advice, action }), mem = metrics.memory || {}, days = f.uptime / 86400, sys = f.system || {}, win = platform === 'win', login = win ? 'Autostart öffnen' : 'Anmeldeobjekte öffnen';
    if (f.thermal >= 2) add(f.thermal > 2 ? 'critical' : 'warning', 'Der Rechner ist sehr warm', 'Das System drosselt gerade die Leistung, um abzukühlen.', 'Lüftungsschlitze freihalten, nicht auf Decke oder Kissen stellen, anspruchsvolle Programme schließen.');
    if (mem.pressure >= 4) add('critical', 'Der Arbeitsspeicher ist voll', `${ram(mem.used)} von ${ram(mem.total)} belegt, ${ram(mem.swap)} sind auf das Laufwerk ausgelagert.`, 'Schließe Programme mit hohem Speicherverbrauch.', { view: 'processes', sort: 'mem', label: 'Verbraucher zeigen' });
    else if (mem.pressure === 2 || mem.swap > mem.total * .25) add('warning', 'Der Arbeitsspeicher ist knapp', `${ram(mem.used)} von ${ram(mem.total)} belegt, ${ram(mem.swap)} ausgelagert. Auslagern macht Programme träge.`, 'Schließe Programme, die du nicht brauchst.', { view: 'processes', sort: 'mem', label: 'Verbraucher zeigen' });
    if (sys.total) {
      const free = sys.free / sys.total;
      if (free < .05 || sys.free < 8 * GB) add('critical', 'Das Laufwerk ist fast voll', `Nur noch ${gb(sys.free)} von ${gb(sys.total)} frei.`, 'Papierkorb leeren und große Dateien auslagern. Mindestens 10 % sollten frei sein.', { cmd: 'openSettings', args: { pane: 'storage' }, label: 'Speicher verwalten' });
      else if (free < .1) add('warning', 'Wenig freier Speicherplatz', `Noch ${gb(sys.free)} von ${gb(sys.total)} frei.`, 'Unter 10 % freiem Platz wird das Laufwerk langsamer.', { cmd: 'openSettings', args: { pane: 'storage' }, label: 'Speicher verwalten' });
    }
    apps.filter(a => !a.system && !a.self && a.steady > .08).sort((a, b) => b.cpu - a.cpu).slice(0, 4).forEach(a => add(a.cpu > .15 ? 'warning' : 'info', `${a.name} braucht dauerhaft Rechenleistung`, `Im Schnitt ${pct(a.cpu)} des gesamten Prozessors. Das kostet Akku und kann andere Programme bremsen.`, a.killable ? 'Wenn du das Programm gerade nicht nutzt, beende es.' : '', { app: a.key, label: 'Ansehen' }));
    apps.filter(a => !a.system && !a.self && a.mem > mem.total * .15).sort((a, b) => b.mem - a.mem).slice(0, 3).forEach(a => add(mem.pressure >= 2 ? 'warning' : 'info', `${a.name} belegt viel Arbeitsspeicher`, `${ram(a.mem)} von ${ram(mem.total)} (${pct(a.mem / mem.total)}).`, mem.pressure >= 2 ? 'Ein Neustart des Programms gibt den Speicher frei.' : 'Solange genug Speicher frei ist, ist das unproblematisch.', { app: a.key, label: 'Ansehen' }));
    const bg = apps.find(a => a.key === '§system');
    if (bg && bg.cpu > .2) { const p = bg.procs[0], x = g.ProcessDB ? g.ProcessDB.explain(p, platform) : { text: '', tip: '' }; add('info', 'Das Betriebssystem arbeitet im Hintergrund', `Am meisten: ${p.name}. ${x.text}`, x.tip || 'Meist legt sich das nach einigen Minuten.', { app: bg.key, label: 'Ansehen' }); }
    const rosetta = apps.filter(a => a.translated && !a.system);
    if (rosetta.length) add('info', rosetta.length === 1 ? 'Ein Programm läuft übersetzt' : `${rosetta.length} Programme laufen übersetzt`, `${rosetta.slice(0, 4).map(a => a.name).join(', ')}: für Intel-Macs gebaut und dadurch langsamer.`, 'Prüfe, ob es eine Version für Apple-Chips gibt.');
    if (days > 14) add('info', `Seit ${Math.floor(days)} Tagen nicht neu gestartet`, 'Mit der Zeit sammeln sich Reste von Programmen im Speicher an.', win ? 'Wähle „Neu starten“. „Herunterfahren“ allein reicht oft nicht, weil Windows dabei einen Teil des Zustands für den Schnellstart aufhebt.' : 'Ein Neustart räumt auf.');
    const auto = f.autostart || [], orphan = auto.filter(a => a.missing);
    if (orphan.length) add('info', `${orphan.length} ${orphan.length === 1 ? 'verwaister Autostart-Eintrag' : 'verwaiste Autostart-Einträge'}`, `Das zugehörige Programm gibt es nicht mehr: ${orphan.slice(0, 3).map(a => a.label).join(', ')}.`, 'Meist Reste gelöschter Programme. Sie bremsen kaum, können aber weg.', { cmd: 'openSettings', args: { pane: 'login' }, label: login });
    if (auto.length > 12) add('info', `${auto.length} Programme starten automatisch mit`, 'Viele Helfer verlängern den Start und laufen dauerhaft im Hintergrund.', 'Schalte ab, was du nicht brauchst.', { cmd: 'openSettings', args: { pane: 'login' }, label: login });
    hardware(f, metrics, win, add);
    if (f.lowPower) add('info', 'Der Stromsparmodus ist an', 'Der Rechner läuft absichtlich langsamer.', 'Für volle Leistung ausschalten.', { cmd: 'openSettings', args: { pane: 'battery' }, label: 'Batterie-Einstellungen' });
    if (f.battery && f.battery.health > 0 && f.battery.health < .8) add('warning', 'Der Akku ist verschlissen', `Er schafft noch ${pct(f.battery.health)} der ursprünglichen Kapazität (${f.battery.cycles} Ladezyklen).`, 'Ein Tausch lohnt sich. Bei schwachem Akku kann der Rechner zudem drosseln.');
    if (!out.some(x => x.level === 'critical' || x.level === 'warning')) add('good', out.length ? 'Keine ernsten Probleme gefunden' : 'Keine Probleme gefunden', `Prozessor, Arbeitsspeicher${f.thermal == null ? ' und Laufwerk' : ', Laufwerk und Temperatur'} sind im grünen Bereich.`, '');
    return sort(out);
  }

  /** Zustand der Bauteile: Laufwerk, Temperaturen, Speicherriegel und vom System gemeldete Fehler */
  function hardware(f, metrics, win, add) {
    const d = f.disk || {}, s = metrics.sensors || {}, name = d.rotating ? 'Festplatte' : 'SSD', deg = x => Math.round(x) + ' °C', backup = 'Sichere wichtige Daten sofort auf ein anderes Laufwerk und plane einen Tausch ein.';
    // Bit 0: Reserve aufgebraucht, 2: unzuverlässig, 3: nur noch lesbar. Bit 1 meldet nur Wärme und zählt unten.
    if (d.failing || (d.warning & 13)) add('critical', `Die ${name} meldet einen Defekt`, 'Die Selbstdiagnose des Laufwerks warnt vor einem Ausfall.', backup);
    else if (d.bad > 0) add('warning', `Die ${name} hat defekte Stellen`, `${d.bad.toLocaleString('de-DE')} Bereiche sind defekt oder unsicher.`, 'Sichere wichtige Daten und beobachte, ob die Zahl wächst.');
    else if (d.used >= 100) add('warning', 'Die SSD hat ihre geplante Lebensdauer erreicht', `Laut Hersteller sind ${d.used} % der vorgesehenen Schreibmenge verbraucht.`, 'Sie kann noch lange laufen. Halte eine aktuelle Sicherung bereit.');
    else if (d.used >= 80) add('info', 'Die SSD ist stark genutzt', `${d.used} % der vorgesehenen Schreibmenge sind verbraucht.`, 'Kein Grund zur Eile, aber eine regelmäßige Sicherung ist wichtig.');
    if (d.errors > 0 && !d.failing && !(d.warning & 13)) add('info', 'Die SSD hat Lesefehler protokolliert', `${d.errors.toLocaleString('de-DE')} seit der Herstellung.`, 'Steigt die Zahl, sichere deine Daten und tausche das Laufwerk.');
    if (d.rotating) add('warning', 'Das System läuft auf einer Festplatte', 'Programme und Dateien öffnen dadurch deutlich langsamer als mit einer SSD.', 'Der Umstieg auf eine SSD bringt mehr als jeder andere Umbau.');
    const warm = (s.disk || {}).warn || (d.rotating ? 55 : 70), t = (s.disk || {}).temp || d.temp; if (t >= warm) add('warning', `Die ${name} ist zu heiß`, `Gerade ${deg(t)}. Ab etwa ${deg(warm)} bremst sie sich zum Schutz.`, 'Sorge für mehr Luft am Rechner.');
    const cpu = (s.cpu || {}).temp; if (cpu >= 75 && metrics.cpu < .15) add('warning', 'Der Prozessor ist ohne Last sehr warm', `${deg(cpu)} bei nur ${pct(metrics.cpu)} Auslastung.`, 'Häufig verstopft Staub den Lüfter, oder der Rechner bekommt zu wenig Luft.');
    if (s.batteryTemp >= 40) add(s.batteryTemp >= 45 ? 'warning' : 'info', 'Der Akku ist warm', `Gerade ${deg(s.batteryTemp)}. Dauerhafte Wärme lässt ihn schneller altern.`, 'Nicht in der Sonne oder auf weichen Unterlagen betreiben.');
    const m = f.memory, list = (m && m.modules) || [], slow = list.filter(x => x.speed > 0 && x.configured > 0 && x.configured < x.speed * .9)[0];
    if (list.length === 1 && m.slots > 1) add('info', 'Nur ein Speicherriegel ist eingebaut', 'Der Prozessor kann den Arbeitsspeicher dadurch nur halb so schnell ansprechen. Das bremst vor allem Spiele.', `Ein zweiter, gleicher Riegel mit ${gb(list[0].size * GB / 1073741824)} behebt das.`);
    if (slow) add('info', 'Der Arbeitsspeicher läuft langsamer als möglich', `Eingestellt sind ${slow.configured} MT/s, möglich wären ${slow.speed} MT/s.`, 'Im BIOS lässt sich das meist mit dem Profil XMP oder EXPO einschalten.');
    if (f.hardwareErrors > 0) add('warning', 'Windows hat Hardwarefehler protokolliert', `${f.hardwareErrors.toLocaleString('de-DE')} in den letzten 30 Tagen.`, 'Übertaktung zurücknehmen, BIOS und Treiber aktualisieren. Bleiben die Fehler, Arbeitsspeicher prüfen lassen.');
  }

  /** Auffälligkeiten beim USB-Stick-Test */
  function stick(run) {
    const out = [], add = (level, title, text, advice) => out.push({ level, title, text, advice }), d = run.drive || {}, v = id => { const i = run.items.find(x => x.id === id); return i && i.ok ? i.value : null; }, w = v('disk_seq_write'), r = v('disk_seq_read'), small = v('disk_rnd_write'), first = run.items.find(i => i.id === 'disk_seq_write') || {}, mb = x => x.toLocaleString('de-DE', { maximumFractionDigits: x < 10 ? 1 : 0 }) + ' MB/s';
    run.items.filter(i => !i.ok && !i.cancelled).forEach(i => add('warning', 'Ein Test ist fehlgeschlagen', i.error || '', `${(run.machine || {}).platform === 'win' ? 'Prüfe den Stick im Explorer (Rechtsklick → Eigenschaften → Tools → Prüfen)' : 'Prüfe den Stick mit dem Festplattendienstprogramm'} und sichere wichtige Daten.`));
    if (d.usbSpeed != null && d.usbSpeed <= 2) add('warning', 'Der Stick läuft nur mit USB 2', 'Damit sind höchstens etwa 40 MB/s möglich, egal wie schnell der Stick ist.', 'Anderen Anschluss oder Adapter probieren. Kann der Stick selbst nur USB 2, hilft nur ein neuer.');
    if (w != null && w < 10) add('warning', 'Der Stick schreibt sehr langsam', `Nur ${mb(w)}. Eine 1 GB große Datei braucht so rund ${Math.round(1000 / w / 60) || 1} Minuten.`, 'Für große Dateien lohnt sich ein schnellerer Stick.');
    if (drop(first.history) > .3) add('info', 'Beim Schreiben wird der Stick langsamer', `Am Ende schrieb er ${pct(drop(first.history))} langsamer als am Anfang.`, 'Typisch, wenn der schnelle Zwischenspeicher des Sticks voll ist. Große Kopien dauern dadurch länger als gedacht.');
    if (w != null && r != null && w >= 10 && w < r * .25) add('info', 'Lesen geht viel schneller als Schreiben', `${mb(r)} beim Lesen, aber nur ${mb(w)} beim Schreiben.`, 'Das ist bei USB-Sticks normal.');
    if (small != null && small < 100) add('info', 'Viele kleine Dateien dauern lange', `Der Stick schafft nur ${Math.round(small)} kleine Schreibzugriffe pro Sekunde.`, 'Packe viele kleine Dateien vor dem Kopieren in ein ZIP-Archiv.');
    if (/FAT32|MS-DOS/i.test(d.format || '')) add('info', 'Dateien über 4 GB passen nicht auf den Stick', 'Er ist mit FAT32 formatiert.', 'Mit exFAT entfällt die Grenze. Beim Umformatieren wird alles auf dem Stick gelöscht, sichere die Daten vorher.');
    if (d.total && d.free / d.total < .1) add('info', 'Der Stick ist fast voll', `Noch ${gb(d.free)} von ${gb(d.total)} frei.`, 'Volle Sticks schreiben oft langsamer.');
    if (!out.length) add('good', 'Keine Auffälligkeiten', 'Der Stick arbeitet zügig und ohne Fehler.', ''); return sort(out);
  }

  /** Auffälligkeiten in einem Benchmark-Ergebnis */
  function benchmark(run, B) {
    if (run.kind === 'stick') return stick(run);
    const out = [], add = (level, title, text, advice, action) => out.push({ level, title, text, advice, action }), c = run.conditions || {}, s = run.score.components, name = i => B.byId[i.id].name;
    run.items.filter(i => i.verified === -1).forEach(i => add('critical', `${name(i)}: falsches Rechenergebnis`, 'Der Rechner hat sich verrechnet. Das darf nie passieren.', 'Übertaktung zurücknehmen und den Arbeitsspeicher prüfen lassen.'));
    run.items.filter(i => !i.ok && !i.cancelled && i.verified !== -1).forEach(i => add('warning', `${name(i)} konnte nicht gemessen werden`, i.error || '', ''));
    // Grafikszenen bleiben außen vor: Ihr Bildinhalt ändert sich im Verlauf. Dafür gibt es den Dauertest.
    const drops = run.items.filter(i => i.ok && !/^disk|^gpu|latency/.test(i.id) && i.drop > .1);
    if (drops.length) { const w = drops.reduce((a, b) => (b.drop > a.drop ? b : a)); add(w.drop > .25 ? 'warning' : 'info', 'Die Leistung ließ während des Tests nach', `Am stärksten bei „${name(w)}“: ${pct(w.drop)} weniger am Ende als am Anfang.`, 'Meist ist Wärme die Ursache. Sorge für freie Lüftung und starte den Dauertest, um es genauer zu prüfen.'); }
    if (c.thermalEnd >= 2) add('warning', 'Der Rechner wurde sehr warm', 'Das System hat die Leistung gedrosselt.', 'Rechner abkühlen lassen und Test wiederholen.');
    if (c.idleCpu > .2) add('info', 'Beim Start liefen andere Programme', `Schon vor dem Test war der Prozessor zu ${pct(c.idleCpu)} ausgelastet. Das Ergebnis fällt dadurch niedriger aus.`, 'Andere Programme schließen und erneut testen.', { view: 'analysis', label: 'Verursacher finden' });
    if (c.lowPower) add('info', 'Im Stromsparmodus gemessen', 'Der Rechner war absichtlich gedrosselt.', 'Stromsparmodus ausschalten und erneut testen.');
    else if (c.battery && !c.battery.plugged) add('info', 'Im Akkubetrieb gemessen', 'Manche Notebooks sind ohne Netzteil langsamer.', 'Für vergleichbare Werte das Netzteil anschließen.');
    const stutter = run.items.filter(i => i.ok && i.low1 && i.low1 < i.value * .25);
    if (stutter.length) add('info', 'Einzelne Ruckler in der Grafik', `Bei ${stutter.map(i => `„${name(i)}“`).join(', ')} fielen die langsamsten Bilder unter ein Viertel des Durchschnitts.`, 'Häufig stören Programme im Hintergrund.');
    const v = Object.entries(s);
    if (v.length >= 3) { const [k, low] = v.reduce((a, b) => (b[1] < a[1] ? b : a)), rest = v.filter(x => x[0] !== k).map(x => x[1]).sort((a, b) => a - b), med = rest[Math.floor(rest.length / 2)]; if (low < med * .5) add('warning', `Schwachstelle: ${B.COMPONENTS[k].name}`, `Mit ${low.toLocaleString('de-DE')} Punkten deutlich langsamer als die übrigen Teile (${med.toLocaleString('de-DE')}).`, { gpu: 'Bei Spielen hilft eine niedrigere Auflösung.', cpu: 'Hintergrundprogramme schließen entlastet den Prozessor.', ram: 'Mehr oder schnellerer Arbeitsspeicher könnte helfen.', disk: 'Eine schnellere SSD bringt hier am meisten.' }[k]); }
    const d = run.drive;
    if (d && d.external) {
      if (run.score.total) add('warning', 'Das Laufwerk dieses Rechners wurde nicht gemessen', `Der Laufwerkstest lief auf „${d.name}“. Die Gesamtwertung passt deshalb nicht zu diesem Rechner.`, 'Starte den Gesamttest noch einmal. Er misst jetzt immer den Rechner selbst.');
      else add('info', `Gemessen wurde „${d.name}“`, 'Die Laufwerkswerte gelten für dieses externe Laufwerk, nicht für den Rechner.', '');
    }
    if (d && d.isUSB && d.usbSpeed <= 2) add('warning', 'Der USB-Stick läuft nur mit USB 2', 'Damit sind höchstens etwa 40 MB/s möglich.', 'Einen anderen Anschluss oder einen USB-3-Stick verwenden.');
    if (!out.length) add('good', 'Keine Auffälligkeiten', 'Alle Tests liefen gleichmäßig und ohne Fehler.', '');
    return sort(out);
  }

  /** Eingebaute Speicherriegel als Text: „2 × 8 GB, 3.200 MT/s“, bei verschiedenen Größen „1 × 8 GB + 1 × 16 GB“ */
  function modules(list) {
    const count = new Map(), speed = Math.min(...list.map(x => x.configured).filter(x => x > 0)); for (const x of list) count.set(x.size, (count.get(x.size) || 0) + 1);
    return [...count].sort((a, b) => a[0] - b[0]).map(([size, k]) => `${k} × ${ram(size)}`).join(' + ') + (isFinite(speed) ? `, ${speed.toLocaleString('de-DE')} MT/s` : '');
  }

  /** Name der Grafikkarte. `full` hängt Speicher und Treiber an, soweit bekannt. Ohne `full` leer, wenn Prozessor und Grafik derselbe Chip sind (Apple). */
  function gpu(m, full) {
    const name = String(m.gpu || '').replace(/\((R|TM|C)\)/gi, '').replace(/\s+/g, ' ').trim(); if (!full) return name === m.cpu ? '' : name;
    const v = /^\d+(\.\d+){3}$/.test(m.gpuDriver || '') ? m.gpuDriver.split('.') : null, tail = v && (v[2] + v[3].padStart(4, '0')).slice(-5);      // NVIDIA versteckt seine Nummer in den letzten fünf Ziffern: 32.0.15.6094 → 560.94
    return [name, m.gpuMemory >= 1e9 && Math.round(m.gpuMemory / 1073741824) + ' GB Grafikspeicher', v && 'Treiber ' + (/nvidia/i.test(name) && tail.length === 5 ? `${tail.slice(0, 3)}.${tail.slice(3)}` : m.gpuDriver)].filter(Boolean).join(', ');
  }

  /** Leistungsabfall: letztes Drittel gegen erstes Drittel des Verlaufs */
  function drop(h) { if (!h || h.length < 12) return 0; const n = Math.floor(h.length / 3), a = avg(h.slice(0, n)), b = avg(h.slice(-n)); return a > 0 ? Math.max(0, 1 - b / a) : 0; }
  /** Dauertest wie bei 3DMark: schwächster Abschnitt geteilt durch stärksten. Ab 97 % gilt der Rechner als stabil. */
  function stability(h, parts) { const n = Math.floor(h.length / parts); if (n < 1) return null; const m = [...Array(parts)].map((_, i) => avg(h.slice(i * n, (i + 1) * n))); return { value: Math.min(...m) / Math.max(...m), parts: m }; }

  g.Analysis = { group, average, system, benchmark, modules, gpu, drop, stability };
  if (typeof module !== 'undefined') module.exports = g.Analysis;
})(typeof window !== 'undefined' ? window : globalThis);
