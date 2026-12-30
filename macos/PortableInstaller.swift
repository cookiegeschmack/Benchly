// Kopiert Benchly auf ein externes Laufwerk: <Laufwerk>/Benchly/Benchly.app plus Datenordner daneben.
// Dazu kommt die aktuelle Benchly.exe aus dem neuesten Release, damit der Stick auch an Windows-PCs läuft.
import Foundation
import CryptoKit

enum PortableInstaller {
    private static func run(_ tool: String, _ args: [String]) -> Bool {
        let p = Process(); p.executableURL = URL(fileURLWithPath: tool); p.arguments = args; p.standardOutput = FileHandle.nullDevice; p.standardError = FileHandle.nullDevice
        guard (try? p.run()) != nil else { return false }; p.waitUntilExit(); return p.terminationStatus == 0
    }
    static func size(_ url: URL) -> Int64 {
        guard let e = FileManager.default.enumerator(at: url, includingPropertiesForKeys: [.fileSizeKey]) else { return 0 }
        return e.reduce(0) { $0 + Int64((($1 as? URL).flatMap { try? $0.resourceValues(forKeys: [.fileSizeKey]).fileSize }) ?? 0) }
    }

    /// Neue Fassung an ihren Platz schieben. Klappt das nicht, bleibt die alte erhalten.
    private static func swap(_ tmp: URL, _ dest: URL) throws {
        let fm = FileManager.default, old = dest.deletingLastPathComponent().appendingPathComponent(".alt-\(getpid()).\(dest.pathExtension)")
        if fm.fileExists(atPath: dest.path) { try fm.moveItem(at: dest, to: old) }
        do { try fm.moveItem(at: tmp, to: dest) } catch { try? fm.moveItem(at: old, to: dest); throw error }
        try? fm.removeItem(at: old)
    }

    // ───────── Windows-Version ─────────
    private struct Problem: Error { let text: String; init(_ t: String) { text = t } }
    private static func sha256(_ d: Data) -> String { SHA256.hash(data: d).map { String(format: "%02x", $0) }.joined() }
    private static func fetch(_ url: URL, timeout: TimeInterval) throws -> Data {
        var req = URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 10); req.setValue("Benchly-Updater", forHTTPHeaderField: "User-Agent")
        let c = URLSessionConfiguration.ephemeral; c.timeoutIntervalForResource = timeout; let s = URLSession(configuration: c), sem = DispatchSemaphore(value: 0); defer { s.finishTasksAndInvalidate() }
        var body: Data?, status = 0; s.dataTask(with: req) { d, r, _ in body = d; status = (r as? HTTPURLResponse)?.statusCode ?? 0; sem.signal() }.resume(); sem.wait()
        guard status != 0 else { throw Problem("GitHub ist nicht erreichbar. Prüfe die Internetverbindung") }
        guard status == 200, let b = body else { throw Problem("GitHub antwortet gerade nicht (Fehler \(status))") }
        return b
    }
    /// Versionsnummer aus den Dateiangaben einer exe
    static func version(ofExe d: Data) -> String? {
        guard let key = "ProductVersion\0".data(using: .utf16LittleEndian), let r = d.range(of: key, options: .backwards) else { return nil }
        var s = ""; for i in stride(from: r.upperBound, to: min(r.upperBound + 64, d.endIndex - 1), by: 2) { let c = UInt16(d[i]) | UInt16(d[i + 1]) << 8; if c == 0 { if s.isEmpty { continue } else { break } }; guard let u = UnicodeScalar(c) else { return nil }; s.unicodeScalars.append(u) }
        return s.range(of: "^[0-9]+(\\.[0-9]+)+$", options: .regularExpression) == nil ? nil : s
    }
    /// Legt die neueste veröffentlichte Benchly.exe in den Ordner und liefert ihre Version. Eine gleiche oder neuere Datei bleibt liegen.
    static func addWindows(to folder: URL, feed: URL) throws -> String {
        let fm = FileManager.default, name = "Benchly.exe", dest = folder.appendingPathComponent(name), tmp = folder.appendingPathComponent(".neu-\(getpid()).exe")
        // Kurz nach einem Release baut GitHub die exe noch. Dann zählt das vorige, die exe aktualisiert sich unter Windows selbst.
        let body = try fetch(feed, timeout: 20), list = (try? JSONSerialization.jsonObject(with: body)) as? [[String: Any]] ?? []
        var found: (tag: String, url: URL, hash: String)?
        for r in list where found == nil && r["draft"] as? Bool != true && r["prerelease"] as? Bool != true {
            if let a = (r["assets"] as? [[String: Any]])?.first(where: { $0["name"] as? String == name }), let tag = r["tag_name"] as? String, let u = (a["browser_download_url"] as? String).flatMap(URL.init(string:)), let h = a["digest"] as? String, h.hasPrefix("sha256:") { found = (tag.trimmingCharacters(in: CharacterSet(charactersIn: "vV")), u, h.dropFirst(7).lowercased()) }
        }
        guard let new = found else { throw Problem("Auf GitHub liegt gerade keine") }
        if let have = try? Data(contentsOf: dest) { if sha256(have) == new.hash { return new.tag }; if let v = version(ofExe: have), v.compare(new.tag, options: .numeric) == .orderedDescending { return v } }
        let exe = try fetch(new.url, timeout: 120); guard sha256(exe) == new.hash else { throw Problem("Der Download war beschädigt") }
        defer { for f in [tmp, folder.appendingPathComponent("._" + tmp.lastPathComponent), folder.appendingPathComponent("._" + name)] { try? fm.removeItem(at: f) } }      // „._“: Zusatzattribute, die macOS auf exFAT danebenlegt
        do { try exe.write(to: tmp); guard let back = try? Data(contentsOf: tmp), sha256(back) == new.hash else { throw Problem("Die Kopie ist beschädigt") }; try swap(tmp, dest) } catch let p as Problem { throw p } catch { throw Problem(error.localizedDescription) }
        return new.tag
    }

    static func install(to volume: String, repo: String) -> [String: Any] {
        func no(_ m: String) -> [String: Any] { ["ok": false, "message": m] }
        let fm = FileManager.default
        guard let v = Drives.all().first(where: { $0["path"] as? String == volume }), v["external"] as? Bool == true else { return no("Das Laufwerk ist nicht mehr angeschlossen.") }
        guard v["readOnly"] as? Bool != true else { return no("Das Laufwerk ist schreibgeschützt. NTFS-Sticks kann der Mac nur lesen: Formatiere ihn als exFAT.") }
        let src = Bundle.main.bundleURL, need = size(src) + 20_000_000
        guard ((v["free"] as? NSNumber)?.int64Value ?? 0) > need else { return no("Auf dem Laufwerk ist zu wenig Platz.") }
        let folder = URL(fileURLWithPath: volume).appendingPathComponent("Benchly", isDirectory: true), dest = folder.appendingPathComponent(src.lastPathComponent)
        let tmp = folder.appendingPathComponent(".neu-\(getpid()).app")
        do {
            try fm.createDirectory(at: folder.appendingPathComponent(Storage.folderName).appendingPathComponent("Ergebnisse"), withIntermediateDirectories: true)
            defer { try? fm.removeItem(at: tmp) }
            // Ohne Zusatzattribute kopieren: exFAT würde sie als „._“-Dateien ablegen und damit die Signatur beschädigen
            guard run("/usr/bin/ditto", ["--norsrc", "--noextattr", "--noqtn", src.path, tmp.path]) else { return no("Benchly konnte nicht kopiert werden. Ist genug Platz auf dem Laufwerk?") }
            guard run("/usr/bin/codesign", ["--verify", "--strict", tmp.path]) else { return no("Die Kopie ist beschädigt. Prüfe das Laufwerk mit dem Festplattendienstprogramm.") }
            try swap(tmp, dest); let name = v["name"] as? String ?? ""
            do { let w = try addWindows(to: folder, feed: URL(string: "https://api.github.com/repos/\(repo)/releases?per_page=10")!); return ["ok": true, "path": dest.path, "windows": w, "message": "Benchly liegt jetzt für Mac und Windows (Version \(w)) auf „\(name)“ im Ordner „Benchly“."] }
            catch { return ["ok": true, "path": dest.path, "message": "Die Mac-Version liegt auf „\(name)“, die aktuelle Windows-Version fehlt noch: \((error as? Problem)?.text ?? error.localizedDescription). Kopiere später einfach noch einmal."] }
        } catch { return no("Kopieren fehlgeschlagen: \(error.localizedDescription)") }
    }
}
