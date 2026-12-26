// Kopiert Benchly auf ein externes Laufwerk: <Laufwerk>/Benchly/Benchly.app plus Datenordner daneben.
import Foundation

enum PortableInstaller {
    private static func run(_ tool: String, _ args: [String]) -> Bool {
        let p = Process(); p.executableURL = URL(fileURLWithPath: tool); p.arguments = args; p.standardOutput = FileHandle.nullDevice; p.standardError = FileHandle.nullDevice
        guard (try? p.run()) != nil else { return false }; p.waitUntilExit(); return p.terminationStatus == 0
    }
    static func size(_ url: URL) -> Int64 {
        guard let e = FileManager.default.enumerator(at: url, includingPropertiesForKeys: [.fileSizeKey]) else { return 0 }
        return e.reduce(0) { $0 + Int64((($1 as? URL).flatMap { try? $0.resourceValues(forKeys: [.fileSizeKey]).fileSize }) ?? 0) }
    }

    static func install(to volume: String) -> [String: Any] {
        func no(_ m: String) -> [String: Any] { ["ok": false, "message": m] }
        let fm = FileManager.default
        guard let v = Drives.all().first(where: { $0["path"] as? String == volume }), v["external"] as? Bool == true else { return no("Das Laufwerk ist nicht mehr angeschlossen.") }
        guard v["readOnly"] as? Bool != true else { return no("Das Laufwerk ist schreibgeschützt. NTFS-Sticks kann der Mac nur lesen: Formatiere ihn als exFAT.") }
        let src = Bundle.main.bundleURL, need = size(src) + 20_000_000
        guard ((v["free"] as? NSNumber)?.int64Value ?? 0) > need else { return no("Auf dem Laufwerk ist zu wenig Platz.") }
        let folder = URL(fileURLWithPath: volume).appendingPathComponent("Benchly", isDirectory: true), dest = folder.appendingPathComponent(src.lastPathComponent)
        let tmp = folder.appendingPathComponent(".neu-\(getpid()).app"), old = folder.appendingPathComponent(".alt-\(getpid()).app")
        do {
            try fm.createDirectory(at: folder.appendingPathComponent(Storage.folderName).appendingPathComponent("Ergebnisse"), withIntermediateDirectories: true)
            defer { try? fm.removeItem(at: tmp) }
            // Ohne Zusatzattribute kopieren: exFAT würde sie als „._“-Dateien ablegen und damit die Signatur beschädigen
            guard run("/usr/bin/ditto", ["--norsrc", "--noextattr", "--noqtn", src.path, tmp.path]) else { return no("Benchly konnte nicht kopiert werden. Ist genug Platz auf dem Laufwerk?") }
            guard run("/usr/bin/codesign", ["--verify", "--strict", tmp.path]) else { return no("Die Kopie ist beschädigt. Prüfe das Laufwerk mit dem Festplattendienstprogramm.") }
            if fm.fileExists(atPath: dest.path) { try fm.moveItem(at: dest, to: old) }
            do { try fm.moveItem(at: tmp, to: dest) } catch { try? fm.moveItem(at: old, to: dest); throw error }
            try? fm.removeItem(at: old)
            return ["ok": true, "path": dest.path, "message": "Benchly liegt jetzt auf „\(v["name"] as? String ?? "")“ im Ordner „Benchly“."]
        } catch { return no("Kopieren fehlgeschlagen: \(error.localizedDescription)") }
    }
}
