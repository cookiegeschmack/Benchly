// Vor einem Test auf Wunsch andere geöffnete Programme schließen. Immer höflich (wie ⌘Q), nie erzwungen:
// Programme mit ungesicherten Änderungen fragen dadurch selbst nach.
import AppKit

enum AppCloser {
    /// Programme mit Dock-Symbol, ohne Finder und Benchly. Reine Menüleisten-Helfer und Systemdienste gehören bewusst nicht dazu.
    private static func candidates() -> [NSRunningApplication] {
        NSWorkspace.shared.runningApplications.filter { a in
            let id = a.bundleIdentifier ?? ""
            return a.activationPolicy == .regular && !a.isTerminated && a.processIdentifier > 1 && a.processIdentifier != getpid()
                && id != "com.apple.finder" && !id.hasPrefix("io.github.cookiegeschmack.benchly") && !ProcessMonitor.critical.contains(a.executableURL?.lastPathComponent ?? "")
        }
    }

    static func list() -> [[String: Any]] {
        candidates().map { ["pid": Int($0.processIdentifier), "name": $0.localizedName ?? "Programm", "path": $0.bundleURL?.path ?? ""] }
            .sorted { ($0["name"] as! String).localizedCaseInsensitiveCompare($1["name"] as! String) == .orderedAscending }
    }

    /// Beendet genau die übergebenen Programme und meldet nach spätestens 8 Sekunden die Namen derer, die noch laufen.
    static func close(_ wanted: [[String: Any]], done: @escaping ([String]) -> Void) {
        let targets = candidates().filter { a in wanted.contains { ($0["pid"] as? NSNumber)?.int32Value == a.processIdentifier && ($0["path"] as? String) == (a.bundleURL?.path ?? "") } }
        targets.forEach { $0.terminate() }
        let list = targets.map { ($0.processIdentifier, $0.localizedName ?? "Programm") }
        DispatchQueue.global(qos: .userInitiated).async {
            var left = list; let end = Date().addingTimeInterval(8)
            while !left.isEmpty, Date() < end { usleep(150_000); left = left.filter { kill($0.0, 0) == 0 } }
            done(left.map { $0.1 })
        }
    }
}
