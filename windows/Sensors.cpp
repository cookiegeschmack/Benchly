// Sensoren für die Live-Werte: Grafik, Takt, Drosselung und Laufwerk. Kommt ohne Treiber und ohne Administratorrechte aus.
// Die Prozessortemperatur fehlt deshalb: Sie steht nur Programmen mit eigenem Kernel-Treiber offen. Alles andere ist optional,
// was ein Rechner nicht hergibt, fehlt im Ergebnis. Entspricht macos/Sensors.swift.
#include "Benchly.h"
#include <winternl.h>
#include <winioctl.h>
#include <d3dkmthk.h>
#include <dxgi1_6.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <winevt.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace {
template <class T> T symbol(HMODULE m, const char *name) { return m ? reinterpret_cast<T>(reinterpret_cast<void *>(GetProcAddress(m, name))) : nullptr; }
uint64_t little(const uint8_t *p, int n) { uint64_t v = 0; for (int i = n; i-- > 0;) v = v << 8 | p[i]; return v; }
Handle physicalDrive(const fs::path &root) {
  Handle v(CreateFileW((L"\\\\.\\" + root.wstring().substr(0, 2)).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)); STORAGE_DEVICE_NUMBER n{}; DWORD got = 0;
  if (!v || !DeviceIoControl(v.h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &n, sizeof n, &got, nullptr) || n.DeviceType != FILE_DEVICE_DISK) return Handle();
  return Handle(CreateFileW((L"\\\\.\\PhysicalDrive" + std::to_wstring(n.DeviceNumber)).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
}

// ───────── NVIDIA: Verbrauch und Drosselgrund. Die Bibliothek kommt mit dem Grafiktreiber. ─────────
struct Nvidia {
  using Device = void *; using Init = int (*)(); using ByBus = int (*)(const char *, Device *); using ByIndex = int (*)(unsigned, Device *); using Power = int (*)(Device, unsigned *); using Reasons = int (*)(Device, unsigned long long *);
  Device device = nullptr; Power power = nullptr; Reasons reasons = nullptr;
  void open(const D3DKMT_ADAPTERADDRESS *at) {
    const HMODULE m = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); const auto init = symbol<Init>(m, "nvmlInit_v2"); if (!init || init() != 0) return;
    char bus[32]; if (at) { std::snprintf(bus, sizeof bus, "00000000:%02X:%02X.%X", unsigned(at->BusNumber), unsigned(at->DeviceNumber), unsigned(at->FunctionNumber)); if (const auto f = symbol<ByBus>(m, "nvmlDeviceGetHandleByPciBusId_v2"); f && f(bus, &device) != 0) device = nullptr; }
    if (!device) if (const auto f = symbol<ByIndex>(m, "nvmlDeviceGetHandleByIndex_v2"); !f || f(0, &device) != 0) device = nullptr;
    power = symbol<Power>(m, "nvmlDeviceGetPowerUsage"); reasons = symbol<Reasons>(m, "nvmlDeviceGetCurrentClocksThrottleReasons");
  }
};
} // namespace

// ───────── Grafik: dieselbe Schnittstelle wie im Task-Manager, unabhängig vom Hersteller (ab Windows 10 1803) ─────────
struct Sensors::Gpu {
  using OpenLuid = NTSTATUS(APIENTRY *)(D3DKMT_OPENADAPTERFROMLUID *); using Query = NTSTATUS(APIENTRY *)(const D3DKMT_QUERYADAPTERINFO *);
  D3DKMT_HANDLE adapter = 0; Query query = nullptr; double warning = 0; Nvidia nvidia; bool tried = false;

  template <class T> bool ask(KMTQUERYADAPTERINFOTYPE type, T &data) const { D3DKMT_QUERYADAPTERINFO q{}; q.hAdapter = adapter; q.Type = type; q.pPrivateDriverData = &data; q.PrivateDriverDataSize = sizeof data; return query && query(&q) >= 0; }
  void open() {
    tried = true; ComPtr<IDXGIFactory6> f; ComPtr<IDXGIAdapter1> a; DXGI_ADAPTER_DESC1 d{}; bool found = false; if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) return;
    for (UINT i = 0; !found && f->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&a)) == S_OK; i++) found = SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
    if (!found) return; const HMODULE gdi = GetModuleHandleW(L"gdi32.dll"); const auto byLuid = symbol<OpenLuid>(gdi, "D3DKMTOpenAdapterFromLuid"); query = symbol<Query>(gdi, "D3DKMTQueryAdapterInfo");
    D3DKMT_OPENADAPTERFROMLUID o{}; o.AdapterLuid = d.AdapterLuid; if (!byLuid || byLuid(&o) < 0) { query = nullptr; return; } adapter = o.hAdapter;
    D3DKMT_ADAPTER_PERFDATACAPS caps{}; if (ask(KMTQAITYPE_ADAPTERPERFDATA_CAPS, caps)) warning = double(caps.TemperatureWarning) / 10;
    if (d.VendorId == 0x10DE) { D3DKMT_ADAPTERADDRESS at{}; nvidia.open(ask(KMTQAITYPE_ADAPTERADDRESS, at) ? &at : nullptr); }
  }
  json sample() {
    if (!tried) open(); json r = json::object();
    D3DKMT_ADAPTER_PERFDATA p{}; if (ask(KMTQAITYPE_ADAPTERPERFDATA, p)) { const double t = double(p.Temperature) / 10; if (t > 5 && t < 130) r["temp"] = t; if (p.FanRPM > 0 && p.FanRPM < 20000) r["fan"] = double(p.FanRPM); }
    if (warning > 50 && warning < 130) r["warn"] = warning;
    D3DKMT_NODE_PERFDATA n{}; if (ask(KMTQAITYPE_NODEPERFDATA, n)) { const double hz = double(n.Frequency); if (hz > 1e7 && hz < 1e10) r["clock"] = hz; }      // Einheit 0 rechnet 3D
    if (nvidia.device) {
      unsigned mw = 0; if (nvidia.power && nvidia.power(nvidia.device, &mw) == 0 && mw > 0 && mw < 2'000'000) r["power"] = mw / 1000.0;
      unsigned long long why = 0; if (nvidia.reasons && nvidia.reasons(nvidia.device, &why) == 0) r["hot"] = (why & 0x60) != 0;      // 0x20 und 0x40: wegen Wärme gebremst
    }
    return r;
  }
};

Sensors::Sensors() : graphics(std::make_unique<Gpu>()) {
  PDH_HQUERY q = nullptr; if (PdhOpenQueryW(nullptr, 0, &q) != ERROR_SUCCESS) return; query = q;
  auto add = [&](const wchar_t *path) { PDH_HCOUNTER c = nullptr; return PdhAddEnglishCounterW(q, path, 0, &c) == ERROR_SUCCESS ? static_cast<void *>(c) : nullptr; };
  performance = add(L"\\Processor Information(_Total)\\% Processor Performance"); frequency = add(L"\\Processor Information(_Total)\\Processor Frequency"); limit = add(L"\\Processor Information(_Total)\\% Performance Limit");
  zones = add(L"\\Thermal Zone Information(*)\\High Precision Temperature"); energy = add(L"\\Energy Meter(*)\\Power"); PdhCollectQueryData(q);
}
Sensors::~Sensors() { if (query) PdhCloseQuery(query); }

json Sensors::sample() {
  json cpu = json::object(), out = json::object(), disk = json::object(); const double now = seconds();
  if (query && PdhCollectQueryData(query) == ERROR_SUCCESS) {
    auto one = [](void *c) { PDH_FMT_COUNTERVALUE v{}; return c && PdhGetFormattedCounterValue(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &v) == ERROR_SUCCESS && (v.CStatus == ERROR_SUCCESS || v.CStatus == PDH_CSTATUS_NEW_DATA) ? v.doubleValue : 0.0; };
    auto many = [](void *c) {
      std::vector<std::pair<std::wstring, double>> r; DWORD size = 0, n = 0; if (!c || PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, nullptr) != PDH_STATUS(PDH_MORE_DATA)) return r;
      std::vector<char> b(size); auto *v = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(b.data()); if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &n, v) != ERROR_SUCCESS) return r;
      for (DWORD i = 0; i < n; i++) if (v[i].FmtValue.CStatus == ERROR_SUCCESS || v[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) r.push_back({v[i].szName, v[i].FmtValue.doubleValue});
      return r;
    };
    if (const double hz = one(performance) / 100 * one(frequency) * 1e6; hz > 1e8 && hz < 1e10) cpu["clock"] = hz;
    if (const double l = one(limit) / 100; l > 0 && l <= 1) cpu["limit"] = l;
    double mw = 0; for (auto &[name, v] : many(energy)) if (name.find(L"PKG") != std::wstring::npos) mw += v;
    if (mw > 500 && mw < 1e6) cpu["power"] = mw / 1000;
    // Viele Desktop-PCs melden hier eine feste Fantasiezahl. Erst wenn sich ein Fühler bewegt, ist er glaubwürdig.
    double hot = 0; for (auto &[name, v] : many(zones)) {
      const double c = v / 10 - 273.15; if (c < 15 || c > 125) continue; auto [i, first] = range.try_emplace(name, c, c);
      if (!first) { i->second.first = std::min(i->second.first, c); i->second.second = std::max(i->second.second, c); }
      if (i->second.second - i->second.first >= 1) hot = std::max(hot, c);
    }
    if (hot > 0) out["zone"] = hot;
  }
  const fs::path root = Drives::systemRoot();
  if (auto c = Drives::counters(root)) {
    if (last && now - lastAt > .2 && c->read >= last->read && c->written >= last->written) {
      disk["read"] = double(c->read - last->read) / (now - lastAt); disk["written"] = double(c->written - last->written) / (now - lastAt);
      if (c->time > last->time && c->idle >= last->idle) disk["busy"] = std::clamp(1 - double(c->idle - last->idle) / double(c->time - last->time), 0.0, 1.0);
    }
    last = c; lastAt = now;
  }
  if (now - healthAt > 10) { health = drive(root); healthAt = now; }      // ändert sich langsam
  for (const char *k : {"temp", "warn"}) if (health.contains(k)) disk[k] = health[k];
  SYSTEM_POWER_STATUS p{}; if (GetSystemPowerStatus(&p) && p.BatteryFlag != 255 && !(p.BatteryFlag & 128)) { const bool off = p.ACLineStatus == 0; out["onBattery"] = off; if (off) if (const double w = SystemMonitor::dischargeWatts(); w > .1) out["power"] = w; }
  out["cpu"] = cpu; out["gpu"] = graphics->sample(); out["disk"] = disk; return out;
}

// ───────── Zustand des Laufwerks (SMART) ─────────
json Sensors::drive(const fs::path &root) {
  json r = json::object(); const Handle h = physicalDrive(root); if (!h) return r; DWORD n = 0;
  auto property = [&](STORAGE_PROPERTY_ID id, void *out, DWORD size) { STORAGE_PROPERTY_QUERY q{}; q.PropertyId = id; q.QueryType = PropertyStandardQuery; n = 0; return DeviceIoControl(h.h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, out, size, &n, nullptr) != 0; };
  DEVICE_SEEK_PENALTY_DESCRIPTOR seek{}; if (property(StorageDeviceSeekPenaltyProperty, &seek, sizeof seek) && n >= sizeof seek) r["rotating"] = seek.IncursSeekPenalty != 0;
  auto degrees = [&](int c) { if (c > 0 && c < 120) r["temp"] = c; };

  // NVMe: Protokollseite 2 „SMART / Health Information“
  constexpr size_t head = offsetof(STORAGE_PROPERTY_QUERY, AdditionalParameters), page = 512; std::vector<uint8_t> b(head + sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA) + page);
  auto *q = reinterpret_cast<STORAGE_PROPERTY_QUERY *>(b.data()); q->PropertyId = StorageDeviceProtocolSpecificProperty; q->QueryType = PropertyStandardQuery;
  auto *s = reinterpret_cast<STORAGE_PROTOCOL_SPECIFIC_DATA *>(q->AdditionalParameters); s->ProtocolType = ProtocolTypeNvme; s->DataType = NVMeDataTypeLogPage; s->ProtocolDataRequestValue = 2; s->ProtocolDataOffset = sizeof *s; s->ProtocolDataLength = page;
  if (DeviceIoControl(h.h, IOCTL_STORAGE_QUERY_PROPERTY, b.data(), DWORD(b.size()), b.data(), DWORD(b.size()), &n, nullptr) && n >= sizeof(STORAGE_PROTOCOL_DATA_DESCRIPTOR)) {
    const auto *d = reinterpret_cast<const STORAGE_PROTOCOL_DATA_DESCRIPTOR *>(b.data()); const size_t at = offsetof(STORAGE_PROTOCOL_DATA_DESCRIPTOR, ProtocolSpecificData) + d->ProtocolSpecificData.ProtocolDataOffset;
    if (d->ProtocolSpecificData.ProtocolDataLength >= page && at + page <= b.size()) {
      const uint8_t *x = b.data() + at; r.update({{"warning", x[0]}, {"spare", x[3]}, {"spareMin", x[4]}, {"used", x[5]}, {"written", double(little(x + 48, 8)) * 512000}, {"hours", double(little(x + 128, 8))}, {"errors", double(little(x + 160, 8))}}); degrees(int(little(x + 1, 2)) - 273);
    }
  } else {
    // SATA: Windows liefert die Selbstdiagnose samt Einzelwerten, je 12 Byte: Nummer, 2 × Kennzeichen, Wert, schlechtester Wert, 6 × Rohwert
    STORAGE_PREDICT_FAILURE f{}; if (DeviceIoControl(h.h, IOCTL_STORAGE_PREDICT_FAILURE, nullptr, 0, &f, sizeof f, &n, nullptr) && n >= sizeof f) {
      r["failing"] = f.PredictFailure != 0; double bad = 0; for (size_t i = 2; i + 12 <= 362; i += 12) { const uint8_t *a = f.VendorSpecific + i; if (a[0] == 5 || a[0] == 197) bad += double(little(a + 5, 4)); if (a[0] == 194) degrees(a[5]); }
      r["bad"] = bad;
    }
  }
  std::vector<uint8_t> t(sizeof(STORAGE_TEMPERATURE_DATA_DESCRIPTOR) + 15 * sizeof(STORAGE_TEMPERATURE_INFO)); auto *w = reinterpret_cast<STORAGE_TEMPERATURE_DATA_DESCRIPTOR *>(t.data());
  if (property(StorageDeviceTemperatureProperty, t.data(), DWORD(t.size())) && n >= sizeof *w) { if (w->InfoCount > 0) degrees(w->TemperatureInfo[0].Temperature); if (w->WarningTemperature > 40 && w->WarningTemperature < 120) r["warn"] = w->WarningTemperature; }
  return r;
}

// ───────── Speicherriegel aus den Angaben des Mainboards (SMBIOS, Typ 17) ─────────
json Sensors::memoryModules() {
  const UINT size = GetSystemFirmwareTable('RSMB', 0, nullptr, 0); if (size < 8) return nullptr; std::vector<uint8_t> b(size); if (GetSystemFirmwareTable('RSMB', 0, b.data(), size) != size) return nullptr;
  json list = json::array(); int slots = 0; const size_t end = std::min<size_t>(size, 8 + size_t(little(b.data() + 4, 4)));
  for (size_t i = 8; i + 4 <= end;) {
    const uint8_t *p = b.data() + i; const size_t len = p[1]; if (len < 4 || i + len > end) break;
    if (p[0] == 17 && len >= 0x15) {
      slots++; const unsigned mb = unsigned(little(p + 0x0C, 2)); double bytes = mb == 0x7FFF && len >= 0x20 ? double(little(p + 0x1C, 4)) * 1048576 : mb & 0x8000 ? double(mb & 0x7FFF) * 1024 : double(mb) * 1048576;
      if (mb && mb != 0xFFFF) { json m = {{"size", bytes}, {"form", p[0x0E]}}; if (len >= 0x17) m["speed"] = little(p + 0x15, 2); if (len >= 0x22) m["configured"] = little(p + 0x20, 2); list.push_back(m); }
    }
    i += len; while (i + 1 < end && (b[i] || b[i + 1])) i++; i += 2;      // Texte enden mit zwei Nullen
  }
  return {{"slots", slots}, {"modules", list}};
}

/// Hardwarefehler, die Windows in den letzten 30 Tagen selbst protokolliert hat (WHEA). -1 = nicht lesbar
int Sensors::hardwareErrors() {
  const EVT_HANDLE q = EvtQuery(nullptr, L"System", L"*[System[Provider[@Name='Microsoft-Windows-WHEA-Logger'] and (Level=1 or Level=2 or Level=3) and TimeCreated[timediff(@SystemTime) <= 2592000000]]]", EvtQueryChannelPath); if (!q) return -1;
  int count = 0; EVT_HANDLE e[64]; for (DWORD n = 0; count < 10000 && EvtNext(q, 64, e, 2000, 0, &n) && n;) { count += int(n); for (DWORD i = 0; i < n; i++) EvtClose(e[i]); }
  EvtClose(q); return count;
}
