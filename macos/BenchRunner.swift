// Führt immer genau einen Test aus und meldet währenddessen Live-Werte. Die Reihenfolge bestimmt die Oberfläche.
import Foundation

final class BenchRunner {
    static let testFileName = ".benchly-test.tmp"
    private let stage: Stage, storage: Storage
    private let queue = DispatchQueue(label: "benchly.runner", qos: .userInitiated)
    private let lock = NSLock()
    private var job: OpaquePointer?, gpuRunning = false, running = false
    private var activity: NSObjectProtocol?
    private var usedFiles: Set<String> = []
    var onLive: (([String: Any]) -> Void)?

    init(stage: Stage, storage: Storage) { self.stage = stage; self.storage = storage; removeLeftovers() }

    var isRunning: Bool { lock.withLock { running } }

    /// Während einer Testreihe Bildschirm und Rechner wach halten
    func session(_ on: Bool) {
        if on, activity == nil { activity = ProcessInfo.processInfo.beginActivity(options: [.userInitiated, .idleDisplaySleepDisabled, .latencyCritical], reason: "Benchmark läuft") }
        if !on, let a = activity { ProcessInfo.processInfo.endActivity(a); activity = nil }
    }

    func cancel() {
        lock.lock(); let j = job, g = gpuRunning; if let j { bl_cancel(j) }; lock.unlock()
        if g { stage.cancel() }
    }

    // MARK: Testdatei

    private var systemTemp: URL { FileManager.default.temporaryDirectory }     // liegt immer auf dem Systemlaufwerk
    private func testFile(volume: String?) -> String {
        let v = volume ?? "/"
        let home = Drives.mountPoint(ofPath: storage.dir.path)
        // „/“ meint das Laufwerk des Rechners. Läuft Benchly vom Stick, liegt der eigene Datenordner auf dem Stick und wäre das falsche Ziel.
        if v == "/" { return (home.hasPrefix("/Volumes/") ? systemTemp : storage.dir).appendingPathComponent(BenchRunner.testFileName).path }
        if v == home { return storage.dir.appendingPathComponent(BenchRunner.testFileName).path }
        return URL(fileURLWithPath: v).appendingPathComponent(BenchRunner.testFileName).path
    }
    /// Nach einem Absturz liegen gebliebene Testdatei entfernen
    private func removeLeftovers() { for d in [storage.dir, systemTemp] { for end in ["", ".kopie"] { try? FileManager.default.removeItem(at: d.appendingPathComponent(BenchRunner.testFileName + end)) } } }
    func cleanup() { for f in usedFiles { try? FileManager.default.removeItem(atPath: f) }; usedFiles = [] }

    // MARK: Ablauf

    func start(_ a: [String: Any], done: @escaping ([String: Any]) -> Void) {
        let id = a["id"] as? String ?? "", seconds = min(600, max(0.5, (a["seconds"] as? NSNumber)?.doubleValue ?? 5))
        let busy: Bool = lock.withLock { if running { return true }; running = true; return false }
        if busy { done(["ok": false, "error": "Es läuft bereits ein Test."]); return }
        let finish: ([String: Any]) -> Void = { [weak self] r in self?.lock.withLock { self?.running = false }; done(r) }
        if let scene = GPUScene(rawValue: id) { runGPU(scene, seconds, finish) }
        else if let t = (0..<Int32(BL_TEST_COUNT.rawValue)).first(where: { String(cString: bl_test_id($0)) == id }) { runCore(t, id, seconds, a, finish) }
        else { finish(["ok": false, "error": "Unbekannter Test: \(id)"]) }
    }

    private func runGPU(_ scene: GPUScene, _ seconds: Double, _ done: @escaping ([String: Any]) -> Void) {
        lock.withLock { gpuRunning = true }
        let timer = ticker { [weak self] in
            guard let self else { return }; let l = self.stage.live
            self.onLive?(["id": scene.rawValue, "current": l.fps, "average": l.average, "frameMs": l.frameMs, "progress": l.progress, "elapsed": l.elapsed, "frames": l.frames])
        }
        let t = Thread { [weak self] in
            guard let self else { return }
            let r = self.stage.run(scene, seconds: seconds)
            timer.cancel(); self.lock.withLock { self.gpuRunning = false }
            var d: [String: Any] = ["id": scene.rawValue, "ok": r.error == nil && !r.cancelled, "cancelled": r.cancelled, "value": r.fps, "unit": "FPS", "low1": r.low1, "min": r.minFps, "max": r.maxFps, "frames": r.frames, "elapsed": r.elapsed]
            if let e = r.error { d["error"] = e }
            done(d)
        }
        t.name = "benchly.gpu"; t.qualityOfService = .userInteractive; t.start()
    }

    private func runCore(_ test: Int32, _ id: String, _ seconds: Double, _ a: [String: Any], _ done: @escaping ([String: Any]) -> Void) {
        var c = bl_config(); c.test = test; c.threads = Int32((a["threads"] as? NSNumber)?.intValue ?? 0); c.seconds = seconds
        var path = "", volume = "/"
        if id.hasPrefix("disk_") {
            volume = (a["volume"] as? String) ?? "/"; path = testFile(volume: volume)
            c.file_bytes = UInt64(max(16, (a["fileMB"] as? NSNumber)?.intValue ?? 512)) << 20
            let info = Drives.describe(volume), free = (info["free"] as? NSNumber)?.uint64Value ?? 0
            c.external = info["external"] as? Bool == true ? 1 : 0
            if (info["readOnly"] as? Bool) == true { done(["id": id, "ok": false, "error": "Das Laufwerk ist schreibgeschützt."]); return }
            if id == "disk_seq_write" && free < c.file_bytes + (200 << 20) { done(["id": id, "ok": false, "error": "Zu wenig freier Speicherplatz für die Testdatei."]); return }
            if id == "disk_copy" {
                let size = ((try? FileManager.default.attributesOfItem(atPath: path))?[.size] as? NSNumber)?.uint64Value ?? 0
                if free < size + (50 << 20) { done(["id": id, "ok": false, "error": "Zu wenig freier Speicherplatz für die Kopie."]); return }
                usedFiles.insert(path + ".kopie")
            }
            usedFiles.insert(path)
        }
        let before = path.isEmpty ? nil : Drives.counters(ofPath: volume)
        guard let j = path.withCString({ p -> OpaquePointer? in c.file = p; return bl_start(&c) }) else { done(["id": id, "ok": false, "error": "Der Test konnte nicht gestartet werden."]); return }
        lock.withLock { job = j }
        if ["cpu_raytrace", "cpu_vectors", "cpu_physics"].contains(id) {
            stage.showFrames { [weak self] px, w, h in
                guard let self else { return false }
                return self.lock.withLock { self.job == j && bl_frame(j, px, Int32(w), Int32(h)) == 1 }
            }
        }
        queue.async { [weak self] in
            guard let self else { return }
            var l = bl_live()
            repeat {
                Thread.sleep(forTimeInterval: 0.05); bl_poll(j, &l)
                self.onLive?(["id": id, "current": l.current, "average": l.average, "progress": l.progress, "elapsed": l.elapsed, "threads": Int(l.threads), "bytesRead": Double(l.bytes_read), "bytesWritten": Double(l.bytes_written)])
            } while l.done == 0
            self.stage.stopFrames(); self.lock.withLock { self.job = nil }
            var r = bl_result(); bl_finish(j, &r)
            let err = withUnsafePointer(to: &r.error) { $0.withMemoryRebound(to: CChar.self, capacity: 256) { String(cString: $0) } }
            var d: [String: Any] = ["id": id, "ok": r.ok == 1, "cancelled": r.cancelled == 1, "value": r.value, "unit": String(cString: bl_test_unit(test)), "threads": Int(r.threads), "elapsed": r.elapsed,
                                    "verified": Int(r.verified), "bytesRead": Double(r.bytes_read), "bytesWritten": Double(r.bytes_written)]
            if !err.isEmpty { d["error"] = err }
            if let b = before, let n = Drives.counters(ofPath: volume) { d["deviceRead"] = Double(n.read &- b.read); d["deviceWritten"] = Double(n.written &- b.written) }
            done(d)
        }
    }

    private func ticker(_ f: @escaping () -> Void) -> DispatchSourceTimer {
        let t = DispatchSource.makeTimerSource(queue: queue); t.schedule(deadline: .now() + 0.05, repeating: 0.05); t.setEventHandler(handler: f); t.resume(); return t
    }
}
