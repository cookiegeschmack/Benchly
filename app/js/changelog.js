/*
 * Änderungsprotokoll für „Was ist neu?“ – neueste Version oben.
 * scripts/publish_release.sh legt einen fehlenden Eintrag automatisch aus der Release-Beschreibung an
 * und erzeugt aus `title` + `items` die GitHub-Release-Notizen.
 * WICHTIG: Die Markierung @@CHANGELOG_START@@ nicht entfernen (dort fügt das Skript neue Einträge ein).
 * Optional `en` NACH `items` ergänzen (das Skript liest das erste title/items = Deutsch).
 */
window.APP_CHANGELOG = [
  // @@CHANGELOG_START@@
  {
    version: '0.4.2',
    date: '2026-12-31',
    title: "Mac: Das Fenster lässt sich wieder oben anfassen und verschieben, ein Doppelklick vergrößert es",
    items: [
      "Mac: Das Fenster lässt sich wieder oben anfassen und verschieben, ein Doppelklick vergrößert es"
    ]
  },
  {
    version: '0.4.1',
    date: '2026-12-30',
    title: "Neu in dieser Version",
    items: [
      "Ergebnisse zeigen jetzt auch die Grafikkarte, bei neuen Tests unter Windows mit Speicher und Treiberversion",
      "Die Tabelle mit allen Ergebnissen hat eine eigene Spalte für die Grafikkarte"
    ]
  },
  {
    version: '0.4.0',
    date: '2026-12-30',
    title: "Neu in dieser Version",
    items: [
      "Neu in der Analyse: Live-Werte zeigen Temperatur, Takt, Verbrauch und Lüfter in Echtzeit",
      "Aufzeichnung beim Spielen oder Arbeiten: Danach erklärt Benchly, was gebremst hat und welches Programm dahintersteckt",
      "Die Schnellprüfung bewertet jetzt auch den Zustand der SSD und die Temperaturen",
      "Messwerte lassen sich als CSV speichern",
      "USB-Stick: Kopierst du Benchly am Mac auf einen Stick, kommt die aktuelle Windows-Version gleich mit"
    ]
  },
  {
    version: '0.3.1',
    date: '2026-12-29',
    title: "Neu in dieser Version",
    items: [
      "Benchly gibt es jetzt auch für Windows 10 und 11: eine einzelne Benchly.exe, die ohne Installation läuft",
      "Mac- und Windows-Version passen auf denselben USB-Stick und teilen sich die Ergebnisse",
      "Der USB-Stick-Test funktioniert auch unter Windows"
    ]
  },
  {
    version: '0.3.0',
    date: '2026-12-29',
    title: "Neu in dieser Version",
    items: [
      "USB-Stick-Test: Vom Stick gestartet misst Benchly auf Knopfdruck, wie schnell der Stick schreibt, liest und kopiert",
      "Das Ergebnis zeigt eine Einordnung, Tipps und wie lange Fotos, Filme und Backups etwa brauchen"
    ]
  },
  {
    version: '0.2.1',
    date: '2026-12-28',
    title: "Knöpfe in der Programmauswahl vor dem Test und im Importfenster werden wieder richtig angezeigt",
    items: [
      "Knöpfe in der Programmauswahl vor dem Test und im Importfenster werden wieder richtig angezeigt"
    ]
  },
  {
    version: '0.2.0',
    date: '2026-12-28',
    title: 'Ergebnisse vom USB-Stick importieren',
    items: [
      'Ergebnisse vom USB-Stick mit einem Klick importieren: Geräte und einzelne Tests auswählen, Doppelte werden erkannt',
      'Die Ergebnisliste zeigt Datum, Gerät, Ausstattung und Einzelpunkte auf einen Blick und lässt sich nach Gerät, Test und Zeitraum filtern und sortieren',
      '„Mehr anzeigen“ öffnet alle Ergebnisse in einem eigenen Fenster: Seiten zu je 50, Details neben der Liste und eine sortierbare Tabelle aller Messwerte',
      'Vom USB-Stick gestartet misst der Laufwerkstest jetzt den Rechner statt den Stick',
      'Vergleiche mit früheren Ergebnissen gelten nur noch für dasselbe Gerät'
    ]
  },
  {
    version: '0.1.1',
    date: '2026-12-26',
    title: "Neu in dieser Version",
    items: [
      "Tests laufen automatisch im Vollbild und schalten danach zurück",
      "Vor jedem Test kannst du andere offene Programme schließen lassen, musst aber nicht",
      "Die Bildschirmgröße verfälscht das Grafik-Ergebnis kaum noch"
    ]
  },
  {
    version: '0.1.0',
    date: '2026-12-26',
    title: 'Erste Version',
    items: [
      'Benchmarks für Grafik, Prozessor, Arbeitsspeicher und Laufwerk, einzeln oder als Gesamttest',
      'Live-Ansicht mit FPS, Auslastung und Messverlauf',
      'Analyse mit verständlichen Hinweisen und Prozessliste zum Beenden',
      'Läuft ohne Installation vom USB-Stick und zeigt die übertragene Datenmenge'
    ]
  }
];
