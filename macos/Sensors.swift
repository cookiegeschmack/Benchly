// Sensoren für die Live-Werte: Temperatur, Takt, Verbrauch, Lüfter und Laufwerk. Liest nur und braucht keine Adminrechte.
// Alles ist optional: Was ein Mac nicht hergibt, fehlt im Ergebnis, und die Oberfläche lässt die Zeile weg.
import Foundation
import IOKit
import IOKit.ps

/// Der Chip, der Temperaturen, Lüfter und Verbrauch verwaltet (System Management Controller)
private final class SMC {
    private var port: io_connect_t = 0
    private var info: [UInt32: (size: UInt32, type: UInt32)] = [:]

    init?() {
        var it: io_iterator_t = 0
        guard IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("AppleSMC"), &it) == KERN_SUCCESS else { return nil }
        defer { IOObjectRelease(it) }
        while case let s = IOIteratorNext(it), s != 0 { if port == 0 { _ = IOServiceOpen(s, mach_task_self_, 0, &port) }; IOObjectRelease(s) }
        if port == 0 { return nil }
    }
    deinit { IOServiceClose(port) }

    static func code(_ s: String) -> UInt32 { s.utf8.reduce(0) { $0 << 8 | UInt32($1) } }
    private static func text(_ v: UInt32) -> String { String(decoding: [24, 16, 8, 0].map { UInt8(truncatingIfNeeded: v >> $0) }, as: UTF8.self) }

    /// Anfrage und Antwort sind 80 Byte groß: Schlüssel ab 0, Länge ab 28, Typ ab 32, Ergebnis bei 40, Befehl bei 42, Nummer ab 44, Daten ab 48
    private func ask(_ command: UInt8, key: UInt32 = 0, size: UInt32 = 0, index: UInt32 = 0) -> [UInt8]? {
        var q = [UInt8](repeating: 0, count: 80), a = q, n = 80
        q.withUnsafeMutableBytes { $0.storeBytes(of: key, toByteOffset: 0, as: UInt32.self); $0.storeBytes(of: size, toByteOffset: 28, as: UInt32.self); $0[42] = command; $0.storeBytes(of: index, toByteOffset: 44, as: UInt32.self) }
        return IOConnectCallStructMethod(port, 2, q, 80, &a, &n) == KERN_SUCCESS && a[40] == 0 ? a : nil
    }
    private func word(_ b: [UInt8], _ at: Int) -> UInt32 { b.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: at, as: UInt32.self) } }

    func value(_ key: UInt32) -> Double? {
        if info[key] == nil { guard let a = ask(9, key: key) else { return nil }; info[key] = (word(a, 28), word(a, 32)) }
        guard let i = info[key], let a = ask(5, key: key, size: i.size) else { return nil }
        let b = Array(a[48..<(48 + min(32, Int(i.size)))]), big = { (n: Int) in Double(b.prefix(n).reduce(UInt64(0)) { $0 << 8 | UInt64($1) }) }
        switch SMC.text(i.type) {
        case "flt " where b.count == 4: let f = b.withUnsafeBytes { $0.loadUnaligned(as: Float.self) }; return f.isFinite ? Double(f) : nil
        case "ui8 " where b.count == 1: return big(1)
        case "ui16" where b.count == 2: return big(2)
        case "ui32" where b.count == 4: return big(4)
        case "fpe2" where b.count == 2: return big(2) / 4                                            // Lüfter bei Intel-Macs
        case "sp78" where b.count == 2: return Double(Int16(bitPattern: UInt16(b[0]) << 8 | UInt16(b[1]))) / 256
        default: return nil
        }
    }
    func value(_ key: String) -> Double? { value(SMC.code(key)) }

    /// Alle Schlüsselnamen. Dauert rund eine Drittelsekunde und geschieht nur einmal.
    func names() -> [String] { (0..<UInt32(value("#KEY") ?? 0)).compactMap { ask(8, index: $0).map { SMC.text(word($0, 0)) } } }
}

/// Takt und Grafikverbrauch von Apple-Chips. Die Bibliothek gehört zu macOS, ist aber nicht dokumentiert: Fehlt etwas, entfallen nur diese Werte.
private final class ChipReport {
    private typealias Group = @convention(c) (CFString?, CFString?, UInt64, UInt64, UInt64) -> Unmanaged<CFMutableDictionary>?
    private typealias Subscribe = @convention(c) (UnsafeRawPointer?, CFMutableDictionary, UnsafeMutablePointer<Unmanaged<CFMutableDictionary>?>, UInt64, CFTypeRef?) -> Unmanaged<AnyObject>?
    private typealias Sample = @convention(c) (AnyObject, CFMutableDictionary, CFTypeRef?) -> Unmanaged<CFDictionary>?
    private typealias Delta = @convention(c) (CFDictionary, CFDictionary, CFTypeRef?) -> Unmanaged<CFDictionary>?
    private typealias Text = @convention(c) (CFDictionary) -> Unmanaged<CFString>?
    private typealias Number = @convention(c) (CFDictionary, Int32) -> Int64
    private typealias Count = @convention(c) (CFDictionary) -> Int32
    private typealias StateName = @convention(c) (CFDictionary, Int32) -> Unmanaged<CFString>?
    private static let lib = dlopen("/usr/lib/libIOReport.dylib", RTLD_NOW)
    private static func load<T>(_ name: String, _ type: T.Type) -> T? { lib.flatMap { dlsym($0, name) }.map { unsafeBitCast($0, to: type) } }

    private let sample: Sample, delta: Delta, name: Text, group: Text, unit: Text, number: Number, states: Count, stateName: StateName, residency: Number
    private let subscription: AnyObject, channels: CFMutableDictionary, tables: [[Double]]
    private var last: (CFDictionary, Double)?

    init?() {
        typealias C = ChipReport
        guard let inGroup = C.load("IOReportCopyChannelsInGroup", Group.self), let subscribe = C.load("IOReportCreateSubscription", Subscribe.self), let sample = C.load("IOReportCreateSamples", Sample.self),
              let delta = C.load("IOReportCreateSamplesDelta", Delta.self), let name = C.load("IOReportChannelGetChannelName", Text.self), let group = C.load("IOReportChannelGetGroup", Text.self), let unit = C.load("IOReportChannelGetUnitLabel", Text.self),
              let number = C.load("IOReportSimpleGetIntegerValue", Number.self), let states = C.load("IOReportStateGetCount", Count.self), let stateName = C.load("IOReportStateGetNameForIndex", StateName.self), let residency = C.load("IOReportStateGetResidency", Number.self) else { return nil }
        (self.sample, self.delta, self.name, self.group, self.unit, self.number, self.states, self.stateName, self.residency) = (sample, delta, name, group, unit, number, states, stateName, residency)
        // Nur die nötigen Kanäle abonnieren, „Energy Model“ allein hat rund 280
        var all: [CFDictionary] = [], base: NSMutableDictionary?
        for (g, sub) in [("Energy Model", nil), ("CPU Stats", "CPU Core Performance States"), ("GPU Stats", "GPU Performance States")] as [(String, String?)] {
            guard let d = inGroup(g as CFString, sub as CFString?, 0, 0, 0)?.takeRetainedValue() as NSMutableDictionary? else { continue }
            if base == nil { base = d }
            all += (d["IOReportChannels"] as? [CFDictionary] ?? []).filter { c in let n = name(c)?.takeUnretainedValue() as String? ?? ""; return g != "Energy Model" || n == "GPU Energy" || n == "CPU Energy" }
        }
        guard let base, !all.isEmpty else { return nil }; base["IOReportChannels"] = all
        var used: Unmanaged<CFMutableDictionary>?
        guard let s = subscribe(nil, base as CFMutableDictionary, &used, 0, nil)?.takeRetainedValue(), let u = used?.takeRetainedValue() else { return nil }
        subscription = s; channels = u; tables = ChipReport.clockTables()
    }

    /// Taktstufen aus dem Gerätebaum in Hertz. Ältere Chips führen sie in Hertz, neuere in Kilohertz.
    private static func clockTables() -> [[Double]] {
        var it: io_iterator_t = 0
        guard IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceNameMatching("pmgr"), &it) == KERN_SUCCESS else { return [] }
        defer { IOObjectRelease(it) }
        var out: [[Double]] = []
        while case let e = IOIteratorNext(it), e != 0 {
            defer { IOObjectRelease(e) }; var ref: Unmanaged<CFMutableDictionary>?
            guard IORegistryEntryCreateCFProperties(e, &ref, kCFAllocatorDefault, 0) == KERN_SUCCESS, let p = ref?.takeRetainedValue() as? [String: Any] else { continue }
            for (k, v) in p where k.hasPrefix("voltage-states") && k.hasSuffix("-sram") {
                guard let d = v as? Data, d.count >= 16 else { continue }
                let f = stride(from: 0, to: d.count - 7, by: 8).map { o in Double(d.withUnsafeBytes { $0.loadUnaligned(fromByteOffset: o, as: UInt32.self) }) }, top = f.max() ?? 0
                if top > 1e5 { out.append(top < 1e7 ? f.map { $0 * 1000 } : f) }
            }
        }
        return out
    }

    /// Mittlerer Takt während der aktiven Zeit. nil, wenn die Einheit fast nur geschlafen hat oder die Taktstufen nicht eindeutig passen.
    private func clock(_ list: [CFDictionary], graphics: Bool) -> Double? {
        var sum = 0.0, active = 0.0, all = 0.0
        for c in list {
            let rows = (0..<states(c)).map { (stateName(c, $0)?.takeUnretainedValue() as String? ?? "", Double(residency(c, $0))) }, off: Set = ["IDLE", "DOWN", "OFF"], on = rows.filter { !off.contains($0.0) }
            all += rows.reduce(0) { $0 + $1.1 }
            guard let t = tables.filter({ graphics ? $0.first == 0 && $0.count == on.count + 1 : ($0.first ?? 0) > 0 && $0.count == on.count }).max(by: { ($0.max() ?? 0) < ($1.max() ?? 0) }) else { return nil }
            for (f, r) in zip(graphics ? Array(t.dropFirst()) : t, on) { sum += f * r.1; active += r.1 }
        }
        let hz = active > 0 ? sum / active : 0; return all > 0 && active / all > 0.02 && hz > 1e8 && hz < 1e10 ? hz : nil
    }

    func read() -> (cpuClock: Double?, gpuClock: Double?, cpuPower: Double?, gpuPower: Double?) {
        guard let now = sample(subscription, channels, nil)?.takeRetainedValue() else { return (nil, nil, nil, nil) }
        let t = ProcessInfo.processInfo.systemUptime; defer { last = (now, t) }
        guard let (before, t0) = last, t - t0 > 0.2, let d = delta(before, now, nil)?.takeRetainedValue() as NSDictionary? else { return (nil, nil, nil, nil) }
        var fast: [CFDictionary] = [], gpu: [CFDictionary] = [], watts: [String: Double] = [:]
        for c in d["IOReportChannels"] as? [CFDictionary] ?? [] {
            let n = name(c)?.takeUnretainedValue() as String? ?? ""
            switch group(c)?.takeUnretainedValue() as String? ?? "" {
            case "Energy Model":
                let per = ["mJ": 1e3, "uJ": 1e6, "nJ": 1e9][(unit(c)?.takeUnretainedValue() as String? ?? "").trimmingCharacters(in: .whitespaces)]
                if let per { watts[n] = Double(number(c, 0)) / per / (t - t0) }
            case "CPU Stats": if !n.hasPrefix("E") { fast.append(c) }      // sparsame Kerne laufen absichtlich langsam
            case "GPU Stats": if n == "GPUPH" { gpu.append(c) }
            default: break
            }
        }
        let ok = { (w: Double?) -> Double? in w.flatMap { $0 > 0 && $0 < 500 ? $0 : nil } }      // neuere macOS-Versionen melden für den Prozessor nur noch 0
        return (clock(fast, graphics: false), clock(gpu, graphics: true), ok(watts["CPU Energy"]), ok(watts["GPU Energy"]))
    }
}

final class Sensors {
    private let smc = SMC(), chip = ChipReport()
    private var cpuKeys: [UInt32] = [], gpuKeys: [UInt32] = [], fans = 0, ready = false
    private var disk: (counters: DriveCounters, at: Double)?, health: [String: Any]?, healthAt = -1e9

    private func prepare() {
        ready = true; guard let smc else { return }
        fans = min(8, Int(smc.value("FNum") ?? 0))
        if sysctlInt("hw.optional.arm64") == 1 {
            // Die Namen wechseln mit jeder Chip-Generation, die Anfangsbuchstaben nicht: Te/Tp Prozessor, Tg Grafik. Nur der M3 nutzt Tf für beides.
            let all = smc.names(), pick = { (p: [String]) in all.filter { n in p.contains { n.hasPrefix($0) } }.map(SMC.code) }, m3 = pick(["Tp"]).isEmpty
            cpuKeys = pick(m3 ? ["Te", "Tf0", "Tf4"] : ["Te", "Tp"]); gpuKeys = pick(m3 ? ["Tg", "Tf1", "Tf2"] : ["Tg"])
        } else {
            cpuKeys = ["TC0E", "TC0F", "TC0D", "TCXC", "TC0P"].filter { smc.value($0) != nil }.prefix(1).map(SMC.code)
            gpuKeys = ["TG0D", "TGDD", "TG0P"].filter { smc.value($0) != nil }.prefix(1).map(SMC.code)
        }
    }
    /// Heißester Fühler. Abgeschaltete Kerne melden genau 40 oder 0 Grad und zählen nur, wenn es nichts anderes gibt.
    private func hottest(_ keys: [UInt32]) -> Double? {
        let t = keys.compactMap { smc?.value($0) }.filter { $0 > 10 && $0 < 130 }; return t.filter { $0 != 40 }.max() ?? t.max()
    }

    /// Immer im selben Thread aufrufen. Verbrauch, Takt und Datenrate gelten für die Zeit seit dem letzten Aufruf.
    func sample() -> [String: Any] {
        if !ready { prepare() }
        let now = ProcessInfo.processInfo.systemUptime, r = chip?.read()
        var cpu: [String: Any] = [:], gpu: [String: Any] = [:], drive: [String: Any] = [:], out: [String: Any] = [:]
        cpu["temp"] = hottest(cpuKeys); cpu["clock"] = r?.cpuClock; cpu["power"] = r?.cpuPower
        gpu["temp"] = hottest(gpuKeys); gpu["clock"] = r?.gpuClock; gpu["power"] = r?.gpuPower
        if let c = Drives.counters(ofPath: "/") {
            if let l = disk, now - l.at > 0.2, c.read >= l.counters.read, c.written >= l.counters.written { drive["read"] = Double(c.read - l.counters.read) / (now - l.at); drive["written"] = Double(c.written - l.counters.written) / (now - l.at) }
            disk = (c, now)
        }
        if now - healthAt > 10 { health = Drives.health(ofPath: "/"); healthAt = now }      // ändert sich langsam
        drive["temp"] = health?["temp"]
        out["cpu"] = cpu; out["gpu"] = gpu; out["disk"] = drive
        if let smc {
            if fans > 0 { out["fans"] = (0..<fans).compactMap { smc.value("F\($0)Ac") }.filter { $0 >= 0 && $0 < 20000 }; out["fanMax"] = smc.value("F0Mx") }
            if let p = smc.value("PSTR"), p > 0.1, p < 1000 { out["power"] = p }
            if let t = smc.value("TB0T"), t > 0, t < 90 { out["batteryTemp"] = t }
        }
        if let s = IOPSCopyPowerSourcesInfo()?.takeRetainedValue(), let k = IOPSGetProvidingPowerSourceType(s)?.takeUnretainedValue() as String? { out["onBattery"] = k == kIOPMBatteryPowerKey }
        return out
    }
}

// ───────── Zustand der SSD ─────────
extension Drives {
    /// Selbstauskunft des Laufwerks (SMART) über Apples öffentliche Schnittstelle NVMeSMARTLibExternal.h. nil bei Laufwerken ohne NVMe.
    static func health(ofPath path: String) -> [String: Any]? {
        guard let bsd = bsdName(ofPath: path) else { return nil }
        var out: [String: Any]?
        walk(bsd) { e in
            guard prop(e, "NVMe SMART Capable") as? Bool == true else { return false }
            let id = { (s: String) in CFUUIDCreateFromString(nil, s as CFString)! }
            var plug: UnsafeMutablePointer<UnsafeMutablePointer<IOCFPlugInInterface>?>?, score: Int32 = 0, raw: UnsafeMutableRawPointer?
            guard IOCreatePlugInInterfaceForService(e, id("AA0FA6F9-C2D6-457F-B10B-59A13253292F"), id("C244E858-109C-11D4-91D4-0050E4C6426F"), &plug, &score) == KERN_SUCCESS, let plug, let p = plug.pointee else { return true }
            defer { IODestroyPlugInInterface(plug) }
            guard p.pointee.QueryInterface(plug, CFUUIDGetUUIDBytes(id("CCD1DB19-FD9A-4DAF-BF95-12454B230AB6")), &raw) == 0, let raw else { return true }
            // Funktionstabelle: ein reservierter Zeiger, QueryInterface, AddRef, Release, zwei 16-Bit-Zahlen, dann SMARTReadData
            typealias Read = @convention(c) (UnsafeMutableRawPointer, UnsafeMutableRawPointer) -> IOReturn; typealias Release = @convention(c) (UnsafeMutableRawPointer) -> UInt32
            let table = raw.load(as: UnsafeRawPointer.self), read = table.load(fromByteOffset: 40, as: Read.self), release = table.load(fromByteOffset: 24, as: Release.self)
            defer { _ = release(raw) }
            var b = [UInt8](repeating: 0, count: 512); guard b.withUnsafeMutableBytes({ read(raw, $0.baseAddress!) }) == KERN_SUCCESS else { return true }
            let big = { (o: Int) in b.withUnsafeBytes { Double($0.loadUnaligned(fromByteOffset: o, as: UInt64.self)) } }, kelvin = Int(b[1]) | Int(b[2]) << 8
            out = ["warning": Int(b[0]), "spare": Int(b[3]), "spareMin": Int(b[4]), "used": Int(b[5]), "written": big(48) * 512_000, "hours": big(128), "errors": big(160)]
            if kelvin > 273, kelvin < 400 { out?["temp"] = kelvin - 273 }
            return true
        }
        return out
    }
}
