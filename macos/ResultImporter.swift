// Findet Benchly-Ergebnisse auf angeschlossenen Laufwerken oder in einem gewählten Ordner. Liest nur, ändert dort nie etwas.
import AppKit

enum ResultImporter {
    private static let places = ["Benchly/\(Storage.folderName)/Ergebnisse", "\(Storage.folderName)/Ergebnisse", "Ergebnisse", ""]
    private static let pattern = try! NSRegularExpression(pattern: "^\\d{4}-\\d{2}-\\d{2}_\\d{2}-\\d{2}-\\d{2}(-\\d{1,3})?\\.json$")
    private static func isResult(_ n: String) -> Bool { pattern.firstMatch(in: n, range: NSRange(n.startIndex..., in: n)) != nil }

    /// Alle Ergebnisse unterhalb von `root`. Andere Dateien werden nicht geöffnet.
    private static func read(_ root: URL, name: String, own: URL, everywhere: Bool) -> [String: Any]? {
        let fm = FileManager.default; var results: [[String: Any]] = [], broken = 0, found = false
        for p in everywhere ? places : Array(places.prefix(2)) {
            let dir = p.isEmpty ? root : root.appendingPathComponent(p, isDirectory: true)
            guard dir.resolvingSymlinksInPath().path != own.resolvingSymlinksInPath().path, let files = try? fm.contentsOfDirectory(at: dir, includingPropertiesForKeys: [.isRegularFileKey, .fileSizeKey]) else { continue }
            for f in files.filter({ isResult($0.lastPathComponent) }).prefix(3000) {
                found = true
                guard let v = try? f.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey]), v.isRegularFile == true, (v.fileSize ?? .max) < 2_000_000,
                      let d = try? Data(contentsOf: f), let o = (try? JSONSerialization.jsonObject(with: d)) as? [String: Any] else { broken += 1; continue }
                results.append(SystemMonitor.withModelName(o))
            }
        }
        return found ? ["name": name, "results": results, "broken": broken] : nil
    }

    /// Externe Laufwerke durchsuchen. `denied`: Laufwerke, auf die macOS den Zugriff verweigert.
    static func scan(own: URL) -> [String: Any] {
        var sources: [[String: Any]] = [], denied: [String] = []
        for v in Drives.all() where v["external"] as? Bool == true {
            guard let path = v["path"] as? String else { continue }; let name = v["name"] as? String ?? path
            do { _ = try FileManager.default.contentsOfDirectory(atPath: path) } catch { denied.append(name); continue }
            if let s = read(URL(fileURLWithPath: path), name: name, own: own, everywhere: false) { sources.append(s) }
        }
        return ["sources": sources, "denied": denied]
    }

    static func choose(window: NSWindow, own: URL, done: @escaping ([String: Any]) -> Void) {
        let p = NSOpenPanel(); p.canChooseDirectories = true; p.canChooseFiles = false; p.allowsMultipleSelection = false
        p.message = "Wähle den USB-Stick oder den Ordner „Benchly“ mit den Ergebnissen."; p.prompt = "Auswählen"
        p.beginSheetModal(for: window) { r in
            guard r == .OK, let url = p.url else { done(["cancelled": true]); return }
            DispatchQueue.global(qos: .userInitiated).async { done(["sources": read(url, name: FileManager.default.displayName(atPath: url.path), own: own, everywhere: true).map { [$0] } ?? [], "denied": [String]()]) }
        }
    }
}
