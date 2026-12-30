# Benchly für Windows

Die Windows-Version ist eine einzelne `Benchly.exe` für Windows 10 und 11 (64 Bit). Sie braucht weder Installation noch Adminrechte und kann dasselbe wie die Mac-App.

## Bauen

Einmalig die Werkzeuge installieren. Für die Prüfungen wird zusätzlich Node.js gebraucht.

```powershell
winget install Microsoft.VisualStudio.BuildTools --override "--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended --add Microsoft.VisualStudio.Component.VC.Llvm.Clang"
```

Danach im Projektordner:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build_windows.ps1            # bauen, prüfen, Prototyp starten
powershell -ExecutionPolicy Bypass -File scripts\build_windows.ps1 -NoOpen    # nicht starten
powershell -ExecutionPolicy Bypass -File scripts\build_windows.ps1 -NoTest    # ohne Prüfungen
```

| Datei | Zweck |
|---|---|
| `Benchly Prototyp.exe` | zum Ausprobieren, mit Entwicklerwerkzeugen. Speichert in `Benchly-Daten` im Projektordner |
| `dist\Benchly.exe` | zum Weitergeben |

Die Version steht nur in `app/index.html`. CMake lädt beim ersten Mal das WebView2-SDK und nlohmann/json in fester Version und vergleicht die Prüfsummen.

**Der Compiler ist wichtig.** Gebaut wird mit clang-cl. Mit dem Microsoft-Compiler rechnet der Physiktest auf demselben PC rund viermal langsamer, weil dieser die Schleifen nicht vektorisiert. Die Punkte wären dann nicht mit dem Mac vergleichbar. CMake bricht deshalb bei jedem anderen Compiler ab.

## Build auf GitHub

`.github/workflows/windows.yml` baut mit demselben Skript bei jedem Push auf `main`, bei Pull Requests und bei jedem neuen Release. Die exe liegt danach 14 Tage beim jeweiligen Lauf unter „Artifacts“. Bei einem Release kommt sie zusätzlich als `Benchly.exe` neben die DMG. Schlägt das fehl, lässt sich der Lauf auf GitHub neu starten.

Die Rechner dort haben keine Grafikkarte. `BENCHLY_ALLOW_WARP=1` lässt Direct3D deshalb auf dem Prozessor rechnen. Das zeigt, ob die Grafiktests durchlaufen, sagt aber nichts über die Geschwindigkeit.

## Aufbau

| Datei in `windows/` | Aufgabe |
|---|---|
| `main.cpp` | Fenster, WebView2, Befehle der Oberfläche, Vollbild, Ergebnisfenster |
| `Stage.cpp`, `Shaders.hlsl` | drei Grafiktests in Direct3D 12, Bilder der Prozessortests |
| `BenchRunner.cpp` | führt einen Test nach dem anderen aus, meldet Live-Werte, verwaltet die Testdatei und beim USB-Stick-Test ihre Kopie |
| `SystemMonitor.cpp`, `ProcessMonitor.cpp`, `Drives.cpp` | Systemwerte, Prozesse, Programme schließen, Laufwerke |
| `Sensors.cpp` | Grafiktemperatur, Takt, Verbrauch, Laufwerkszustand, siehe [Sensoren](SENSOREN.md) |
| `Storage.cpp`, `ResultImporter.cpp`, `PortableInstaller.cpp`, `UpdateManager.cpp` | Speichern, Import, USB-Stick, Updates |
| `Assets.cpp` | liest die Oberfläche und die Shader aus der exe |
| `Common.cpp` | Hilfsfunktionen für Text, Dateien und Prüfsummen |
| `Benchly.ico`, `BenchlyPrototyp.ico` | Symbole, erzeugt mit `node design/make_ico.mjs` aus den Mac-Symbolen |

Rechenkern (`core/`) und Oberfläche (`app/`) sind dieselben wie auf dem Mac. Ein kleines Startskript in `main.cpp` bildet `window.webkit.messageHandlers` nach, deshalb kommt `app/js/bridge.js` ohne Sonderfall aus.

## Unterschiede zum Mac

- **Temperatur:** Für den Prozessor bietet Windows keine allgemeine Schnittstelle. Benchly erkennt eine Drosselung stattdessen am Takt. Grafik und Laufwerk melden ihre Temperatur, siehe [Sensoren](SENSOREN.md).
- **Vergleich der Punkte:** Prozessor, Arbeitsspeicher und Laufwerk nutzen denselben Code. Bei der Grafik sind Auflösung, Objektzahl und Ablauf gleich, Metal und Direct3D arbeiten intern aber verschieden. Windows-PCs lassen sich untereinander besser vergleichen als mit einem Mac.
- **Einblendung:** Die Live-Werte über dem Bild kosten in den Grafiktests 3 bis 6 % der Bilder, gemessen mit einer RTX 2080. Das gilt für jeden Lauf gleich.
- **Daten:** Ergebnisse liegen in `%LOCALAPPDATA%\Benchly`. Steht neben der exe ein Ordner `Benchly-Daten` oder startet Benchly von einem externen Laufwerk, bleibt alles dort.

## Prüfwerkzeuge

Ohne Fenster lassen sich einzelne Teile direkt aufrufen. Die Ausgabe ist JSON.

```powershell
& ".\Benchly Prototyp.exe" --scene gpu_shards --seconds 10 --snapshot bild.png | Out-String
& ".\Benchly Prototyp.exe" --info machine | Out-String      # auch metrics, sensors, facts, volumes, processes, apps, import
```

Szenen sind `gpu_shards`, `gpu_hall` und `gpu_particles`. Ohne Fenster taktet der NVIDIA-Treiber die Karte manchmal niedriger. Die Werte können dann deutlich unter denen in der App liegen.

Mit der Umgebungsvariable `BENCHLY_UPDATE_FEED` liest der Prototyp Updates von einer eigenen Adresse, die wie die GitHub-Antwort für das neueste Release aufgebaut ist. Die fertige `Benchly.exe` ignoriert diese Variable.

`BENCHLY_D3D_DEBUG=1` schaltet die Prüfschicht von Direct3D ein. Sie braucht das optionale Windows-Feature „Grafiktools“, die Meldungen erscheinen in einem Debugger.

## Stand

Geprüft auf einem PC mit Ryzen 5 3600, GeForce RTX 2080 und Windows 11. Noch nicht geprüft sind Grafik von AMD und Intel, Notebooks mit Akku, Windows 10, die Direct3D-Prüfschicht und ein echter USB-Stick. Vom USB-Stick-Test (seit 0.3.0) prüft das Build-Skript nur den Rechenkern, und zwar auf einem normalen Laufwerk. Die Live-Werte (seit 0.4.0) sind unter Windows noch auf keinem echten PC geprüft.

Veröffentlicht wird immer am Mac mit `scripts/publish_release.sh`. Die `Benchly.exe` ergänzt GitHub einige Minuten später selbst. Weil sich beide Apps `app/` und `core/` teilen, vorher auch die andere Version prüfen.

Der Updater sucht im Release genau nach `Benchly.exe` und verlangt die Prüfsumme, die GitHub selbst ergänzt. Solange die Datei fehlt, bietet Benchly unter Windows kein Update an.

## Schnittstelle zwischen Oberfläche und Hülle

`Bridge.call(cmd, args)` liefert ein Promise. Eine vollständige Beispielumsetzung mit simulierten Werten steht in `app/js/demo.js`.

| Befehl | Zweck |
|---|---|
| `startTest {id, threads, seconds, volume, fileMB}` | einen Test ausführen, antwortet erst am Ende |
| `cancelTest`, `session {on}` | abbrechen, Testreihe beginnen und beenden (Vollbild, Rechner wach halten, Testdatei löschen); antwortet erst, wenn das Vollbild steht |
| `openApps`, `closeApps {apps}` | offene Programme auflisten und höflich schließen, liefert die Namen der noch offenen |
| `volumes`, `facts`, `processes`, `icon {path}` | Daten für Auswahl, Analyse und Prozessliste |
| `track {on, record}` | Sensoren lesen oder nicht. Bei `record` misst die Hülle auch bei verdecktem Fenster weiter |
| `saveText {name, text}` | Text über den Speichern-Dialog des Systems ablegen |
| `terminate {pid, start, force}` | Prozess beenden; `start` verhindert Verwechslungen bei neu vergebenen Nummern |
| `reveal`, `openSettings`, `openData`, `openActivityMonitor` | Datei zeigen, Systemeinstellungen, Datenordner, Task-Manager öffnen |
| `installToDrive {volume}` | auf USB-Stick kopieren |
| `importScan`, `importChoose` | Ergebnisse auf externen Laufwerken oder in einem gewählten Ordner lesen. Geprüft und verglichen wird in `app/js/import.js` |
| `openResults {filter}` | eigenes Fenster „Alle Ergebnisse“ öffnen (dieselbe Seite mit `__BENCHLY_WINDOW__ = 'results'`); nach jeder Änderung erhält das andere Fenster `Bridge.emit('resultsChanged')` |
| `saveSettings`, `saveResult`, `listResults`, `deleteResult` | Speichern |

Ereignisse der Hülle: `Bridge.emit('live', …)` rund 20-mal pro Sekunde während eines Tests, `Bridge.emit('metrics', …)` zweimal pro Sekunde. `metrics.thermal` fehlt, wenn sich die Temperatur nicht messen lässt. Nach `track {on: true}` enthält jedes zweite `metrics` zusätzlich `sensors`. Fehlt dort ein Wert, blendet die Oberfläche die Zeile aus.
