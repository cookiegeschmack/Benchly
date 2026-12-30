# Live-Werte und Sensoren

Unter Analyse → **Live-Werte** misst Benchly einmal pro Sekunde. Gelesen wird nur, solange die Seite sichtbar ist, eine Aufzeichnung läuft oder die Schnellprüfung arbeitet. Benchmarks bleiben dadurch ungestört.

Die Idee stammt von [LibreHardwareMonitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) und [HWiNFO](https://www.hwinfo.com). Der Code ist eigenständig, es wurde nichts übernommen.

## Was messbar ist

| Wert | Mac | Windows |
|---|---|---|
| Auslastung von Prozessor, Grafik und Arbeitsspeicher | ja | ja |
| Prozessortemperatur | ja, heißester Kern | nein |
| Prozessortakt | Apple-Chips | ja |
| Prozessorverbrauch | nur ältere macOS-Versionen | wenn Windows ihn meldet |
| Grafiktemperatur | ja | ab Windows 10 Version 1803, wenn der Treiber sie meldet |
| Grafiktakt | Apple-Chips | wenn der Treiber ihn meldet |
| Grafikverbrauch | Apple-Chips | NVIDIA |
| Lüfter | ja, falls vorhanden | nur Grafikkarte |
| Laufwerk: Tempo, Temperatur, Zustand | NVMe-SSDs, Tempo immer | NVMe und SATA |
| Laufwerk: Auslastung | nein | ja |
| Verbrauch des ganzen Rechners | ja | nur im Akkubetrieb |
| Akkutemperatur | ja | nein |
| Speicherriegel, protokollierte Hardwarefehler | nein | ja |

Fehlt ein Wert, blendet Benchly die Zeile aus.

**Warum keine Prozessortemperatur unter Windows?** Sie steht nur Programmen offen, die einen eigenen Treiber tief im System installieren und Administratorrechte haben. LibreHardwareMonitor und HWiNFO machen das so. Benchly soll ohne Installation vom Stick laufen und verzichtet deshalb darauf. Wird ein Prozessor zu heiß, sinkt sein Takt, und das erkennt Benchly.

## Aufzeichnung

Eine Aufzeichnung läuft auch hinter anderen Fenstern weiter, höchstens zwölf Stunden. Alle fünf Sekunden merkt sich Benchly zusätzlich, welche Programme wie viel brauchen. Die Auswertung bleibt nur bis zum Beenden erhalten, dauerhaft speichern lässt sie sich als CSV.

| Hinweis | Wann er erscheint |
|---|---|
| Wegen Hitze gebremst | macOS oder der NVIDIA-Treiber melden mindestens 3 Sekunden lang eine Drosselung |
| Unter Last langsamer geworden | Der Takt sinkt bei mindestens 80 % Auslastung um mehr als 10 % |
| Prozessor lange sehr heiß | über 20 % der Zeit und mindestens eine Minute bei 95 °C oder mehr |
| Ohne Last ungewöhnlich warm | mindestens eine Minute fast ohne Auslastung, dabei meist 70 °C oder mehr |
| Grafik oder Laufwerk zu heiß | Grenze des Herstellers, sonst 85 °C für die Grafik, 70 °C für SSDs, 55 °C für Festplatten |
| Arbeitsspeicher knapp oder voll | Das System meldet selbst Speichermangel |
| Grafik, Prozessor, ein Kern oder Laufwerk war der Engpass | Das Teil war einen großen Teil der Zeit voll ausgelastet |
| Akkulaufzeit bei dieser Nutzung | mindestens eine Minute im Akkubetrieb |

Die Regeln stehen in `app/js/track.js`, die der Schnellprüfung in `app/js/analysis.js`. Beide gelten für Mac und Windows gleich.

## Quellen der Werte

- **Mac:** `macos/Sensors.swift` liest den System Management Controller, Apples SMART-Schnittstelle für NVMe und die Bibliothek IOReport. Controller und IOReport sind nicht offiziell dokumentiert. Ändert Apple dort etwas, fehlen einzelne Zeilen, Benchly selbst läuft weiter.
- **Windows:** `windows/Sensors.cpp` nutzt die Grafikschnittstelle des Task-Managers, Leistungsindikatoren, die Selbstauskunft der Laufwerke, die Angaben des Mainboards und das Ereignisprotokoll. Bei NVIDIA kommen Verbrauch und Drosselgrund aus der Bibliothek des Treibers.

## Bewusst weggelassen

- Spannungen, einzelne Kerne und Speicher-Timings: viele Zahlen, aus denen sich für die meisten nichts ableiten lässt
- Lüftersteuerung und Übertakten: kann Hardware beschädigen und braucht einen Treiber
- Fernzugriff über das Netzwerk
