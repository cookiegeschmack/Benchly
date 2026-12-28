// Benchly für macOS: Fenster, Web-Oberfläche und Brücke zwischen beiden.
import AppKit
import WebKit

let releaseRepo = "cookiegeschmack/Benchly"

final class AppDelegate: NSObject, NSApplicationDelegate, WKScriptMessageHandler, WKScriptMessageHandlerWithReply, WKNavigationDelegate, NSWindowDelegate {
    let storage = Storage(), monitor = SystemMonitor(), processes = ProcessMonitor()
    let stage: Stage, runner: BenchRunner, updater: UpdateManager
    let prototype = (Bundle.main.infoDictionary?["BenchlyChannel"] as? String) == "prototype"
    private var window: NSWindow!, web: WKWebView!, metrics: DispatchSourceTimer?
    private let monitorQueue = DispatchQueue(label: "benchly.monitor", qos: .utility), processQueue = DispatchQueue(label: "benchly.processes", qos: .utility)
    private var driveStart: DriveCounters?      // Stick-Zähler beim Programmstart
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
        let uc = WKUserContentController()
        uc.addScriptMessageHandler(self, contentWorld: .page, name: "benchly")
        for name in UpdateManager.messageNames { uc.add(self, name: name) }
        uc.addUserScript(WKUserScript(source: updater.bootstrapJS() + "window.__BENCHLY__ = \(json(bootInfo()));", injectionTime: .atDocumentStart, forMainFrameOnly: true))
        let cfg = WKWebViewConfiguration(); cfg.userContentController = uc
        cfg.websiteDataStore = .nonPersistent()             // keine Spuren auf fremden Rechnern; Einstellungen liegen in Benchly-Daten
        if prototype { cfg.preferences.setValue(true, forKey: "developerExtrasEnabled") }
        web = WKWebView(frame: .zero, configuration: cfg)
        web.setValue(false, forKey: "drawsBackground"); web.navigationDelegate = self; web.autoresizingMask = [.width, .height]

        window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1220, height: 800), styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView], backing: .buffered, defer: false)
        window.title = prototype ? "Benchly Prototyp" : "Benchly"; window.titleVisibility = .hidden; window.titlebarAppearsTransparent = true
        window.minSize = NSSize(width: 960, height: 640); window.appearance = NSAppearance(named: .darkAqua); window.backgroundColor = NSColor(red: 0.043, green: 0.051, blue: 0.075, alpha: 1)
        window.isReleasedWhenClosed = false; window.delegate = self
        let root = NSView(frame: window.contentLayoutRect), canvas = StageView(layer: stage.layer)
        for v in [canvas, web!] as [NSView] { v.frame = root.bounds; v.autoresizingMask = [.width, .height]; root.addSubview(v) }
        window.contentView = root; window.center(); window.makeKeyAndOrderFront(nil); NSApp.activate(ignoringOtherApps: true)

        updater.webView = web; updater.window = window
        runner.onLive = { [weak self] d in self?.emit("live", d) }
        buildMenu()
        let dir = Bundle.main.resourceURL!.appendingPathComponent("app", isDirectory: true)
        web.loadFileURL(dir.appendingPathComponent("index.html"), allowingReadAccessTo: dir)
        startMetrics(); updater.runLaunchChecks()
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
            guard let self, self.stage.visible else { return }
            var d = self.monitor.sample()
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
        case "installToDrive": DispatchQueue.global(qos: .userInitiated).async { reply(PortableInstaller.install(to: str("volume"))) }
        case "openData": NSWorkspace.shared.open(storage.dir); reply(true)
        case "saveSettings": attempt { try self.storage.saveSettings(a["data"] as? [String: Any] ?? [:]); return true }
        case "saveResult": attempt { try self.storage.saveResult(str("id"), a["data"] as? [String: Any] ?? [:]); return true }
        case "listResults": reply(storage.listResults().map(SystemMonitor.withModelName))
        case "importScan": DispatchQueue.global(qos: .userInitiated).async { [storage] in reply(ResultImporter.scan(own: storage.results)) }
        case "importChoose": ResultImporter.choose(window: window, own: storage.results, done: reply)
        case "deleteResult": attempt { try self.storage.deleteResult(str("id")); return true }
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
    @objc private func checkForUpdates() { updater.triggerManualCheck() }

    private func buildMenu() {
        let main = NSMenu(), name = window.title
        func menu(_ title: String, _ items: [(String, Selector?, String)]) { let i = NSMenuItem(), m = NSMenu(title: title); for (t, s, k) in items { t == "-" ? m.addItem(.separator()) : { _ = m.addItem(withTitle: t, action: s, keyEquivalent: k) }() }; i.submenu = m; main.addItem(i) }
        menu(name, [("Über \(name)", #selector(NSApplication.orderFrontStandardAboutPanel(_:)), ""), ("Nach Updates suchen…", #selector(checkForUpdates), "u"), ("-", nil, ""), ("\(name) ausblenden", #selector(NSApplication.hide(_:)), "h"), ("\(name) beenden", #selector(NSApplication.terminate(_:)), "q")])
        menu("Bearbeiten", [("Kopieren", #selector(NSText.copy(_:)), "c"), ("Einsetzen", #selector(NSText.paste(_:)), "v"), ("Alles auswählen", #selector(NSText.selectAll(_:)), "a")])
        menu("Fenster", [("Im Dock ablegen", #selector(NSWindow.performMiniaturize(_:)), "m"), ("Vollbild", #selector(NSWindow.toggleFullScreen(_:)), "f"), ("Schließen", #selector(NSWindow.performClose(_:)), "w")])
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

let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.setActivationPolicy(.regular)
app.run()
