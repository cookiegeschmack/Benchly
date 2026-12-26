// Was macht dieser Prozess? Kurze Erklärungen für Laien. tip: was man tun kann, wenn er viel Leistung braucht.
(function (g) {
  'use strict';
  const mac = {
    kernel_task: ['Herzstück von macOS. Bremst bei Hitze absichtlich andere Programme, damit der Mac abkühlt.', 'Hohe Werte bedeuten meist: Der Mac ist warm. Lüftungsschlitze freihalten und warme Umgebung meiden.'],
    launchd: ['Startet und überwacht alle anderen Prozesse.'], WindowServer: ['Zeichnet alles, was du auf dem Bildschirm siehst.', 'Viele Fenster, mehrere Monitore oder Animationen erhöhen die Last. Fenster schließen hilft.'],
    loginwindow: ['Verwaltet deine Anmeldung am Mac.'], Finder: ['Zeigt Dateien und Ordner an.'], Dock: ['Zeigt das Dock und die Fensterübersicht.'], ControlCenter: ['Kontrollzentrum und Menüleiste.'],
    mds: ['Spotlight: verwaltet den Suchindex.', 'Nach Updates oder beim Kopieren vieler Dateien normal. Legt sich von selbst.'], mds_stores: ['Spotlight: schreibt den Suchindex.', 'Nach Updates oder beim Kopieren vieler Dateien normal. Legt sich von selbst.'],
    mdworker: ['Spotlight: liest Dateien für die Suche ein.', 'Vorübergehend normal.'], mdworker_shared: ['Spotlight: liest Dateien für die Suche ein.', 'Vorübergehend normal.'], mdsync: ['Spotlight: gleicht den Suchindex ab.'], corespotlightd: ['Spotlight: Suche innerhalb von Programmen.', 'Vorübergehend normal.'],
    photoanalysisd: ['Erkennt Gesichter und Motive in deiner Fotomediathek.', 'Läuft meist nachts am Netzteil. Einfach arbeiten lassen.'], photolibraryd: ['Verwaltet deine Fotomediathek.'], mediaanalysisd: ['Untersucht Fotos und Videos, z. B. für Texterkennung.', 'Vorübergehend normal.'],
    bird: ['iCloud Drive: gleicht Dateien ab.', 'Bei großen Uploads normal. Dauert es Tage, hilft ein Neustart.'], cloudd: ['Überträgt Daten von und zu iCloud.', 'Während eines Abgleichs normal.'], fileproviderd: ['Verbindet Cloud-Speicher wie iCloud, Dropbox oder OneDrive mit dem Finder.', 'Während eines Abgleichs normal.'],
    backupd: ['Time Machine: erstellt gerade ein Backup.', 'Nach dem Backup ist wieder Ruhe.'], softwareupdated: ['Sucht und lädt macOS-Updates.', 'Vorübergehend normal.'], XProtectRemediator: ['Virenschutz von Apple.', 'Läuft kurz und selten.'], XProtect: ['Virenschutz von Apple.'], syspolicyd: ['Prüft, ob Programme sicher sind.', 'Beim ersten Start neuer Programme normal.'],
    trustd: ['Prüft Sicherheitszertifikate.'], coreaudiod: ['Sorgt für den Ton.'], bluetoothd: ['Steuert Bluetooth.'], powerd: ['Verwaltet Energie und Ruhezustand.'], airportd: ['Steuert das WLAN.'], configd: ['Verwaltet Netzwerk- und Systemeinstellungen.'], logd: ['Schreibt das Systemprotokoll.', 'Dauerhaft hohe Last deutet auf ein Programm hin, das ständig Fehler meldet.'],
    cfprefsd: ['Speichert Einstellungen von Programmen.'], distnoted: ['Verteilt Nachrichten zwischen Programmen.'], duetexpertd: ['Lernt deine Gewohnheiten für Siri-Vorschläge.', 'Vorübergehend normal.'], suggestd: ['Sucht Vorschläge für Kontakte und Termine.', 'Vorübergehend normal.'], siriknowledged: ['Wissensspeicher für Siri.', 'Vorübergehend normal.'], assistantd: ['Siri.'],
    linkd: ['Verknüpft Inhalte für Kurzbefehle und Suche.', 'Vorübergehend normal.'], biomesyncd: ['Gleicht Nutzungsdaten zwischen deinen Apple-Geräten ab.', 'Vorübergehend normal.'], nsurlsessiond: ['Lädt im Hintergrund Dateien für Programme herunter.'], rapportd: ['Verbindet deine Apple-Geräte miteinander.'], sharingd: ['AirDrop und Handoff.'],
    'com.apple.WebKit.WebContent': ['Eine geöffnete Webseite in Safari oder einem anderen Programm.', 'Tabs schließen, die du nicht brauchst.'], 'com.apple.WebKit.GPU': ['Zeichnet Webseiten mit der Grafikkarte.'], 'com.apple.WebKit.Networking': ['Lädt Webseiten.'],
    Safari: ['Browser von Apple.', 'Nicht benötigte Tabs schließen.'], 'Google Chrome': ['Browser von Google.', 'Nicht benötigte Tabs und Erweiterungen schließen.'], firefox: ['Browser von Mozilla.', 'Nicht benötigte Tabs schließen.'], Spotify: ['Musik-Streaming.'], Music: ['Musik von Apple.'], Mail: ['E-Mail-Programm von Apple.'], Messages: ['Nachrichten.'],
    Slack: ['Team-Chat. Enthält intern einen kompletten Browser.'], Discord: ['Chat und Sprachkanäle. Enthält intern einen kompletten Browser.'], 'Microsoft Teams': ['Besprechungen und Chat.', 'Ganz beenden, wenn keine Besprechung ansteht.'], zoom: ['Videokonferenzen.', 'Nach der Besprechung ganz beenden.'], Docker: ['Führt Entwicklungsumgebungen aus.', 'Reserviert viel Arbeitsspeicher. Beenden, wenn du gerade nicht entwickelst.'],
    'com.docker.virtualization': ['Virtueller Rechner von Docker.', 'Beenden, wenn du gerade nicht entwickelst.'], OneDrive: ['Cloud-Speicher von Microsoft.'], Dropbox: ['Cloud-Speicher.'], Code: ['Programmierumgebung Visual Studio Code.'], claude: ['Claude Code, KI-Assistent von Anthropic.'], Claude: ['Claude, KI-Assistent von Anthropic.'], node: ['Führt JavaScript-Programme aus, meist aus der Entwicklung.', 'Läuft oft versehentlich im Hintergrund weiter.'], python3: ['Führt ein Python-Programm aus.'],
    ReportCrash: ['Erstellt Berichte über abgestürzte Programme.', 'Dauerhafte Last heißt: Ein Programm stürzt ständig ab.'], spindump: ['Untersucht Programme, die nicht reagieren.'], Terminal: ['Kommandozeile.'], zsh: ['Kommandozeile.'], bash: ['Kommandozeile.'], Benchly: ['Dieses Programm.']
  };
  const win = {
    'System': ['Kern von Windows.'], 'explorer.exe': ['Desktop, Taskleiste und Dateifenster.'], 'svchost.exe': ['Sammelprozess für Windows-Dienste.'], 'dwm.exe': ['Zeichnet alle Fenster.'], 'MsMpEng.exe': ['Virenschutz Windows Defender.', 'Während einer Prüfung normal.'], 'SearchIndexer.exe': ['Windows-Suche.', 'Vorübergehend normal.'],
    'TiWorker.exe': ['Installiert Windows-Updates.', 'Vorübergehend normal.'], 'csrss.exe': ['Grundlegender Windows-Prozess.'], 'lsass.exe': ['Anmeldung und Sicherheit.'], 'OneDrive.exe': ['Cloud-Speicher von Microsoft.'], 'chrome.exe': ['Browser von Google.', 'Nicht benötigte Tabs schließen.'], 'msedge.exe': ['Browser von Microsoft.', 'Nicht benötigte Tabs schließen.']
  };
  /** → {text, tip, known} */
  function explain(p, platform) {
    const db = platform === 'win' ? win : mac, e = db[p.name] || db[p.app] || (/^mdworker/.test(p.name) ? db.mdworker : /^XProtect/.test(p.name) ? db.XProtect : null);
    if (e) return { text: e[0], tip: e[1] || '', known: true };
    if (/helper|renderer/i.test(p.name) && p.app) return { text: `Hilfsprozess von ${p.app}, zum Beispiel für ein Fenster oder einen Tab.`, tip: '', known: true };
    if (p.app) return { text: p.system ? `Gehört zu ${p.app}, einem Teil des Betriebssystems.` : `Gehört zum Programm ${p.app}.`, tip: '', known: true };
    if (p.system) return { text: 'Hintergrunddienst des Betriebssystems.', tip: '', known: false };
    return { text: 'Zu diesem Prozess liegt keine Beschreibung vor. Der Speicherort zeigt, woher er stammt.', tip: '', known: false };
  }
  g.ProcessDB = { explain };
  if (typeof module !== 'undefined') module.exports = g.ProcessDB;
})(typeof window !== 'undefined' ? window : globalThis);
