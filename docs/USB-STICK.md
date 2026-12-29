# Benchly auf dem USB-Stick

## Anforderungen

| | Mindestens | Empfohlen |
|---|---|---|
| Freier Platz | 1 GB | 8 GB oder mehr |
| Anschluss | USB 2.0 | USB 3.0 oder schneller |
| Format | exFAT, am Mac auch APFS oder Mac OS Extended, unter Windows auch NTFS | **exFAT**, weil Mac und Windows es lesen und beschreiben können |
| Mac | macOS 12, Apple-Chip oder Intel | |
| Windows | Windows 10, 64 Bit | |

- Benchly selbst belegt weniger als 10 MB. Testest du den Stick selbst, kommt vorübergehend eine Testdatei von 256 MB dazu, dafür sollten rund 500 MB frei sein.
- **NTFS** kann der Mac nur lesen. Solche Sticks vorher im Festplattendienstprogramm als exFAT formatieren. Dabei wird alles auf dem Stick gelöscht.
- **FAT32** funktioniert für Benchly, erlaubt aber keine Dateien über 4 GB.

## Einrichten

1. Stick anschließen und Benchly öffnen.
2. Einstellungen → USB-Stick → „Auf … kopieren“.

Danach liegt auf dem Stick:

```
Benchly/
├── Benchly.app             am Mac kopiert
├── Benchly.exe             unter Windows kopiert
└── Benchly-Daten/          Ergebnisse und Einstellungen
```

Jede Version kopiert nur sich selbst. Soll der Stick an beiden Systemen laufen, richtest du ihn einmal am Mac und einmal unter Windows ein. Die Ergebnisse landen im selben Ordner.

## Auf einem anderen Mac starten

`Benchly.app` auf dem Stick doppelklicken. Fragt macOS beim ersten Mal nach, ob Benchly auf das Laufwerk zugreifen darf, mit „Erlauben“ antworten. Benchly ist nicht mit einem Apple-Entwicklerzertifikat signiert. Blockiert macOS den Start, hilft Systemeinstellungen → Datenschutz & Sicherheit → „Dennoch öffnen“.

## Auf einem anderen Windows-PC starten

`Benchly.exe` auf dem Stick doppelklicken. Benchly ist nicht signiert. Warnt Windows vor dem Start, hilft „Weitere Informationen“ → „Trotzdem ausführen“. Auf gesperrten Firmenrechnern kann der Administrator den Start ganz verhindern.

## Was gemessen wird

Der Gesamttest bewertet immer den **Rechner**, an dem der Stick steckt. Auch der Laufwerkstest läuft auf dessen internem Laufwerk. Dafür legt Benchly dort vorübergehend eine Testdatei von 1 GB an und löscht sie danach wieder.

Willst du wissen, wie schnell der **Stick** ist, wähle ihn unter „Einzelne Tests“ bei „Laufwerkstest auf“ aus und starte „Nur Laufwerk testen“. Die Auswahl gilt bis zum Beenden von Benchly.

Solange Benchly vom Stick läuft, zeigt die Seitenleiste, wie viel seit dem Start gelesen und geschrieben wurde. Die Zahlen stammen direkt vom Laufwerk und enthalten deshalb auch Zugriffe des Betriebssystems. Im Ergebnis steht zusätzlich, wie viel der Laufwerkstest selbst übertragen hat.

Jeder Schreibzugriff nutzt einen Stick minimal ab. Testest du den Stick selbst, schreibt Benchly darum nur rund 335 MB und speichert Einstellungen nur, wenn sich etwas ändert.

## Ergebnisse importieren

1. Stick am eigenen Rechner anstecken und Benchly öffnen (die Version auf dem Rechner, nicht die auf dem Stick).
2. Ergebnisse → **Importieren**. Fragt macOS nach dem Zugriff auf das Laufwerk, mit „Erlauben“ antworten.
3. Geräte auswählen. Mit dem Pfeil rechts klappst du ein Gerät auf und kannst einzelne Tests abwählen.

Benchly erkennt Doppelte an Zeitpunkt, Gerät und Messwerten, auch wenn eine Datei umbenannt wurde. Du kannst denselben Stick also beliebig oft importieren. Beschädigte Dateien werden übersprungen und gemeldet. Auf dem Stick wird dabei nichts verändert oder gelöscht.

Damit sich Geräte unterscheiden lassen, steht seit Version 0.2.0 in jedem Ergebnis der Computername und eine anonyme Kennung. Ältere Ergebnisse erkennt Benchly nur an Modell, Chip und Arbeitsspeicher. Zwei baugleiche Rechner erscheinen dort als ein Gerät.

## Spuren auf fremden Rechnern

Ergebnisse, Einstellungen und Update-Daten bleiben auf dem Stick. macOS selbst kann kleine Dateien anlegen, zum Beispiel einen Cache für die Fensterdarstellung. Darauf hat Benchly keinen Einfluss. Unter Windows braucht die Oberfläche während der Laufzeit einen Ordner im Temp-Verzeichnis. Benchly löscht ihn beim Schließen. Windows selbst merkt sich gestartete Programme, zum Beispiel für die Suche.
