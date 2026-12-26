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
