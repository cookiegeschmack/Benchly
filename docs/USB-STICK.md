# Benchly auf dem USB-Stick

## Anforderungen

| | Mindestens | Empfohlen |
|---|---|---|
| Freier Platz | 1 GB | 8 GB oder mehr |
| Anschluss | USB 2.0 | USB 3.0 oder schneller |
| Format | exFAT, APFS oder Mac OS Extended | **exFAT**, weil Mac und Windows es lesen und beschreiben können |
| Mac | macOS 12, Apple-Chip oder Intel | |

- Benchly selbst belegt weniger als 10 MB. Der Laufwerkstest legt vorübergehend eine Testdatei von 256 MB an und braucht dafür rund 500 MB Luft.
- **NTFS** kann der Mac nur lesen. Solche Sticks vorher im Festplattendienstprogramm als exFAT formatieren. Dabei wird alles auf dem Stick gelöscht.
- **FAT32** funktioniert für Benchly, erlaubt aber keine Dateien über 4 GB.

## Einrichten

1. Stick anschließen und Benchly öffnen.
2. Einstellungen → USB-Stick → „Auf … kopieren“.

Danach liegt auf dem Stick:

```
Benchly/
├── Benchly.app
└── Benchly-Daten/          Ergebnisse und Einstellungen
```

## Auf einem anderen Mac starten

`Benchly.app` auf dem Stick doppelklicken. Fragt macOS beim ersten Mal nach, ob Benchly auf das Laufwerk zugreifen darf, mit „Erlauben“ antworten. Benchly ist nicht mit einem Apple-Entwicklerzertifikat signiert. Blockiert macOS den Start, hilft Systemeinstellungen → Datenschutz & Sicherheit → „Dennoch öffnen“.

## Was gemessen wird

Solange Benchly vom Stick läuft, zeigt die Seitenleiste, wie viel seit dem Start gelesen und geschrieben wurde. Die Zahlen stammen direkt vom Laufwerk und enthalten deshalb auch Zugriffe von macOS. Im Ergebnis steht zusätzlich, wie viel der Laufwerkstest selbst übertragen hat.

Jeder Schreibzugriff nutzt einen Stick minimal ab. Benchly schreibt pro Laufwerkstest auf externe Laufwerke darum nur rund 335 MB und speichert Einstellungen nur, wenn sich etwas ändert.

## Spuren auf fremden Rechnern

Ergebnisse, Einstellungen und Update-Daten bleiben auf dem Stick. macOS selbst kann kleine Dateien anlegen, zum Beispiel einen Cache für die Fensterdarstellung. Darauf hat Benchly keinen Einfluss.
