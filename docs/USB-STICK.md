# Benchly auf dem USB-Stick

## Anforderungen

| | Mindestens | Empfohlen |
|---|---|---|
| Freier Platz | 1 GB | 8 GB oder mehr |
| Anschluss | USB 2.0 | USB 3.0 oder schneller |
| Format | exFAT, am Mac auch APFS oder Mac OS Extended, unter Windows auch NTFS | **exFAT**, weil Mac und Windows es lesen und beschreiben können |
| Mac | macOS 12, Apple-Chip oder Intel | |
| Windows | Windows 10, 64 Bit | |

- Benchly selbst belegt weniger als 10 MB. Testest du den Stick selbst, kommen vorübergehend zwei Testdateien von je 256 MB dazu, dafür sollten rund 600 MB frei sein.
- **NTFS** kann der Mac nur lesen. Solche Sticks vorher im Festplattendienstprogramm als exFAT formatieren. Dabei wird alles auf dem Stick gelöscht.
- **FAT32** funktioniert für Benchly, erlaubt aber keine Dateien über 4 GB.

## Einrichten

1. Stick anschließen und Benchly öffnen.
2. Einstellungen → USB-Stick → „Auf … kopieren“.

Danach liegt auf dem Stick:

```
Benchly/
├── Benchly.app             für den Mac
├── Benchly.exe             für Windows
└── Benchly-Daten/          Ergebnisse und Einstellungen
```

**Am Mac** kopiert Benchly beide Versionen. Die `Benchly.exe` lädt es dafür aus dem neuesten Release auf GitHub und vergleicht ihre Prüfsumme. Liegt schon eine gleiche oder neuere auf dem Stick, bleibt sie dort. Ohne Internet kommt nur die Mac-Version auf den Stick, und Benchly sagt dir das.

**Unter Windows** kopiert Benchly nur sich selbst. Soll der Stick auch an Macs laufen, richtest du ihn am Mac ein.

Beide Versionen speichern ihre Ergebnisse im selben Ordner.

## Auf einem anderen Mac starten

`Benchly.app` auf dem Stick doppelklicken. Fragt macOS beim ersten Mal nach, ob Benchly auf das Laufwerk zugreifen darf, mit „Erlauben“ antworten. Benchly ist nicht mit einem Apple-Entwicklerzertifikat signiert. Blockiert macOS den Start, hilft Systemeinstellungen → Datenschutz & Sicherheit → „Dennoch öffnen“.

## Auf einem anderen Windows-PC starten

`Benchly.exe` auf dem Stick doppelklicken. Benchly ist nicht signiert. Warnt Windows vor dem Start, hilft „Weitere Informationen“ → „Trotzdem ausführen“. Auf gesperrten Firmenrechnern kann der Administrator den Start ganz verhindern.

## Was gemessen wird

Der Gesamttest bewertet immer den **Rechner**, an dem der Stick steckt. Auch der Laufwerkstest läuft auf dessen internem Laufwerk. Dafür legt Benchly dort vorübergehend eine Testdatei von 1 GB an und löscht sie danach wieder.

### Den Stick selbst testen

Läuft Benchly vom Stick, steht auf der Startseite **USB-Stick testen**. Gemessen wird nacheinander:

| Test | Bedeutung |
|---|---|
| Schreiben | eine große Datei auf den Stick speichern |
| Lesen | eine große Datei vom Stick öffnen |
| Kopieren | eine Datei auf dem Stick duplizieren, also gleichzeitig lesen und schreiben |
| Viele kleine Dateien | zufällige 4-KB-Zugriffe, wie bei Programmen oder vielen kleinen Dokumenten |

Statt Punkten gibt es Megabyte pro Sekunde, denn Punkte vergleichen Rechner. Die Einordnung von „Sehr langsam“ bis „Sehr schnell“ richtet sich nach dem Schreiben: Beim Lesen sind fast alle Sticks flott. Schreiben und Kopieren dauern jeweils höchstens rund 20 Sekunden, bei langsamen Sticks fällt die Testdatei entsprechend kleiner aus.

Andere externe Laufwerke testest du unter „Einzelne Tests“ über „Laufwerkstest auf“ und „Nur Laufwerk testen“.

Solange Benchly vom Stick läuft, zeigt die Seitenleiste, wie viel seit dem Start gelesen und geschrieben wurde. Die Zahlen stammen direkt vom Laufwerk und enthalten deshalb auch Zugriffe des Betriebssystems. Im Ergebnis steht zusätzlich, wie viel der Laufwerkstest selbst übertragen hat.

Jeder Schreibzugriff nutzt einen Stick minimal ab. Testest du den Stick selbst, schreibt Benchly darum nur rund 600 MB und speichert Einstellungen nur, wenn sich etwas ändert.

## Ergebnisse importieren

1. Stick am eigenen Rechner anstecken und Benchly öffnen (die Version auf dem Rechner, nicht die auf dem Stick).
2. Ergebnisse → **Importieren**. Fragt macOS nach dem Zugriff auf das Laufwerk, mit „Erlauben“ antworten.
3. Geräte auswählen. Mit dem Pfeil rechts klappst du ein Gerät auf und kannst einzelne Tests abwählen.

Benchly erkennt Doppelte an Zeitpunkt, Gerät und Messwerten, auch wenn eine Datei umbenannt wurde. Du kannst denselben Stick also beliebig oft importieren. Beschädigte Dateien werden übersprungen und gemeldet. Auf dem Stick wird dabei nichts verändert oder gelöscht.

Damit sich Geräte unterscheiden lassen, steht seit Version 0.2.0 in jedem Ergebnis der Computername und eine anonyme Kennung. Ältere Ergebnisse erkennt Benchly nur an Modell, Chip und Arbeitsspeicher. Zwei baugleiche Rechner erscheinen dort als ein Gerät.

## Spuren auf fremden Rechnern

Ergebnisse, Einstellungen und Update-Daten bleiben auf dem Stick. macOS selbst kann kleine Dateien anlegen, zum Beispiel einen Cache für die Fensterdarstellung. Darauf hat Benchly keinen Einfluss. Unter Windows braucht die Oberfläche während der Laufzeit einen Ordner im Temp-Verzeichnis. Benchly löscht ihn beim Schließen. Windows selbst merkt sich gestartete Programme, zum Beispiel für die Suche.
