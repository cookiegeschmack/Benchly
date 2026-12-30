// Systemwerte: Auslastung, Speicher, Grafik, Akku, Autostart und Rechnerdaten.
#include "Benchly.h"
#include "benchly_core.h"
#include <initguid.h>
#include <winioctl.h>
#include <batclass.h>
#include <devguid.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <setupapi.h>
#include <shlobj.h>
#include <winternl.h>
#include <algorithm>

namespace {
struct CpuTimes { LARGE_INTEGER idle, kernel, user, dpc, interrupt; ULONG interrupts; };
struct PageFile { ULONG next, total, inUse, peak; UNICODE_STRING name; };
constexpr auto CpuTimesInfo = SYSTEM_INFORMATION_CLASS(8), PageFileInfo = SYSTEM_INFORMATION_CLASS(18);

std::wstring reg(HKEY root, const wchar_t *key, const wchar_t *value) {
  wchar_t b[1024]; DWORD n = sizeof b; if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, b, &n) != ERROR_SUCCESS) return {};
  std::wstring s = b; auto i = s.find_first_not_of(L' '), j = s.find_last_not_of(L' '); return i == std::wstring::npos ? L"" : s.substr(i, j - i + 1);
}
std::string shorten(std::wstring s) {      // „AMD Ryzen 5 3600 6-Core Processor“ → „AMD Ryzen 5 3600“, „Intel(R) Core(TM)…“ → „Intel Core…“
  for (const wchar_t *x : {L"(R)", L"(TM)", L"(r)", L"(tm)", L" CPU", L" Processor"}) for (size_t i; (i = s.find(x)) != std::wstring::npos;) s.erase(i, wcslen(x));
  if (size_t i = s.find(L" @ "); i != std::wstring::npos) s.resize(i);
  if (size_t i = s.find(L"-Core"); i != std::wstring::npos) { size_t a = s.rfind(L' ', i); if (a != std::wstring::npos) s.erase(a, i + 5 - a); }
  std::wstring r; for (wchar_t c : s) if (c != L' ' || (!r.empty() && r.back() != L' ')) r += c;
  while (!r.empty() && r.back() == L' ') r.pop_back();
  return utf8(r);
}
bool placeholder(const std::wstring &s) { const std::wstring l = lower(s); return l.empty() || l.find(L"o.e.m") != std::wstring::npos || l == L"system product name" || l == L"system manufacturer" || l == L"default string" || l == L"system version" || l == L"invalid"; }

/// Ruft `each(Gerät, Abfrage, Angaben)` für jeden eingebauten Akku auf
template <class F> void eachBattery(F each) {
  HDEVINFO set = SetupDiGetClassDevsW(&GUID_DEVCLASS_BATTERY, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (set == INVALID_HANDLE_VALUE) return;
  SP_DEVICE_INTERFACE_DATA di{sizeof di, {}, 0, 0};
  for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &GUID_DEVCLASS_BATTERY, i, &di); i++) {
    DWORD n = 0; SetupDiGetDeviceInterfaceDetailW(set, &di, nullptr, 0, &n, nullptr); std::vector<char> b(n); auto *d = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(b.data()); if (n < sizeof *d) continue; d->cbSize = sizeof *d;
    if (!SetupDiGetDeviceInterfaceDetailW(set, &di, d, n, nullptr, nullptr)) continue;
    Handle h(CreateFileW(d->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)); if (!h) continue;
    BATTERY_QUERY_INFORMATION q{}; DWORD wait = 0; BATTERY_INFORMATION bi{}; if (!DeviceIoControl(h.h, IOCTL_BATTERY_QUERY_TAG, &wait, sizeof wait, &q.BatteryTag, sizeof q.BatteryTag, &n, nullptr) || !q.BatteryTag) continue;
    if (DeviceIoControl(h.h, IOCTL_BATTERY_QUERY_INFORMATION, &q, sizeof q, &bi, sizeof bi, &n, nullptr) && (bi.Capabilities & BATTERY_SYSTEM_BATTERY)) each(h.h, q, bi);
  }
  SetupDiDestroyDeviceInfoList(set);
}
json battery() {
  SYSTEM_POWER_STATUS p{}; if (!GetSystemPowerStatus(&p) || p.BatteryFlag == 255 || (p.BatteryFlag & 128)) return nullptr;
  json r = {{"plugged", p.ACLineStatus == 1}, {"charge", p.BatteryLifePercent <= 100 ? p.BatteryLifePercent / 100.0 : 0}};
  double design = 0, full = 0; ULONG cycles = 0; bool relative = false;
  eachBattery([&](HANDLE, BATTERY_QUERY_INFORMATION &, const BATTERY_INFORMATION &b) { design += b.DesignedCapacity; full += b.FullChargedCapacity; cycles = std::max(cycles, b.CycleCount); relative |= (b.Capabilities & BATTERY_CAPACITY_RELATIVE) != 0; });
  r["cycles"] = cycles; r["health"] = design > 0 ? std::min(1.0, full / design) : 0; if (full > 0 && !relative) r["wattHours"] = full / 1000;      // sonst nur Verhältniszahlen ohne Einheit
  return r;
}

/// Programm aus einer Befehlszeile lesen: „"C:\X\a.exe" -min“ oder „C:\Program Files\X\a.exe -min“
fs::path programOf(const std::wstring &cmd) {
  wchar_t b[4096]; std::wstring s = ExpandEnvironmentStringsW(cmd.c_str(), b, 4096) ? b : cmd; if (s.empty()) return {};
  if (s[0] == L'"') { size_t e = s.find(L'"', 1); return s.substr(1, e == std::wstring::npos ? e : e - 1); }
  std::error_code ec; for (size_t i = s.find(L' '); i != std::wstring::npos; i = s.find(L' ', i + 1)) { fs::path p = s.substr(0, i); if (fs::is_regular_file(p, ec)) return p; }
  if (fs::is_regular_file(s, ec)) return s; const size_t x = lower(s).find(L".exe"); return x == std::wstring::npos ? s.substr(0, s.find(L' ')) : s.substr(0, x + 4);
}
/// Im Task-Manager abgeschaltete Einträge starten nicht mit und zählen deshalb nicht
bool switchedOff(HKEY root, const wchar_t *kind, const std::wstring &name) {
  BYTE b[32]; DWORD n = sizeof b; const std::wstring key = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\") + kind;
  return RegGetValueW(root, key.c_str(), name.c_str(), RRF_RT_REG_BINARY, nullptr, b, &n) == ERROR_SUCCESS && n > 0 && (b[0] & 1);
}
json autostart() {
  json out = json::array(); std::error_code ec;
  auto add = [&](const std::wstring &label, const fs::path &program, const fs::path &file) {
    const bool there = program.empty() || !program.is_absolute() || fs::exists(program, ec); out.push_back({{"label", utf8(label)}, {"program", utf8(program)}, {"file", utf8(!file.empty() ? file : there ? program : fs::path())}, {"always", false}, {"missing", !there}});
  };
  const wchar_t *run = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"; struct Place { HKEY root; REGSAM view; const wchar_t *kind; };
  for (Place p : {Place{HKEY_CURRENT_USER, 0, L"Run"}, Place{HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY, L"Run"}, Place{HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY, L"Run32"}}) {
    HKEY k; if (RegOpenKeyExW(p.root, run, 0, KEY_READ | p.view, &k) != ERROR_SUCCESS) continue;
    for (DWORD i = 0;; i++) {
      wchar_t name[512]; std::vector<wchar_t> v(8192); DWORD n = 512, t = 0, z = DWORD(v.size() * 2 - 2); LSTATUS s = RegEnumValueW(k, i, name, &n, nullptr, &t, reinterpret_cast<BYTE *>(v.data()), &z);
      if (s == ERROR_NO_MORE_ITEMS) break; if (s != ERROR_SUCCESS || !n || (t != REG_SZ && t != REG_EXPAND_SZ) || switchedOff(p.root, p.kind, name)) continue; add(name, programOf(v.data()), {});
    }
    RegCloseKey(k);
  }
  for (auto &[folder, root] : {std::pair{knownFolder(FOLDERID_Startup), HKEY_CURRENT_USER}, std::pair{knownFolder(FOLDERID_CommonStartup), HKEY_LOCAL_MACHINE}})
    for (auto &f : fs::directory_iterator(folder, ec)) {
      if (lower(f.path().filename()) == L"desktop.ini" || switchedOff(root, L"StartupFolder", f.path().filename())) continue; fs::path to;
      if (lower(f.path().extension()) == L".lnk") {
        ComPtr<IShellLinkW> l; ComPtr<IPersistFile> pf; wchar_t b[MAX_PATH] = L"";
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) && SUCCEEDED(l.As(&pf)) && SUCCEEDED(pf->Load(f.path().c_str(), STGM_READ)) && l->GetPath(b, MAX_PATH, nullptr, 0) == S_OK) to = b;
      }
      add(f.path().stem(), to, f.path());
    }
  return out;
}
} // namespace

SystemMonitor::SystemMonitor() {
  if (PdhOpenQueryW(nullptr, 0, reinterpret_cast<PDH_HQUERY *>(&query)) != ERROR_SUCCESS) { query = nullptr; return; }
  if (PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, reinterpret_cast<PDH_HCOUNTER *>(&load)) != ERROR_SUCCESS) load = nullptr;
  if (PdhAddEnglishCounterW(query, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, reinterpret_cast<PDH_HCOUNTER *>(&memory)) != ERROR_SUCCESS) memory = nullptr;
  PdhCollectQueryData(query);
}
SystemMonitor::~SystemMonitor() { if (query) PdhCloseQuery(query); }

/// Auslastung wie im Task-Manager: je Karte und Einheit über alle Prozesse summieren, der höchste Wert zählt
json SystemMonitor::gpu() {
  if (!query || PdhCollectQueryData(query) != ERROR_SUCCESS) return json::object();
  auto read = [](void *counter, auto each) {
    if (!counter) return false; DWORD size = 0, n = 0; if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &size, &n, nullptr) != PDH_STATUS(PDH_MORE_DATA)) return false;
    std::vector<char> b(size); auto *v = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W *>(b.data()); if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &size, &n, v) != ERROR_SUCCESS) return false;
    for (DWORD i = 0; i < n; i++) if (v[i].FmtValue.CStatus == ERROR_SUCCESS || v[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA) each(std::wstring_view(v[i].szName), v[i].FmtValue.doubleValue);
    return true;
  };
  std::map<std::wstring, double> engines; double top = 0, mem = 0;      // Name: pid_1234_luid_0x…_phys_0_eng_0_engtype_3D
  if (!read(load, [&](std::wstring_view s, double v) { const size_t i = s.find(L"luid_"); if (i != std::wstring_view::npos) engines[std::wstring(s.substr(i))] += v; })) return json::object();
  for (auto &e : engines) top = std::max(top, e.second);
  read(memory, [&](std::wstring_view, double v) { mem = std::max(mem, v); });
  return {{"load", std::min(1.0, top / 100)}, {"memory", mem}};
}

json SystemMonitor::sample() {
  std::vector<CpuTimes> t(256); ULONG n = 0; std::vector<double> cores; double sum = 0;
  if (NT_SUCCESS(NtQuerySystemInformation(CpuTimesInfo, t.data(), ULONG(t.size() * sizeof(CpuTimes)), &n))) {
    t.resize(n / sizeof(CpuTimes)); std::vector<std::pair<uint64_t, uint64_t>> now; for (auto &c : t) now.push_back({uint64_t(c.kernel.QuadPart + c.user.QuadPart), uint64_t(c.idle.QuadPart)});      // Kernelzeit enthält den Leerlauf
    for (size_t i = 0; i < now.size(); i++) { const double all = last.size() == now.size() ? double(now[i].first - last[i].first) : 0; cores.push_back(all > 0 ? std::clamp(1 - double(now[i].second - last[i].second) / all, 0.0, 1.0) : 0); sum += cores.back(); }
    last = std::move(now);
  }
  MEMORYSTATUSEX m{}; m.dwLength = sizeof m; GlobalMemoryStatusEx(&m); double swap = 0; std::vector<char> b(4096); SYSTEM_INFO si; GetSystemInfo(&si);
  if (NT_SUCCESS(NtQuerySystemInformation(PageFileInfo, b.data(), ULONG(b.size()), &n)) && n >= sizeof(PageFile)) for (auto *p = reinterpret_cast<PageFile *>(b.data());; p = reinterpret_cast<PageFile *>(reinterpret_cast<char *>(p) + p->next)) { swap += double(p->inUse) * si.dwPageSize; if (!p->next) break; }
  static const HANDLE low = CreateMemoryResourceNotification(LowMemoryResourceNotification); BOOL scarce = FALSE; if (low) QueryMemoryResourceNotification(low, &scarce);
  const double total = double(m.ullTotalPhys), avail = double(m.ullAvailPhys);
  // Keine Angabe „thermal“: Windows bietet dafür keine allgemeine Schnittstelle, die Oberfläche zeigt „nicht messbar“
  return {{"cores", cores}, {"cpu", cores.empty() ? 0 : sum / double(cores.size())}, {"memory", {{"total", total}, {"used", total - avail}, {"swap", swap}, {"pressure", avail < total * .03 ? 4 : scarce || avail < total * .08 ? 2 : 1}}}, {"gpu", gpu()}};
}

json SystemMonitor::machine(const std::string &gpuName) {
  const wchar_t *bios = L"HARDWARE\\DESCRIPTION\\System\\BIOS", *nt = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion"; const HKEY lm = HKEY_LOCAL_MACHINE;
  std::wstring maker = reg(lm, bios, L"SystemManufacturer"), model = reg(lm, bios, L"SystemProductName"); if (startsWith(maker, L"Lenovo") && !placeholder(reg(lm, bios, L"SystemVersion"))) model = reg(lm, bios, L"SystemVersion");      // Lenovo führt dort den Namen, sonst nur eine Nummer
  if (placeholder(model)) { maker = reg(lm, bios, L"BaseBoardManufacturer"); model = reg(lm, bios, L"BaseBoardProduct"); }
  const int build = _wtoi(reg(lm, nt, L"CurrentBuildNumber").c_str()); ULONGLONG kb = 0; MEMORYSTATUSEX m{}; m.dwLength = sizeof m; GlobalMemoryStatusEx(&m); if (!GetPhysicallyInstalledSystemMemory(&kb)) kb = m.ullTotalPhys / 1024;
  json d = {{"platform", "win"}, {"model", placeholder(model) ? "PC" : utf8(model)}, {"cpu", shorten(reg(lm, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString"))}, {"threads", bl_hardware_threads()}, {"ram", double(kb) * 1024},
            {"os", std::string(build >= 22000 ? "Windows 11 " : "Windows 10 ") + utf8(reg(lm, nt, L"DisplayVersion"))}, {"gpu", gpuName}};
  if (d["cpu"] == "") d["cpu"] = "Prozessor"; if (!placeholder(model)) d["modelName"] = utf8(model);
  DWORD n = 0; GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &n); std::vector<char> b(n); std::map<int, int> classes; int cores = 0;
  if (n && GetLogicalProcessorInformationEx(RelationProcessorCore, reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(b.data()), &n))
    for (DWORD i = 0; i < n;) { auto *p = reinterpret_cast<SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *>(b.data() + i); classes[p->Processor.EfficiencyClass]++; cores++; i += p->Size; }
  if (cores) d["cores"] = cores;
  if (classes.size() > 1) { d["perfCores"] = classes.rbegin()->second; d["effCores"] = cores - classes.rbegin()->second; }
  wchar_t host[256]; n = 256; if (GetComputerNameExW(ComputerNamePhysicalDnsHostname, host, &n)) d["name"] = utf8(host);
  // Kennung zum Wiedererkennen eines Geräts. Nur ein gekürzter Hash, die echte Kennung wird nirgends gespeichert.
  wchar_t guid[64]; n = sizeof guid; if (RegGetValueW(lm, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, guid, &n) == ERROR_SUCCESS) d["device"] = sha256("benchly-geraet-" + utf8(guid)).substr(0, 12);
  return d;
}

double SystemMonitor::dischargeWatts() {
  double mw = 0; eachBattery([&](HANDLE h, BATTERY_QUERY_INFORMATION &q, const BATTERY_INFORMATION &b) {
    BATTERY_WAIT_STATUS w{}; w.BatteryTag = q.BatteryTag; BATTERY_STATUS s{}; DWORD n = 0;
    if (!(b.Capabilities & BATTERY_CAPACITY_RELATIVE) && DeviceIoControl(h, IOCTL_BATTERY_QUERY_STATUS, &w, sizeof w, &s, sizeof s, &n, nullptr) && s.Rate != LONG(BATTERY_UNKNOWN_RATE) && s.Rate < 0) mw -= s.Rate;
  });
  return mw / 1000;
}

json SystemMonitor::facts() {
  SYSTEM_POWER_STATUS p{}; GetSystemPowerStatus(&p); json d = {{"uptime", double(GetTickCount64()) / 1000}, {"system", Drives::describe(Drives::systemRoot())}, {"autostart", autostart()}, {"lowPower", p.SystemStatusFlag == 1}};
  if (json b = battery(); !b.is_null()) d["battery"] = b;
  if (json x = Sensors::drive(Drives::systemRoot()); !x.empty()) d["disk"] = x;
  if (json m = Sensors::memoryModules(); !m.is_null()) d["memory"] = m;
  if (const int n = Sensors::hardwareErrors(); n >= 0) d["hardwareErrors"] = n;
  return d;
}
