<p align="center"><img src="app/img/icon-256.png" width="128" alt="Benchly-Logo"></p>

# Benchly

**Benchly** (von *Benchmark*) misst, wie schnell ein Rechner wirklich ist, und erklärt verständlich, was ihn ausbremst.

**[⤓ Benchly für macOS herunterladen](https://github.com/cookiegeschmack/Benchly/releases/latest/download/Benchly.dmg)** · **[⤓ Benchly für Windows herunterladen](https://github.com/cookiegeschmack/Benchly/releases/latest/download/Benchly.exe)** · [Alle Versionen](https://github.com/cookiegeschmack/Benchly/releases)

![Live-Ansicht während des Grafiktests „Splittersturm“](docs/bilder/live.jpg)

## Benchmarks

Alle Tests laufen einzeln, als eigene Auswahl oder nacheinander als **Gesamttest** (etwa 2 Minuten). Tests laufen automatisch im Vollbild. Vor dem Start fragt Benchly, ob es andere offene Programme schließen soll, das ist freiwillig. Während des Tests zeigt Benchly live FPS oder Durchsatz, den Verlauf und die Auslastung von Prozessor, Grafik und Arbeitsspeicher.

| Bereich | Tests |
|---|---|
| **Grafik** | Splittersturm (Geometrie und Licht), Kristallhalle (Raymarching mit Spiegelungen), Funkenflug (2 Mio. Partikel per Compute) |
| **Prozessor** | Rendering per Path Tracing, Vektorgenerierung, Physik, Prüfsummen, Kompression, jeweils auf einem Kern und auf allen Kernen |
| **Arbeitsspeicher** | Lesen, Schreiben, Kopieren, Reaktionszeit |
| **Laufwerk** | große Dateien und zufällige 4-KB-Blöcke, jeweils lesen und schreiben, intern oder auf einem USB-Stick |

Ein **Dauertest** (2 bis 10 Minuten) prüft, ob die Leistung unter Last nachlässt, etwa durch Hitze. Ab 97 % Gleichmäßigkeit gilt er als bestanden.

### So entstehen die Punkte

- 10.000 Punkte entsprechen dem Referenzrechner, einem MacBook Pro mit Apple M4 Pro (14 Kerne, 24 GB). 5.000 Punkte heißt: halb so schnell.
- Die Gesamtwertung folgt dem Prinzip von 3DMark: ein gewichtetes harmonisches Mittel aus Grafik (40 %), Prozessor (35 %), Laufwerk (15 %) und Arbeitsspeicher (10 %). Eine Schwachstelle drückt die Wertung deshalb deutlich.
- Die Testdauer (Kurz, Standard, Gründlich) bringt keine Extrapunkte, weil Benchly die Leistung pro Sekunde misst. „Gründlich“ nutzt dieselben Tests, misst aber länger: Das ist genauer, und Wärmeprobleme fallen eher auf.
- Grafiktests rechnen immer intern in 2560 × 1440 und ohne Bildratenbegrenzung.

![Ergebnis eines Gesamttests](docs/bilder/ergebnis.jpg)

## Analyse und Prozesse

- **Schnellprüfung:** beobachtet den Rechner einige Sekunden und meldet unnötige Verbraucher, knappen Speicher, volle Laufwerke, Hitze, Autostart-Einträge sowie den Zustand von SSD und Akku, jeweils mit einem Tipp. Unter Windows kommen Speicherriegel und protokollierte Hardwarefehler dazu.
- **Live-Werte:** zeigt Auslastung, Temperatur, Takt, Verbrauch und Lüfter in Echtzeit. Starte eine Aufzeichnung, bevor du spielst oder arbeitest: Danach erklärt Benchly, was gebremst hat und welches Programm dahintersteckt. Die Messwerte lassen sich als CSV speichern. [Welche Werte es gibt](docs/SENSOREN.md)
- **Prozesse:** wie die Aktivitätsanzeige oder der Task-Manager, aber nach Programmen zusammengefasst und in einfacher Sprache erklärt. Benchly zeigt das zugehörige Programm im Finder oder Explorer und beendet es auf Wunsch.
- **Schutz:** Benchly beendet nichts ohne Rückfrage. Systemwichtige Prozesse und Prozesse anderer Benutzer beendet es gar nicht.

## USB-Stick

Benchly läuft ohne Installation vom Stick und misst dabei den Rechner, an dem er steckt, auch beim Laufwerkstest. Kopierst du Benchly am Mac auf den Stick, kommt die aktuelle Windows-Version gleich mit. Beide teilen sich die Ergebnisse. Ergebnisse bleiben auf dem Stick, und die übertragene Datenmenge wird mitgezählt. Mit dem **USB-Stick-Test** erfährst du, wie schnell der Stick selbst schreibt, liest und kopiert und wie lange Fotos, Filme oder Backups etwa brauchen. Er erscheint auf der Startseite, sobald Benchly vom Stick läuft.

Zurück am eigenen Rechner holst du die Ergebnisse unter Ergebnisse → **Importieren** in deine Liste. Benchly zeigt alle Geräte vom Stick, du wählst aus, und schon vorhandene Ergebnisse werden übersprungen. **Mehr anzeigen** öffnet alle Ergebnisse in einem eigenen Fenster, auf Wunsch als sortierbare Tabelle aller Messwerte.

 Empfohlen: USB 3, exFAT, mindestens 1 GB frei. Einrichten in der App unter Einstellungen → USB-Stick. Details: [docs/USB-STICK.md](docs/USB-STICK.md)

## Updates

Benchly prüft beim Start das neueste Release in diesem Repository, zeigt die Neuerungen an und aktualisiert sich mit einem Klick, auch auf dem Stick. Ein GitHub-Konto ist dafür nicht nötig. Der Updater basiert auf [Updatefeature](https://github.com/cookiegeschmack/Updatefeature).

## Installation

### Mac

1. `Benchly.dmg` öffnen und Benchly auf „Applications“ ziehen, oder direkt auf einen USB-Stick.
2. Benchly öffnen. Benchly hat kein Apple-Entwicklerzertifikat, deshalb blockiert macOS den ersten Start: Meldung schließen, dann Systemeinstellungen → Datenschutz & Sicherheit → ganz unten „Dennoch öffnen“. Unter macOS 12 bis 14 genügt ein Rechtsklick auf Benchly → „Öffnen“.

### Windows

1. `Benchly.exe` in einen eigenen Ordner legen, zum Beispiel unter „Dokumente“, oder direkt auf einen USB-Stick. Eine Installation ist nicht nötig.
2. Benchly öffnen. Die Datei ist nicht signiert, deshalb warnt Windows beim ersten Start einer heruntergeladenen Kopie. Dann auf „Weitere Informationen“ und „Trotzdem ausführen“ klicken.

Benchly braucht die WebView2-Laufzeit von Microsoft. Unter Windows 11 ist sie immer dabei, unter Windows 10 fast immer. Fehlt sie, zeigt Benchly einen Hinweis mit Download-Link.

## Voraussetzungen

- **Mac:** macOS 12 oder neuer, Apple-Chip oder Intel. Getestet ist Benchly bisher nur auf einem Mac mit Apple-Chip.
- **Windows:** Windows 10 oder 11 (64 Bit) und eine Grafikkarte mit Direct3D 12. Getestet ist Benchly bisher nur auf einem PC mit Windows 11 und NVIDIA-Grafikkarte.

## Entwicklung

Auf dem Mac sind die Xcode Command Line Tools, Node.js und Python 3 nötig.

```bash
scripts/test.sh                                 # Rechenkern und Oberflächenlogik prüfen
scripts/prototype.sh                            # Prototyp bauen, prüfen und starten
scripts/prototype.sh 0.2.0 "Neu: A; Neu: B"     # neue Version beginnen
scripts/publish_release.sh                      # getesteten Prototyp veröffentlichen
```

Unter Windows baut, prüft und startet `scripts\build_windows.ps1` den Prototyp. Welche Werkzeuge dafür nötig sind, steht in [docs/WINDOWS.md](docs/WINDOWS.md).

Neue Versionen entstehen immer zuerst als Prototyp auf dem eigenen Rechner. `publish_release.sh` veröffentlicht nur einen Stand, der genau so als Prototyp gebaut wurde, und fragt vorher nach. GitHub baut danach die `Benchly.exe` und legt sie nach einigen Minuten dazu.

| Ordner | Inhalt |
|---|---|
| `core/` | Rechenkern in C++17 für CPU, RAM und Laufwerk |
| `macos/` | Mac-App in Swift: Metal-Szenen, Systemwerte, Prozesse, Updater |
| `windows/` | Windows-App in C++: Direct3D-12-Szenen, Systemwerte, Prozesse, Updater |
| `app/` | Oberfläche, Punkteberechnung und Analyse-Regeln |
| `design/` | Logos, erzeugt mit `design/make_icons.sh`, für Windows danach mit `design/make_ico.mjs` |
| `docs/` | [USB-Stick](docs/USB-STICK.md), [Sensoren](docs/SENSOREN.md), [Windows](docs/WINDOWS.md) |
