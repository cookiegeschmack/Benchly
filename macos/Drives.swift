// Laufwerke: Liste, Anschlussart (USB/intern) und die echten Lese-/Schreibzähler des Geräts.
import Foundation
import IOKit

struct DriveCounters { var read: UInt64 = 0, written: UInt64 = 0 }

enum Drives {
    /// „/Volumes/STICK“ → „disk4s1“
    static func bsdName(ofPath path: String) -> String? {
        var s = statfs(); guard statfs(path, &s) == 0 else { return nil }
        let dev = withUnsafePointer(to: &s.f_mntfromname) { $0.withMemoryRebound(to: CChar.self, capacity: Int(MAXPATHLEN)) { String(cString: $0) } }
        return dev.hasPrefix("/dev/") ? String(dev.dropFirst(5)) : nil
    }
    static func mountPoint(ofPath path: String) -> String {
        var s = statfs(); guard statfs(path, &s) == 0 else { return "/" }
        return withUnsafePointer(to: &s.f_mntonname) { $0.withMemoryRebound(to: CChar.self, capacity: Int(MAXPATHLEN)) { String(cString: $0) } }
    }

    /// Läuft vom Volume im Gerätebaum nach oben, bis `visit` true liefert.
    private static func walk(_ bsd: String, _ visit: (io_registry_entry_t) -> Bool) {
        var e = IOServiceGetMatchingService(kIOMainPortDefault, IOBSDNameMatching(kIOMainPortDefault, 0, bsd))
        while e != 0 {
            if visit(e) { IOObjectRelease(e); return }
            var parent: io_registry_entry_t = 0
            let ok = IORegistryEntryGetParentEntry(e, kIOServicePlane, &parent) == KERN_SUCCESS
            IOObjectRelease(e); e = ok ? parent : 0
        }
    }
    private static func prop(_ e: io_registry_entry_t, _ k: String) -> Any? { IORegistryEntryCreateCFProperty(e, k as CFString, kCFAllocatorDefault, 0)?.takeRetainedValue() }

    static func counters(ofPath path: String) -> DriveCounters? {
        guard let bsd = bsdName(ofPath: path) else { return nil }
        var out: DriveCounters?
        walk(bsd) { e in
            guard IOObjectConformsTo(e, "IOBlockStorageDriver") != 0, let s = prop(e, "Statistics") as? [String: Any] else { return false }
            out = DriveCounters(read: (s["Bytes (Read)"] as? NSNumber)?.uint64Value ?? 0, written: (s["Bytes (Write)"] as? NSNumber)?.uint64Value ?? 0); return true
        }
        return out
    }

    static func hardware(ofPath path: String) -> [String: Any] {
        guard let bsd = bsdName(ofPath: path) else { return [:] }
        var d: [String: Any] = [:]
        walk(bsd) { e in
            if d["bus"] == nil, let p = prop(e, "Protocol Characteristics") as? [String: Any] { d["bus"] = p["Physical Interconnect"] as? String; d["location"] = p["Physical Interconnect Location"] as? String }
            if d["model"] == nil, let p = prop(e, "Device Characteristics") as? [String: Any] {
                if let n = (p["Product Name"] as? String)?.trimmingCharacters(in: .whitespaces), !n.isEmpty { d["model"] = n }
                d["medium"] = p["Medium Type"] as? String
            }
            // 0–1: USB 1, 2: USB 2 (480 Mbit/s), 3: USB 3 (5 Gbit/s), 4: 10 Gbit/s, 5: 20 Gbit/s
            if d["usbSpeed"] == nil, IOObjectConformsTo(e, "IOUSBHostDevice") != 0, let s = (prop(e, "Device Speed") ?? prop(e, "USBSpeed")) as? NSNumber { d["usbSpeed"] = s.intValue }
            return false
        }
        return d
    }

    static func describe(_ path: String) -> [String: Any] {
        let url = URL(fileURLWithPath: path)
        let keys: Set<URLResourceKey> = [.volumeNameKey, .volumeTotalCapacityKey, .volumeAvailableCapacityKey, .volumeAvailableCapacityForImportantUsageKey, .volumeIsInternalKey,
                                         .volumeIsRemovableKey, .volumeIsEjectableKey, .volumeIsReadOnlyKey, .volumeLocalizedFormatDescriptionKey]
        guard let v = try? url.resourceValues(forKeys: keys) else { return ["path": path] }
        var d = hardware(ofPath: path)
        d["path"] = path; d["name"] = v.volumeName ?? url.lastPathComponent
        d["total"] = v.volumeTotalCapacity ?? 0
        d["free"] = max(Int64(v.volumeAvailableCapacity ?? 0), v.volumeAvailableCapacityForImportantUsage ?? 0)
        d["format"] = v.volumeLocalizedFormatDescription ?? ""
        d["readOnly"] = v.volumeIsReadOnly ?? false
        d["isSystem"] = path == "/"
        d["isUSB"] = (d["bus"] as? String) == "USB"
        d["external"] = path != "/" && ((v.volumeIsInternal ?? false) == false || v.volumeIsRemovable == true || v.volumeIsEjectable == true)
        return d
    }

    static func all() -> [[String: Any]] {
        (FileManager.default.mountedVolumeURLs(includingResourceValuesForKeys: nil, options: [.skipHiddenVolumes]) ?? [])
            .filter { bsdName(ofPath: $0.path) != nil }.map { describe($0.path) }
    }
}
