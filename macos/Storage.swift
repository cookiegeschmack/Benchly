// Speicherort der Daten. Vom USB-Stick gestartet bleibt alles im Ordner „Benchly-Daten“ neben der App.
import Foundation

final class Storage {
    static let folderName = "Benchly-Daten"
    let dir: URL, portable: Bool, translocated: Bool
    var results: URL { dir.appendingPathComponent("Ergebnisse", isDirectory: true) }
    private var settingsURL: URL { dir.appendingPathComponent("einstellungen.json") }
    private(set) var ownBytesWritten: UInt64 = 0     // von Benchly selbst gespeicherte Daten in dieser Sitzung

    init() {
        let app = Bundle.main.bundleURL, parent = app.deletingLastPathComponent(), fm = FileManager.default
        translocated = app.path.contains("/AppTranslocation/")
        let beside = parent.appendingPathComponent(Storage.folderName, isDirectory: true)
        let external = Drives.mountPoint(ofPath: app.path).hasPrefix("/Volumes/")
        portable = !translocated && fm.isWritableFile(atPath: parent.path) && (external || fm.fileExists(atPath: beside.path))
        dir = portable ? beside : fm.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Benchly", isDirectory: true)
        try? fm.createDirectory(at: results, withIntermediateDirectories: true)
    }

    private func write(_ data: Data, _ url: URL) throws { try data.write(to: url, options: .atomic); ownBytesWritten += UInt64(data.count) }

    var settingsJSON: String {
        guard let d = try? Data(contentsOf: settingsURL), (try? JSONSerialization.jsonObject(with: d)) is [String: Any], let s = String(data: d, encoding: .utf8) else { return "{}" }
        return s
    }
    func saveSettings(_ o: [String: Any]) throws {
        let d = try JSONSerialization.data(withJSONObject: o, options: [.sortedKeys])
        if (try? Data(contentsOf: settingsURL)) != d { try write(d, settingsURL) }   // schont den Stick: nur bei Änderungen schreiben
    }

    private func file(_ id: String) -> URL? {
        guard !id.isEmpty, id.allSatisfy({ $0.isASCII && ($0.isLetter || $0.isNumber || $0 == "-" || $0 == "_") }) else { return nil }
        return results.appendingPathComponent(id + ".json")
    }
    func saveResult(_ id: String, _ o: [String: Any]) throws {
        guard let url = file(id) else { throw NSError(domain: "Benchly", code: 1, userInfo: [NSLocalizedDescriptionKey: "Ungültiger Name"]) }
        try write(JSONSerialization.data(withJSONObject: o, options: [.prettyPrinted, .sortedKeys]), url)
    }
    func listResults() -> [[String: Any]] {
        ((try? FileManager.default.contentsOfDirectory(at: results, includingPropertiesForKeys: nil)) ?? [])
            .filter { $0.pathExtension == "json" && !$0.lastPathComponent.hasPrefix(".") }.sorted { $0.lastPathComponent > $1.lastPathComponent }
            .compactMap { (try? Data(contentsOf: $0)).flatMap { try? JSONSerialization.jsonObject(with: $0) as? [String: Any] } }
    }
    func deleteResult(_ id: String) throws { if let url = file(id) { try FileManager.default.removeItem(at: url) } }
}
