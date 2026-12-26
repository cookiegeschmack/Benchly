// Prozesse auflisten, dem zugehörigen Programm zuordnen und auf Wunsch beenden.
import AppKit
import Darwin

final class ProcessMonitor {
    private struct Last { var cpu: UInt64, at: UInt64, start: Double, rd: UInt64, wr: UInt64 }
    private var last: [pid_t: Last] = [:]
    private var names: [String: String] = [:]
    private let tb: Double = { var t = mach_timebase_info(); mach_timebase_info(&t); return Double(t.numer) / Double(t.denom) }()   // Ticks → ns
    private typealias RespFn = @convention(c) (pid_t) -> pid_t
    private let responsible: RespFn? = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "responsibility_get_pid_responsible_for_pid").map { unsafeBitCast($0, to: RespFn.self) }

    /// Ohne diese Prozesse stürzt die Sitzung oder das System ab. Benchly beendet sie nie.
    static let critical: Set<String> = ["kernel_task", "launchd", "WindowServer", "loginwindow", "logd", "opendirectoryd", "securityd", "configd", "coreaudiod", "notifyd", "distnoted",
                                        "cfprefsd", "tccd", "trustd", "Dock", "SystemUIServer", "ControlCenter", "diskarbitrationd", "powerd", "syspolicyd", "launchservicesd", "UserEventAgent"]

    private struct Raw { var pid: pid_t, ppid: pid_t, uid: uid_t, start: Double, comm: String, translated: Bool }
    private func list() -> [Raw] {
        var mib: [Int32] = [CTL_KERN, KERN_PROC, KERN_PROC_ALL], n = 0
        guard sysctl(&mib, 3, nil, &n, nil, 0) == 0 else { return [] }
        n += n / 8; var b = [kinfo_proc](repeating: kinfo_proc(), count: n / MemoryLayout<kinfo_proc>.stride)
        guard sysctl(&mib, 3, &b, &n, nil, 0) == 0 else { return [] }
        return b.prefix(n / MemoryLayout<kinfo_proc>.stride).map { k in
            let name = withUnsafePointer(to: k.kp_proc.p_comm) { $0.withMemoryRebound(to: CChar.self, capacity: Int(MAXCOMLEN) + 1) { String(cString: $0) } }
            let t = k.kp_proc.p_un.__p_starttime
            return Raw(pid: k.kp_proc.p_pid, ppid: k.kp_eproc.e_ppid, uid: k.kp_eproc.e_ucred.cr_uid, start: Double(t.tv_sec) + Double(t.tv_usec) / 1e6, comm: name, translated: k.kp_proc.p_flag & 0x20000 != 0)
        }
    }
    static func path(_ pid: pid_t) -> String {
        var b = [CChar](repeating: 0, count: 4096); return proc_pidpath(pid, &b, 4096) > 0 ? String(cString: b) : ""
    }
    /// Äußerstes .app-Paket: „/Applications/X.app/…/X Helper.app/…“ → „/Applications/X.app“
    private func bundle(_ path: String) -> String? { path.range(of: ".app/").map { String(path[..<$0.lowerBound]) + ".app" } }
    private func appName(_ b: String) -> String {
        if let n = names[b] { return n }
        var n = FileManager.default.displayName(atPath: b); if n.hasSuffix(".app") { n = String(n.dropLast(4)) }
        names[b] = n; return n
    }

    /// Werte fremder Prozesse (root usw.) darf nur `ps` lesen.
    private func ps() -> [pid_t: (cpu: Double, rss: Double)] {
        let p = Process(), o = Pipe(); p.executableURL = URL(fileURLWithPath: "/bin/ps"); p.arguments = ["-axo", "pid=,%cpu=,rss="]; p.standardOutput = o; p.standardError = FileHandle.nullDevice
        p.environment = ["LC_ALL": "C"]
        guard (try? p.run()) != nil else { return [:] }
        let s = String(decoding: o.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self); p.waitUntilExit()
        var d: [pid_t: (Double, Double)] = [:]
        for l in s.split(separator: "\n") { let f = l.split(separator: " "); if f.count == 3, let pid = pid_t(f[0]), let c = Double(f[1]), let r = Double(f[2]) { d[pid] = (c, r * 1024) } }
        return d
    }

    /// CPU in Prozent eines Kerns (wie in der Aktivitätsanzeige), seit dem letzten Aufruf.
    func sample() -> [[String: Any]] {
        let raw = list(), other = ps(), me = getuid(), own = getpid()
        var next: [pid_t: Last] = [:], out: [[String: Any]] = []
        for r in raw where r.pid > 0 || r.comm == "kernel_task" {
            let path = ProcessMonitor.path(r.pid); var name = path.isEmpty ? r.comm : (path as NSString).lastPathComponent
            if r.pid == 0 { name = "kernel_task" }
            var info = rusage_info_v4()
            let ok = withUnsafeMutablePointer(to: &info) { $0.withMemoryRebound(to: rusage_info_t?.self, capacity: 1) { proc_pid_rusage(r.pid, RUSAGE_INFO_V4, $0) } } == 0
            var cpu = other[r.pid]?.cpu ?? 0, mem = other[r.pid]?.rss ?? 0, io = 0.0
            if ok {
                let now = mach_absolute_time(), used = info.ri_user_time + info.ri_system_time
                mem = Double(info.ri_phys_footprint)
                if let l = last[r.pid], l.start == r.start, now > l.at, used >= l.cpu {
                    cpu = Double(used - l.cpu) / Double(now - l.at) * 100
                    let s = Double(now - l.at) * tb / 1e9; io = (Double(info.ri_diskio_bytesread &- l.rd) + Double(info.ri_diskio_byteswritten &- l.wr)) / s
                }
                next[r.pid] = Last(cpu: used, at: now, start: r.start, rd: info.ri_diskio_bytesread, wr: info.ri_diskio_byteswritten)
            }
            let system = path.hasPrefix("/System/") || path.hasPrefix("/usr/") || path.hasPrefix("/sbin/") || path.hasPrefix("/bin/") || r.pid <= 1 || path.isEmpty
            // Eigenes Programmpaket zuerst. Nur Systemhelfer (z. B. Webseiten-Prozesse) zählen zu dem Programm, das sie nutzt;
            // bei selbst gestarteten Werkzeugen (Terminal, Skripte) merken wir uns lediglich, wer sie gestartet hat.
            var owner = bundle(path), startedBy: String?
            if owner == nil, r.pid > 1, let f = responsible { let q = f(r.pid); if q > 0, q != r.pid, let b = bundle(ProcessMonitor.path(q)) { if system { owner = b } else { startedBy = appName(b) } } }
            var d: [String: Any] = ["pid": Int(r.pid), "ppid": Int(r.ppid), "name": name, "path": path, "cpu": cpu, "mem": mem, "io": max(0, io), "start": r.start, "system": system,
                                    "mine": r.uid == me, "translated": r.translated, "self": r.pid == own || r.ppid == own, "killable": r.uid == me && r.pid > 1 && r.pid != own && !ProcessMonitor.critical.contains(name)]
            if let startedBy { d["startedBy"] = startedBy }
            if let owner { d["app"] = appName(owner); d["appPath"] = owner }
            out.append(d)
        }
        last = next
        return out
    }

    func icon(_ path: String) -> String? {
        guard path.hasPrefix("/"), FileManager.default.fileExists(atPath: path) else { return nil }
        let img = NSWorkspace.shared.icon(forFile: path), px = 64
        guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: px, pixelsHigh: px, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0) else { return nil }
        NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
        img.draw(in: NSRect(x: 0, y: 0, width: px, height: px)); NSGraphicsContext.restoreGraphicsState()
        return rep.representation(using: .png, properties: [:]).map { "data:image/png;base64," + $0.base64EncodedString() }
    }

    /// Beendet genau den angezeigten Prozess. `start` schützt davor, dass die PID inzwischen neu vergeben wurde.
    func terminate(pid: pid_t, start: Double, force: Bool) -> [String: Any] {
        func no(_ m: String) -> [String: Any] { ["ok": false, "message": m] }
        guard let r = list().first(where: { $0.pid == pid }), abs(r.start - start) < 0.01 else { return ["ok": true, "gone": true, "message": "Der Prozess läuft bereits nicht mehr."] }
        let path = ProcessMonitor.path(pid), name = path.isEmpty ? r.comm : (path as NSString).lastPathComponent
        guard pid > 1, pid != getpid(), !ProcessMonitor.critical.contains(name) else { return no("„\(name)“ ist für das System nötig und wird von Benchly nicht beendet.") }
        guard r.uid == getuid() else { return no("„\(name)“ gehört dem System oder einem anderen Benutzer. Dafür sind Administratorrechte nötig.") }
        if let app = NSRunningApplication(processIdentifier: pid), app.activationPolicy == .regular { _ = force ? app.forceTerminate() : app.terminate() }
        else if kill(pid, force ? SIGKILL : SIGTERM) != 0 && errno != ESRCH { return no("„\(name)“ konnte nicht beendet werden: \(String(cString: strerror(errno)))") }
        for _ in 0..<30 {
            usleep(100_000)
            if !list().contains(where: { $0.pid == pid && abs($0.start - start) < 0.01 }) { return ["ok": true, "message": "„\(name)“ wurde beendet."] }
        }
        return ["ok": false, "stillRunning": true, "message": force ? "„\(name)“ reagiert nicht." : "„\(name)“ läuft noch. Vielleicht fragt das Programm, ob du etwas sichern willst."]
    }
}
