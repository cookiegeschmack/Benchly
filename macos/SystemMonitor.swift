// Systemwerte: Auslastung, Speicher, Grafik, Wärme, Akku und Rechnerdaten.
import Foundation
import IOKit
import IOKit.ps
import Metal
import CryptoKit
import UniformTypeIdentifiers

func sysctlString(_ name: String) -> String? {
    var n = 0; guard sysctlbyname(name, nil, &n, nil, 0) == 0, n > 0 else { return nil }
    var b = [CChar](repeating: 0, count: n); guard sysctlbyname(name, &b, &n, nil, 0) == 0 else { return nil }; return String(cString: b)
}
func sysctlInt(_ name: String) -> Int? {
    var v: Int64 = 0, n = MemoryLayout<Int64>.size; guard sysctlbyname(name, &v, &n, nil, 0) == 0 else { return nil }
    return n == 4 ? Int(Int32(truncatingIfNeeded: v)) : Int(v)
}

final class SystemMonitor {
    private var lastTicks: [[UInt32]] = []

    /// Auslastung je Kern seit dem letzten Aufruf, 0…1
    private func cores() -> [Double] {
        var count: natural_t = 0, info: processor_info_array_t?, n: mach_msg_type_number_t = 0
        guard host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &count, &info, &n) == KERN_SUCCESS, let info else { return [] }
        defer { vm_deallocate(mach_task_self_, vm_address_t(bitPattern: info), vm_size_t(Int(n) * MemoryLayout<integer_t>.stride)) }
        let now = (0..<Int(count)).map { c in (0..<4).map { UInt32(bitPattern: info[c * 4 + $0]) } }
        defer { lastTicks = now }
        guard lastTicks.count == now.count else { return now.map { _ in 0 } }
        return zip(now, lastTicks).map { a, b in
            let d = zip(a, b).map { Double($0 &- $1) }, total = d.reduce(0, +)      // user, system, idle, nice
            return total > 0 ? 1 - d[Int(CPU_STATE_IDLE)] / total : 0
        }
    }

    private func memory() -> [String: Any] {
        var s = vm_statistics64(), n = mach_msg_type_number_t(MemoryLayout<vm_statistics64>.stride / MemoryLayout<integer_t>.stride)
        let ok = withUnsafeMutablePointer(to: &s) { $0.withMemoryRebound(to: integer_t.self, capacity: Int(n)) { host_statistics64(mach_host_self(), HOST_VM_INFO64, $0, &n) } } == KERN_SUCCESS
        let page = Double(vm_kernel_page_size), total = Double(ProcessInfo.processInfo.physicalMemory)
        guard ok else { return ["total": total, "used": 0] }
        let app = (Double(s.internal_page_count) - Double(s.purgeable_count)) * page, wired = Double(s.wire_count) * page, comp = Double(s.compressor_page_count) * page
        var sw = xsw_usage(), sn = MemoryLayout<xsw_usage>.size; sysctlbyname("vm.swapusage", &sw, &sn, nil, 0)
        return ["total": total, "used": min(total, app + wired + comp), "app": app, "wired": wired, "compressed": comp, "swap": Double(sw.xsu_used),
                "pressure": sysctlInt("kern.memorystatus_vm_pressure_level") ?? 1]      // 1 normal, 2 erhöht, 4 kritisch
    }

    private func gpu() -> [String: Any] {
        var it: io_iterator_t = 0
        guard IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOAccelerator"), &it) == KERN_SUCCESS else { return [:] }
        defer { IOObjectRelease(it) }
        var best: [String: Any] = [:]
        while case let e = IOIteratorNext(it), e != 0 {
            defer { IOObjectRelease(e) }
            guard let p = IORegistryEntryCreateCFProperty(e, "PerformanceStatistics" as CFString, kCFAllocatorDefault, 0)?.takeRetainedValue() as? [String: Any] else { continue }
            let u = ((p["Device Utilization %"] ?? p["GPU Activity(%)"]) as? NSNumber)?.doubleValue ?? 0
            if best.isEmpty || u / 100 > (best["load"] as? Double ?? 0) { best = ["load": u / 100, "memory": (p["In use system memory"] as? NSNumber)?.doubleValue ?? (p["vramUsedBytes"] as? NSNumber)?.doubleValue ?? 0] }
        }
        return best
    }

    var thermal: Int { ProcessInfo.processInfo.thermalState.rawValue }     // 0 normal … 3 kritisch

    func sample() -> [String: Any] {
        let c = cores()
        return ["cores": c, "cpu": c.isEmpty ? 0 : c.reduce(0, +) / Double(c.count), "memory": memory(), "gpu": gpu(), "thermal": thermal]
    }

    static func battery() -> [String: Any]? {
        let e = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("AppleSmartBattery")); guard e != 0 else { return nil }
        defer { IOObjectRelease(e) }
        var ref: Unmanaged<CFMutableDictionary>?
        guard IORegistryEntryCreateCFProperties(e, &ref, kCFAllocatorDefault, 0) == KERN_SUCCESS, let p = ref?.takeRetainedValue() as? [String: Any], (p["BatteryInstalled"] as? Bool) != false else { return nil }
        let nested = p["BatteryData"] as? [String: Any] ?? [:]      // neuere macOS-Versionen führen die Kapazitäten hier
        let n = { (k: String) in ((p[k] ?? nested[k]) as? NSNumber)?.doubleValue ?? 0 }
        let design = n("DesignCapacity"), full = n("NominalChargeCapacity") > 0 ? n("NominalChargeCapacity") : n("AppleRawMaxCapacity")
        var d: [String: Any] = ["cycles": n("CycleCount"), "health": design > 0 ? min(1, full / design) : 0, "charge": n("MaxCapacity") > 0 ? n("CurrentCapacity") / n("MaxCapacity") : 0,
                "plugged": (p["ExternalConnected"] as? Bool) ?? false]
        let cells = (n("Voltage") / 3900).rounded(); if full > 0, cells > 0 { d["wattHours"] = full * cells * 3.85 / 1000 }      // Nennspannung je Zelle, die gemessene schwankt mit dem Ladestand
        return d
    }

    /// „Mac16,8“ → „MacBook Pro“
    static func modelName(_ code: String) -> String? {
        guard !code.isEmpty, let t = UTType(tag: code, tagClass: UTTagClass(rawValue: "com.apple.device-model-code"), conformingTo: nil), !t.isDynamic else { return nil }
        return t.localizedDescription
    }
    /// Ältere Ergebnisse kennen nur das Kürzel. Beim Lesen ergänzen, die Datei bleibt unverändert.
    static func withModelName(_ o: [String: Any]) -> [String: Any] {
        guard var m = o["machine"] as? [String: Any], m["modelName"] == nil, let n = modelName(m["model"] as? String ?? "") else { return o }
        m["modelName"] = n; var r = o; r["machine"] = m; return r
    }
    /// Kennung zum Wiedererkennen eines Geräts. Nur ein gekürzter Hash, die echte Hardware-Kennung wird nirgends gespeichert.
    private static let deviceID: String? = {
        let e = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("IOPlatformExpertDevice")); guard e != 0 else { return nil }
        defer { IOObjectRelease(e) }
        guard let u = IORegistryEntryCreateCFProperty(e, "IOPlatformUUID" as CFString, kCFAllocatorDefault, 0)?.takeRetainedValue() as? String else { return nil }
        return SHA256.hash(data: Data("benchly-geraet-\(u)".utf8)).prefix(6).map { String(format: "%02x", $0) }.joined()
    }()

    static func machine() -> [String: Any] {
        let v = ProcessInfo.processInfo.operatingSystemVersion
        var d: [String: Any] = ["platform": "mac", "model": sysctlString("hw.model") ?? "Mac", "cpu": sysctlString("machdep.cpu.brand_string") ?? "Prozessor",
                                "threads": Int(bl_hardware_threads()), "ram": Double(ProcessInfo.processInfo.physicalMemory),
                                "os": "macOS \(v.majorVersion).\(v.minorVersion)" + (v.patchVersion > 0 ? ".\(v.patchVersion)" : ""), "gpu": MTLCreateSystemDefaultDevice()?.name ?? "Keine Grafikeinheit"]
        if let p = sysctlInt("hw.perflevel0.physicalcpu"), let e = sysctlInt("hw.perflevel1.physicalcpu") { d["perfCores"] = p; d["effCores"] = e }
        d["translated"] = sysctlInt("sysctl.proc_translated") == 1
        if let n = modelName(d["model"] as? String ?? "") { d["modelName"] = n }
        if let n = Host.current().localizedName { d["name"] = n }
        if let id = deviceID { d["device"] = id }
        return d
    }

    /// Rohdaten für die Analyse. Bewertet wird in app/js/analysis.js, damit Windows dieselben Regeln nutzt.
    static func facts() -> [String: Any] {
        var boot = timeval(), n = MemoryLayout<timeval>.size; sysctlbyname("kern.boottime", &boot, &n, nil, 0)
        var d: [String: Any] = ["uptime": Date().timeIntervalSince1970 - Double(boot.tv_sec), "thermal": ProcessInfo.processInfo.thermalState.rawValue, "system": Drives.describe("/"), "autostart": autostart()]
        d["lowPower"] = ProcessInfo.processInfo.isLowPowerModeEnabled
        if let b = battery() { d["battery"] = b }
        var disk = Drives.health(ofPath: "/") ?? [:]; if let m = Drives.hardware(ofPath: "/")["medium"] as? String { disk["rotating"] = m == "Rotational" }
        if !disk.isEmpty { d["disk"] = disk }
        return d
    }

    private static func autostart() -> [[String: Any]] {
        let home = NSHomeDirectory(), fm = FileManager.default
        return ["\(home)/Library/LaunchAgents", "/Library/LaunchAgents", "/Library/LaunchDaemons"].flatMap { dir -> [[String: Any]] in
            ((try? fm.contentsOfDirectory(atPath: dir)) ?? []).filter { $0.hasSuffix(".plist") }.map { f in
                let p = NSDictionary(contentsOfFile: "\(dir)/\(f)") as? [String: Any] ?? [:]
                let prog = (p["Program"] as? String) ?? (p["ProgramArguments"] as? [String])?.first ?? ""
                return ["label": (p["Label"] as? String) ?? String(f.dropLast(6)), "program": prog, "file": "\(dir)/\(f)", "always": (p["KeepAlive"] as? Bool) ?? false,
                        "missing": prog.hasPrefix("/") && !fm.fileExists(atPath: prog)]
            }
        }
    }
}
