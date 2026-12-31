// Benchly für macOS: Fenster, Web-Oberfläche und Brücke zwischen beiden.
import AppKit
import WebKit

let releaseRepo = "cookiegeschmack/Benchly"

final class AppDelegate: NSObject, NSApplicationDelegate, WKScriptMessageHandler, WKScriptMessageHandlerWithReply, WKNavigationDelegate, NSWindowDelegate {
    let storage = Storage(), monitor = SystemMonitor(), sensors = Sensors(), processes = ProcessMonitor()
    let stage: Stage, runner: BenchRunner, updater: UpdateManager
    let prototype = (Bundle.main.infoDictionary?["BenchlyChannel"] as? String) == "prototype"
    private var window: NSWindow!, web: WKWebView!, metrics: DispatchSourceTimer?
    private let monitorQueue = DispatchQueue(label: "benchly.monitor", qos: .utility), processQueue = DispatchQueue(label: "benchly.processes", qos: .utility)
    private var driveStart: DriveCounters?      // Stick-Zähler beim Programmstart
    private var tracking = false, tick = 0, awake: NSObjectProtocol?      // Live-Werte: Sensoren nur lesen, solange die Oberfläche sie braucht. Benchmarks bleiben ungestört.
    private var driveHome: String { Drives.mountPoint(ofPath: Bundle.main.bundlePath) }

    override init() {
        stage = Stage(shaderSource: Bundle.main.url(forResource: "Shaders", withExtension: "metal").flatMap { try? String(contentsOf: $0, encoding: .utf8) })
        runner = BenchRunner(stage: stage, storage: storage)
        var c = UpdateConfig(appName: "Benchly", githubRepo: releaseRepo, supportDirectory: storage.dir)
        c.envPrefix = "BENCHLY"; c.portable = storage.portable; c.language = { "de" }
        if (Bundle.main.infoDictionary?["BenchlyChannel"] as? String) == "prototype" {
            c.portable = true; c.offerMoveToApplications = false      // Prototyp bleibt, wo er liegt
            c.feedURL = ProcessInfo.processInfo.environment["BENCHLY_UPDATE_FEED"].flatMap(URL.init(string:))
        }
        updater = UpdateManager(config: c)
        super.init()
    }

    func applicationDidFinishLaunching(_ n: Notification) {
        if storage.portable { driveStart = Drives.counters(ofPath: driveHome) }
        web = makeWeb()

        window = makeWindow(prototype ? "Benchly Prototyp" : "Benchly", size: NSSize(width: 1220, height: 800), min: NSSize(width: 960, height: 640), views: [StageView(layer: stage.layer), web])
        window.delegate = self; window.center(); window.makeKeyAndOrderFront(nil); NSApp.activate(ignoringOtherApps: true)

        updater.webView = web; updater.window = window
        runner.onLive = { [weak self] d in self?.emit("live", d) }
        buildMenu()
        load(web); startMetrics(); updater.runLaunchChecks()
    }

    /// Web-Oberfläche erzeugen. `extra`: zusätzliche Startwerte, z. B. für das Ergebnisfenster
    private func makeWeb(extra: String = "") -> WKWebView {
        let uc = WKUserContentController()
        uc.addScriptMessageHandler(self, contentWorld: .page, name: "benchly")
        if extra.isEmpty { for name in UpdateManager.messageNames { uc.add(self, name: name) } }      // Updates betreffen nur das Hauptfenster
        uc.addUserScript(WKUserScript(source: updater.bootstrapJS() + "window.__BENCHLY__ = \(json(bootInfo()));" + extra, injectionTime: .atDocumentStart, forMainFrameOnly: true))
        let cfg = WKWebViewConfiguration(); cfg.userContentController = uc
        cfg.websiteDataStore = .nonPersistent()             // keine Spuren auf fremden Rechnern; Einstellungen liegen in Benchly-Daten
        if prototype { cfg.preferences.setValue(true, forKey: "developerExtrasEnabled") }
        let w = WKWebView(frame: .zero, configuration: cfg)
        w.setValue(false, forKey: "drawsBackground"); w.navigationDelegate = self
        return w
    }
    private func load(_ w: WKWebView) {
        let dir = Bundle.main.resourceURL!.appendingPathComponent("app", isDirectory: true)
        w.loadFileURL(dir.appendingPathComponent("index.html"), allowingReadAccessTo: dir)
    }
    private func makeWindow(_ title: String, size: NSSize, min: NSSize, views: [NSView]) -> NSWindow {
        let w = NSWindow(contentRect: NSRect(origin: .zero, size: size), styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView], backing: .buffered, defer: false)
        w.title = title; w.titleVisibility = .hidden; w.titlebarAppearsTransparent = true; w.minSize = min; w.isReleasedWhenClosed = false
        w.appearance = NSAppearance(named: .darkAqua); w.backgroundColor = NSColor(red: 0.043, green: 0.051, blue: 0.075, alpha: 1)
        let root = NSView(frame: w.contentLayoutRect)
        for v in views { v.frame = root.bounds; v.autoresizingMask = [.width, .height]; root.addSubview(v) }
        w.contentView = root; let bar = w.frame.height - w.contentLayoutRect.height, grip = TitleGrip(frame: NSRect(x: 0, y: root.bounds.height - bar, width: root.bounds.width, height: bar))
        grip.below = views.last; grip.autoresizingMask = [.width, .minYMargin]; root.addSubview(grip); return w
    }

    // MARK: Eigenes Fenster „Alle Ergebnisse“, öffnet sich nur über „Mehr anzeigen“ oder das Menü

    private var resultsWindow: NSWindow?, resultsWeb: WKWebView?
    private func openResults(_ filter: [String: Any]?) {
        let f = (filter ?? [:]).compactMapValues { $0 as? String }
        if let w = resultsWindow {
            if filter != nil { resultsWeb?.evaluateJavaScript("window.Bridge&&Bridge.emit('resultsFilter',\(json(f)))") }
            w.makeKeyAndOrderFront(nil); return
        }
        let v = makeWeb(extra: "window.__BENCHLY_WINDOW__ = 'results'; window.__BENCHLY_FILTER__ = \(json(f));"); resultsWeb = v
        let screen = window.screen?.visibleFrame.size ?? NSSize(width: 1440, height: 900)
        let w = makeWindow("Alle Ergebnisse", size: NSSize(width: min(1440, screen.width - 60), height: min(880, screen.height - 60)), min: NSSize(width: 900, height: 560), views: [v])
        resultsWindow = w; w.center(); load(v); w.makeKeyAndOrderFront(nil)
    }
    @objc private func showResults() { openResults(nil) }
    /// Dem jeweils anderen Fenster mitteilen, dass sich Ergebnisse geändert haben
    private func resultsChanged(except: WKWebView?) {
        for w in [web, resultsWeb] where w !== except { w?.evaluateJavaScript("window.Bridge&&Bridge.emit('resultsChanged',{})") }
    }

    private func bootInfo() -> [String: Any] {
        ["settings": (try? JSONSerialization.jsonObject(with: Data(storage.settingsJSON.utf8))) ?? [:], "machine": SystemMonitor.machine(), "portable": storage.portable, "translocated": storage.translocated,
         "prototype": prototype, "build": (Bundle.main.infoDictionary?["BenchlyBuild"] as? String) ?? "", "dataDir": storage.dir.path, "homeDrive": Drives.describe(driveHome), "gpuError": stage.setupError ?? ""]
    }

    private func json(_ o: Any) -> String { (try? JSONSerialization.data(withJSONObject: o)).flatMap { String(data: $0, encoding: .utf8) } ?? "null" }
    private func emit(_ name: String, _ d: [String: Any]) {
        let js = "window.Bridge&&Bridge.emit(\(json([name]).dropFirst().dropLast()),\(json(d)))"
        DispatchQueue.main.async { [weak self] in self?.web.evaluateJavaScript(js) }
    }

    private func startMetrics() {
        let t = DispatchSource.makeTimerSource(queue: monitorQueue); t.schedule(deadline: .now() + 0.3, repeating: 0.5)
        t.setEventHandler { [weak self] in
            guard let self, self.stage.visible || self.tracking else { return }
            var d = self.monitor.sample(); self.tick += 1
            if self.tracking, self.tick % 2 == 0 { d["sensors"] = self.sensors.sample() }
            if self.storage.portable, let s = self.driveStart, let n = Drives.counters(ofPath: self.driveHome) { d["stick"] = ["read": Double(n.read &- s.read), "written": Double(n.written &- s.written), "own": Double(self.storage.ownBytesWritten)] }
            self.emit("metrics", d)
        }
        t.resume(); metrics = t
    }

    // MARK: Befehle aus der Oberfläche

    func userContentController(_ c: WKUserContentController, didReceive m: WKScriptMessage) { updater.handle(m) }

    func userContentController(_ c: WKUserContentController, didReceive m: WKScriptMessage, replyHandler: @escaping (Any?, String?) -> Void) {
        guard let b = m.body as? [String: Any], let cmd = b["cmd"] as? String else { replyHandler(nil, "Ungültige Anfrage"); return }
        let a = b["args"] as? [String: Any] ?? [:], str = { (k: String) in a[k] as? String ?? "" }
        let reply: (Any?) -> Void = { v in DispatchQueue.main.async { replyHandler(v ?? NSNull(), nil) } }
        let attempt: (() throws -> Any?) -> Void = { f in do { reply(try f()) } catch { replyHandler(nil, error.localizedDescription) } }
        switch cmd {
        case "startTest": runner.start(a, done: reply)
        case "cancelTest": runner.cancel(); reply(true)
        case "session":
            let on = a["on"] as? Bool ?? false
            runner.session(on); if !on { runner.cleanup() }
            fullscreen(on) { reply(true) }          // antwortet erst nach der Animation, damit sie nicht mitgemessen wird
        case "openApps": reply(AppCloser.list())
        case "closeApps": AppCloser.close((a["apps"] as? [[String: Any]]) ?? [], done: { reply(["remaining": $0]) })
        case "track":
            let on = a["on"] as? Bool ?? false, record = a["record"] as? Bool ?? false
            monitorQueue.async { [weak self] in self?.tracking = on; reply(true) }
            // Eine Aufzeichnung läuft auch hinter anderen Fenstern weiter. macOS würde Benchly sonst nach kurzer Zeit ausbremsen.
            if on && record { if awake == nil { awake = ProcessInfo.processInfo.beginActivity(options: .userInitiatedAllowingIdleSystemSleep, reason: "Aufzeichnung läuft") } }
            else if let t = awake { ProcessInfo.processInfo.endActivity(t); awake = nil }
        case "saveText":
            let p = NSSavePanel(), text = str("text"); p.nameFieldStringValue = str("name"); p.canCreateDirectories = true
            p.beginSheetModal(for: window) { r in
                guard r == .OK, let u = p.url else { reply(["cancelled": true]); return }
                do { try text.write(to: u, atomically: true, encoding: .utf8); reply(["ok": true, "path": u.path]) } catch { reply(["ok": false, "message": error.localizedDescription]) }
            }
        case "volumes": monitorQueue.async { reply(Drives.all()) }
        case "facts": processQueue.async { reply(SystemMonitor.facts()) }
        case "processes": processQueue.async { [processes] in reply(processes.sample()) }
        case "icon": reply(processes.icon(str("path")))
        case "terminate":
            let pid = pid_t((a["pid"] as? NSNumber)?.int32Value ?? -1), start = (a["start"] as? NSNumber)?.doubleValue ?? 0, force = a["force"] as? Bool ?? false
            DispatchQueue.global(qos: .userInitiated).async { [processes] in reply(processes.terminate(pid: pid, start: start, force: force)) }
        case "reveal":
            let p = str("path"); guard p.hasPrefix("/"), FileManager.default.fileExists(atPath: p) else { reply(false); return }
            NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: p)]); reply(true)
        case "openSettings":
            let pane = ["login": "com.apple.LoginItems-Settings.extension", "storage": "com.apple.settings.Storage", "battery": "com.apple.Battery-Settings.extension"][str("pane")]
            if let pane, let u = URL(string: "x-apple.systempreferences:\(pane)") { NSWorkspace.shared.open(u) }; reply(pane != nil)
        case "openActivityMonitor": NSWorkspace.shared.open(URL(fileURLWithPath: "/System/Applications/Utilities/Activity Monitor.app")); reply(true)
        case "installToDrive": DispatchQueue.global(qos: .userInitiated).async { reply(PortableInstaller.install(to: str("volume"), repo: releaseRepo)) }
        case "openData": NSWorkspace.shared.open(storage.dir); reply(true)
        case "saveSettings": attempt { try self.storage.saveSettings(a["data"] as? [String: Any] ?? [:]); return true }
        case "saveResult": attempt { try self.storage.saveResult(str("id"), a["data"] as? [String: Any] ?? [:]); self.resultsChanged(except: m.webView); return true }
        case "listResults": reply(storage.listResults().map(SystemMonitor.withModelName))
        case "importScan": DispatchQueue.global(qos: .userInitiated).async { [storage] in reply(ResultImporter.scan(own: storage.results)) }
        case "importChoose": ResultImporter.choose(window: window, own: storage.results, done: reply)
        case "deleteResult": attempt { try self.storage.deleteResult(str("id")); self.resultsChanged(except: m.webView); return true }
        case "openResults": openResults(a["filter"] as? [String: Any] ?? [:]); reply(true)
        default: replyHandler(nil, "Unbekannter Befehl: \(cmd)")
        }
    }

    // MARK: Fenster & Menü

    private var fullscreenByUs = false, fullscreenDone: (() -> Void)?
    /// Schaltet für Tests auf Vollbild und danach zurück. War das Fenster vorher schon im Vollbild, bleibt es dabei.
    private func fullscreen(_ on: Bool, _ done: @escaping () -> Void) {
        let isFull = window.styleMask.contains(.fullScreen)
        if on { guard !isFull else { done(); return }; fullscreenByUs = true; NSApp.activate(ignoringOtherApps: true) }
        else { let ours = fullscreenByUs; fullscreenByUs = false; guard ours, isFull else { done(); return } }
        var called = false
        let once = { [weak self] in if !called { called = true; self?.fullscreenDone = nil; done() } }
        fullscreenDone = once
        window.toggleFullScreen(nil)
        DispatchQueue.main.asyncAfter(deadline: .now() + 3, execute: once)     // Sicherheitsnetz, falls macOS den Wechsel ablehnt
    }
    func windowDidEnterFullScreen(_ n: Notification) { fullscreenDone?() }
    func windowDidExitFullScreen(_ n: Notification) { fullscreenDone?() }

    func webView(_ w: WKWebView, decidePolicyFor n: WKNavigationAction, decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) { decisionHandler(n.request.url?.isFileURL == true ? .allow : .cancel) }
    func windowDidChangeOcclusionState(_ n: Notification) { stage.visible = window.occlusionState.contains(.visible); emit("visibility", ["visible": stage.visible]) }
    func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { true }
    func applicationShouldTerminate(_ s: NSApplication) -> NSApplication.TerminateReply {
        if updater.isTerminatingForUpdate || !runner.isRunning { return .terminateNow }
        runner.cancel()       // laufenden Test beenden, damit die Testdatei sicher gelöscht wird
        DispatchQueue.global().async { [runner] in for _ in 0..<40 where runner.isRunning { usleep(50_000) }; DispatchQueue.main.async { s.reply(toApplicationShouldTerminate: true) } }
        return .terminateLater
    }
    func applicationWillTerminate(_ n: Notification) { runner.cleanup() }
    /// Klick aufs Dock-Symbol holt das Hauptfenster zurück, falls nur noch das Ergebnisfenster offen ist
    func applicationShouldHandleReopen(_ s: NSApplication, hasVisibleWindows: Bool) -> Bool { if !window.isVisible { window.makeKeyAndOrderFront(nil) }; return true }
    @objc private func checkForUpdates() { updater.triggerManualCheck() }

    private func buildMenu() {
        let main = NSMenu(), name = window.title
        func menu(_ title: String, _ items: [(String, Selector?, String)]) { let i = NSMenuItem(), m = NSMenu(title: title); for (t, s, k) in items { t == "-" ? m.addItem(.separator()) : { _ = m.addItem(withTitle: t, action: s, keyEquivalent: k) }() }; i.submenu = m; main.addItem(i) }
        menu(name, [("Über \(name)", #selector(NSApplication.orderFrontStandardAboutPanel(_:)), ""), ("Nach Updates suchen…", #selector(checkForUpdates), "u"), ("-", nil, ""), ("\(name) ausblenden", #selector(NSApplication.hide(_:)), "h"), ("\(name) beenden", #selector(NSApplication.terminate(_:)), "q")])
        menu("Bearbeiten", [("Kopieren", #selector(NSText.copy(_:)), "c"), ("Einsetzen", #selector(NSText.paste(_:)), "v"), ("Alles auswählen", #selector(NSText.selectAll(_:)), "a")])
        menu("Fenster", [("Alle Ergebnisse", #selector(showResults), "e"), ("-", nil, ""), ("Im Dock ablegen", #selector(NSWindow.performMiniaturize(_:)), "m"), ("Vollbild", #selector(NSWindow.toggleFullScreen(_:)), "f"), ("Schließen", #selector(NSWindow.performClose(_:)), "w")])
        NSApp.mainMenu = main
    }
}

/// Trägt die Metal-Ebene und hält ihre Pixelgröße passend zum Fenster
final class StageView: NSView {
    private let metal: CAMetalLayer
    init(layer m: CAMetalLayer) { metal = m; super.init(frame: .zero); layer = m; wantsLayer = true }
    required init?(coder: NSCoder) { fatalError() }
    /// Die Anzeige hat immer gleich viele Bildpunkte, egal ob Fenster, Vollbild oder 5K-Monitor. Sonst würde ein großer Bildschirm das Ergebnis drücken.
    private func resize() {
        let w = max(1, bounds.width), h = max(1, bounds.height), k = (Stage.displayPixels / (w * h)).squareRoot()
        metal.drawableSize = CGSize(width: max(1, (w * k).rounded()), height: max(1, (h * k).rounded()))
    }
    override func setFrameSize(_ s: NSSize) { super.setFrameSize(s); resize() }
    override func viewDidChangeBackingProperties() { super.viewDidChangeBackingProperties(); resize() }
}

/// Unsichtbarer Griff auf Höhe der Titelleiste. Die Web-Oberfläche darunter schluckt sonst jeden Klick, und das Fenster ließe sich nicht verschieben.
final class TitleGrip: NSView {
    weak var below: NSView?
    override var mouseDownCanMoveWindow: Bool { false }      // verschoben wird unten selbst
    override func acceptsFirstMouse(for e: NSEvent?) -> Bool { true }
    override func hitTest(_ p: NSPoint) -> NSView? { window?.styleMask.contains(.fullScreen) == true ? nil : super.hitTest(p) }      // im Vollbild gibt es nichts zu verschieben
    override func mouseDown(with e: NSEvent) {
        guard e.clickCount == 2 else { window?.performDrag(with: e); return }
        switch UserDefaults.standard.string(forKey: "AppleActionOnDoubleClick") { case "None": break; case "Minimize": window?.performMiniaturize(nil); default: window?.performZoom(nil) }      // wie in den Systemeinstellungen gewählt
    }
    override func scrollWheel(with e: NSEvent) { below?.scrollWheel(with: e) }
}

let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()
