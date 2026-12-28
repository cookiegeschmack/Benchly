# Windows-Version: Stand und nächste Schritte

Es gibt noch keine Windows-App. Folgendes ist schon plattformneutral:

| Teil | Ordner | Stand |
|---|---|---|
| CPU-, RAM- und Laufwerkstests | `core/` | C++17, wird bei jedem Push unter Windows gebaut und ausgeführt |
| Oberfläche, Punkte, Analyse-Regeln | `app/` | HTML und JavaScript ohne Mac-Abhängigkeit, läuft im Browser im Demo-Modus |

Für Windows fehlt die Hülle, die unter macOS in `macos/` liegt:

1. **Fenster** mit WebView2, das `app/index.html` lädt und `window.webkit.messageHandlers.benchly` nachbildet.
2. **GPU-Szenen** in Direct3D 12. Vorlage sind `macos/Shaders.metal` und `macos/Stage.swift`. Auflösung, Objektzahl und der 10-Sekunden-Ablauf müssen gleich bleiben, sonst sind die Punkte nicht vergleichbar.
3. **Systemwerte und Prozesse**: Performance Counters, `NtQuerySystemInformation`, `TerminateProcess`.
4. **Updater**: tauscht im Release `Benchly.exe` statt der DMG aus.

## Schnittstelle zwischen Oberfläche und Hülle

`Bridge.call(cmd, args)` liefert ein Promise. Eine vollständige Beispielumsetzung mit simulierten Werten steht in `app/js/demo.js`.

| Befehl | Zweck |
|---|---|
| `startTest {id, threads, seconds, volume, fileMB}` | einen Test ausführen, antwortet erst am Ende |
| `cancelTest`, `session {on}` | abbrechen, Testreihe beginnen und beenden (Vollbild, Rechner wach halten, Testdatei löschen); antwortet erst, wenn das Vollbild steht |
| `openApps`, `closeApps {apps}` | offene Programme auflisten und höflich schließen, liefert die Namen der noch offenen |
| `volumes`, `facts`, `processes`, `icon {path}` | Daten für Auswahl, Analyse und Prozessliste |
| `terminate {pid, start, force}` | Prozess beenden; `start` verhindert Verwechslungen bei neu vergebenen Nummern |
| `reveal`, `openSettings`, `openData`, `openActivityMonitor` | Datei zeigen, Systemeinstellungen, Datenordner, Task-Manager öffnen |
| `installToDrive {volume}` | auf USB-Stick kopieren |
| `importScan`, `importChoose` | Ergebnisse auf externen Laufwerken oder in einem gewählten Ordner lesen. Geprüft und verglichen wird in `app/js/import.js` |
| `openResults {filter}` | eigenes Fenster „Alle Ergebnisse“ öffnen (dieselbe Seite mit `__BENCHLY_WINDOW__ = 'results'`); nach jeder Änderung erhält das andere Fenster `Bridge.emit('resultsChanged')` |
| `saveSettings`, `saveResult`, `listResults`, `deleteResult` | Speichern |

Ereignisse der Hülle: `Bridge.emit('live', …)` rund 20-mal pro Sekunde während eines Tests, `Bridge.emit('metrics', …)` zweimal pro Sekunde.
