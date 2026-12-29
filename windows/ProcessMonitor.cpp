// Prozesse auflisten, dem zugehörigen Programm zuordnen und auf Wunsch beenden. Dazu: andere Programme vor einem Test schließen.
#include "Benchly.h"
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <winternl.h>
#include <algorithm>
#include <unordered_map>

namespace {
// Vollständiger Aufbau; die Windows-Header zeigen davon nur einen Teil
struct Entry {
  ULONG next, threads; LARGE_INTEGER privateSet; ULONG faults, peakThreads; ULONGLONG cycles; LARGE_INTEGER created, user, kernel; UNICODE_STRING name; LONG priority; HANDLE pid, parent; ULONG handles, session; ULONG_PTR key;
  SIZE_T peakVirtual, virtualSize; ULONG pageFaults; SIZE_T peakSet, workingSet, qpPeak, qpUse, qnPeak, qnUse, pagefile, peakPagefile, privatePages; LARGE_INTEGER reads, writes, others, readBytes, writeBytes, otherBytes;
};
struct PathQuery { HANDLE pid; UNICODE_STRING name; };
constexpr auto ProcessPath = SYSTEM_INFORMATION_CLASS(88);

struct Raw { DWORD pid, parent; double start; uint64_t cpu, io; double mem; std::wstring name; };
double unix(const LARGE_INTEGER &t) { return double(t.QuadPart - 116444736000000000LL) / 1e7; }
std::vector<Raw> snapshot() {
  std::vector<char> b(1 << 20); ULONG n = 0; NTSTATUS s;
  while ((s = NtQuerySystemInformation(SystemProcessInformation, b.data(), ULONG(b.size()), &n)) == NTSTATUS(0xC0000004)) b.resize(size_t(n) + (1 << 18));
  std::vector<Raw> r; if (!NT_SUCCESS(s)) return r;
  for (auto *e = reinterpret_cast<Entry *>(b.data());; e = reinterpret_cast<Entry *>(reinterpret_cast<char *>(e) + e->next)) {
    if (e->pid) r.push_back({DWORD(reinterpret_cast<ULONG_PTR>(e->pid)), DWORD(reinterpret_cast<ULONG_PTR>(e->parent)), unix(e->created), uint64_t(e->user.QuadPart + e->kernel.QuadPart), uint64_t(e->readBytes.QuadPart + e->writeBytes.QuadPart), double(e->privateSet.QuadPart), e->name.Buffer ? std::wstring(e->name.Buffer, e->name.Length / 2) : L"System"});
    if (!e->next) break;
  }
  return r;
}
/// „\Device\HarddiskVolume3\X“ → „C:\X“
std::wstring dosPath(const std::wstring &nt) {
  static std::mutex m; static std::vector<std::pair<std::wstring, std::wstring>> map; std::lock_guard<std::mutex> l(m);
  for (int again = 0; again < 2; again++) {
    for (auto &[dev, dos] : map) if (nt.size() > dev.size() && nt[dev.size()] == L'\\' && startsWith(nt, dev)) return dos + nt.substr(dev.size());
    if (again) break; map.clear(); for (wchar_t c = L'A'; c <= L'Z'; c++) { const std::wstring d = std::wstring(1, c) + L":"; wchar_t b[512]; if (QueryDosDeviceW(d.c_str(), b, 512)) map.push_back({b, d}); }
  }
  return nt;
}
std::vector<char> userSid() { std::vector<char> b(256); Handle t; DWORD n = 0; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t.h) || !GetTokenInformation(t.h, TokenUser, b.data(), DWORD(b.size()), &n)) b.clear(); return b; }
bool ownedByMe(HANDLE p) {
  static const std::vector<char> me = userSid(); char b[256]; Handle t; DWORD n = 0; if (me.empty() || !OpenProcessToken(p, TOKEN_QUERY, &t.h) || !GetTokenInformation(t.h, TokenUser, b, sizeof b, &n)) return false;
  return EqualSid(reinterpret_cast<const TOKEN_USER *>(me.data())->User.Sid, reinterpret_cast<TOKEN_USER *>(b)->User.Sid);
}
const std::wstring &windowsDir() { static const std::wstring d = [] { wchar_t b[MAX_PATH]; GetSystemWindowsDirectoryW(b, MAX_PATH); return std::wstring(b) + L"\\"; }(); return d; }
bool belongsToWindows(const std::wstring &path) {
  static const std::vector<std::wstring> dirs = [] { std::vector<std::wstring> d = {windowsDir()}; const std::wstring data = knownFolder(FOLDERID_ProgramData), pf = knownFolder(FOLDERID_ProgramFiles); for (const wchar_t *x : {L"\\Microsoft\\Windows Defender\\", L"\\Microsoft\\Windows Security Health\\"}) d.push_back(data + x); for (const wchar_t *x : {L"\\Windows Defender\\", L"\\Windows Defender Advanced Threat Protection\\", L"\\Common Files\\microsoft shared\\ink\\", L"\\WindowsApps\\MicrosoftWindows.", L"\\WindowsApps\\Microsoft.Windows."}) d.push_back(pf + x); return d; }();
  return path.empty() || std::any_of(dirs.begin(), dirs.end(), [&](auto &d) { return startsWith(path, d); });
}
/// Ordner, in dem ein Programm als Ganzes liegt. „C:\Program Files\Google\Chrome\Application\chrome.exe“ → „…\Google\Chrome“
std::wstring homeOf(const std::wstring &path) {
  static const std::vector<std::wstring> roots = [] { std::vector<std::wstring> r; for (const GUID &g : {FOLDERID_ProgramFiles, FOLDERID_ProgramFilesX86}) r.push_back(knownFolder(g).wstring() + L"\\"); const std::wstring local = knownFolder(FOLDERID_LocalAppData); r.insert(r.begin(), {r[0] + L"WindowsApps\\", r[0] + L"Common Files\\", local + L"\\Programs\\"}); r.push_back(local + L"\\"); r.push_back(knownFolder(FOLDERID_RoamingAppData).wstring() + L"\\"); r.push_back(knownFolder(FOLDERID_ProgramData).wstring() + L"\\"); return r; }();
  for (auto &r : roots) if (startsWith(path, r)) {
    size_t a = path.find(L'\\', r.size()); if (a == std::wstring::npos) return path; const std::wstring first = lower(path.substr(r.size(), a - r.size()));
    if (first == L"google" || first == L"microsoft" || first == L"mozilla" || first == L"adobe" || first == L"jetbrains" || first == L"bravesoftware") { size_t b = path.find(L'\\', a + 1); if (b != std::wstring::npos) a = b; }      // Hersteller-Ordner enthalten mehrere Programme
    return lower(path.substr(0, a));
  }
  return lower(fs::path(path).parent_path());
}
/// Kommandozeilen-Werkzeug (node, git, python)? Steht im Kopf der exe.
bool isConsole(const std::wstring &path) {
  static std::mutex m; static std::unordered_map<std::wstring, bool> known; { std::lock_guard<std::mutex> l(m); auto i = known.find(path); if (i != known.end()) return i->second; }
  bool r = false; Handle f(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr)); char b[4096]; DWORD n = 0;
  if (f && ReadFile(f.h, b, sizeof b, &n, nullptr) && n > sizeof(IMAGE_DOS_HEADER)) { auto *d = reinterpret_cast<IMAGE_DOS_HEADER *>(b); if (d->e_magic == IMAGE_DOS_SIGNATURE && d->e_lfanew > 0 && size_t(d->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) <= n) r = reinterpret_cast<IMAGE_NT_HEADERS64 *>(b + d->e_lfanew)->OptionalHeader.Subsystem == IMAGE_SUBSYSTEM_WINDOWS_CUI; }      // gleiche Stelle bei 32 und 64 Bit
  std::lock_guard<std::mutex> l(m); return known[path] = r;
}
std::string quoted(const std::wstring &n) { return "„" + utf8(n) + "“"; }
} // namespace

/// Ohne diese Prozesse stürzt die Sitzung oder das System ab, oder Desktop und Anmeldung fallen aus. Benchly beendet sie nie.
bool ProcessMonitor::critical(const std::wstring &n) {
  static const std::set<std::wstring> s = {L"system", L"registry", L"secure system", L"memory compression", L"smss.exe", L"csrss.exe", L"wininit.exe", L"winlogon.exe", L"services.exe", L"lsass.exe", L"lsaiso.exe", L"svchost.exe", L"dwm.exe", L"fontdrvhost.exe", L"explorer.exe", L"sihost.exe", L"ctfmon.exe", L"taskhostw.exe",
                                           L"shellexperiencehost.exe", L"startmenuexperiencehost.exe", L"textinputhost.exe", L"runtimebroker.exe", L"applicationframehost.exe", L"audiodg.exe", L"conhost.exe", L"logonui.exe", L"msmpeng.exe"};
  return s.count(lower(n)) > 0;
}
std::wstring ProcessMonitor::pathOf(DWORD pid) {
  std::wstring b(2048, 0); PathQuery q{}; q.pid = reinterpret_cast<HANDLE>(ULONG_PTR(pid)); q.name.Buffer = b.data(); q.name.MaximumLength = USHORT(b.size() * 2); ULONG n = 0;
  if (!NT_SUCCESS(NtQuerySystemInformation(ProcessPath, &q, sizeof q, &n)) || !q.name.Length) return {};
  b.resize(q.name.Length / 2); return b[0] == L'\\' ? dosPath(b) : std::wstring();
}
std::wstring ProcessMonitor::appName(const std::wstring &exe) {
  static std::mutex m; static std::unordered_map<std::wstring, std::wstring> names; { std::lock_guard<std::mutex> l(m); auto i = names.find(exe); if (i != names.end()) return i->second; }
  const FileInfo f = fileInfo(exe); auto fine = [](const std::wstring &s) { return !s.empty() && s.find(L'\\') == std::wstring::npos && lower(fs::path(s).extension()) != L".exe"; };      // manche Hersteller tragen dort nur Dateinamen ein
  std::wstring n = fine(f.description) ? f.description : fine(f.product) ? f.product : fs::path(exe).stem().wstring(); if (n.size() > 60) n.resize(60);
  std::lock_guard<std::mutex> l(m); return names[exe] = n;
}

/// CPU in Prozent eines Kerns, seit dem letzten Aufruf
json ProcessMonitor::sample() {
  const auto raw = snapshot(); const double now = seconds(); const DWORD own = GetCurrentProcessId(); std::map<DWORD, Last> next; std::unordered_map<DWORD, const Raw *> byPid; std::unordered_map<DWORD, std::wstring> paths;
  for (auto &r : raw) { byPid[r.pid] = &r; paths[r.pid] = pathOf(r.pid); }
  auto parent = [&](const Raw *r) -> const Raw * { auto i = byPid.find(r->parent); return i != byPid.end() && i->second->start <= r->start && i->second != r ? i->second : nullptr; };      // Nummern werden neu vergeben: Eltern müssen älter sein
  // Oberster Prozess desselben Programms. Eingebettete Webseiten (WebView2) zählen zu dem Programm, das sie anzeigt.
  auto topOf = [&](const Raw *r) {
    const Raw *top = r; const std::wstring *home = nullptr; std::wstring h;
    for (const Raw *p = parent(r); p; p = parent(p)) {
      const std::wstring &path = paths[p->pid]; if (belongsToWindows(path)) break; const bool web = lower(top->name) == L"msedgewebview2.exe";
      if (!web) { if (!home) { h = homeOf(paths[top->pid]); home = &h; } if (homeOf(path) != *home) break; } else home = nullptr;
      top = p;
    }
    return top;
  };
  json out = json::array();
  for (auto &r : raw) {
    const std::wstring &path = paths[r.pid]; const bool system = belongsToWindows(path); double cpu = 0, io = 0;
    if (auto l = last.find(r.pid); l != last.end() && l->second.start == uint64_t(r.start * 1000) && now > l->second.at && r.cpu >= l->second.cpu) { const double s = now - l->second.at; cpu = double(r.cpu - l->second.cpu) / 1e7 / s * 100; io = double(r.io >= l->second.io ? r.io - l->second.io : 0) / s; }
    next[r.pid] = {r.cpu, r.io, uint64_t(r.start * 1000), now};
    bool mine = false, killable = false; if (Handle h{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, r.pid)}) { BOOL crit = FALSE; mine = ownedByMe(h.h); IsProcessCritical(h.h, &crit); killable = mine && !crit && !critical(r.name) && Handle(OpenProcess(PROCESS_TERMINATE, FALSE, r.pid)); }
    const Raw *top = system ? &r : topOf(&r); const std::wstring &topPath = paths[top->pid]; const bool self = r.pid == own || top->pid == own;
    json d = {{"pid", r.pid}, {"ppid", r.parent}, {"name", utf8(r.name)}, {"path", utf8(path)}, {"cpu", cpu}, {"mem", r.mem}, {"io", io}, {"start", r.start}, {"system", system}, {"mine", mine}, {"self", self}, {"killable", killable && !self}};
    if (!system && !isConsole(topPath)) { d["app"] = utf8(appName(topPath)); d["appPath"] = utf8(topPath); d["main"] = top == &r; }
    else if (!system) for (const Raw *p = parent(top); p; p = parent(p)) { const std::wstring &q = paths[p->pid]; if (belongsToWindows(q)) continue; if (!isConsole(q)) { d["startedBy"] = utf8(appName(q)); break; } }
    out.push_back(std::move(d));
  }
  last = std::move(next); return out;
}

json ProcessMonitor::icon(const std::string &p) {
  const fs::path path = wide(p); std::error_code e; if (!path.is_absolute() || !fs::exists(path, e)) return nullptr;
  ComPtr<IShellItemImageFactory> f; HBITMAP bm = nullptr; if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&f))) || FAILED(f->GetImage({64, 64}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bm))) return nullptr;
  json r; ComPtr<IWICImagingFactory> w; ComPtr<IWICBitmap> b; ComPtr<IWICBitmapScaler> sc; ComPtr<IStream> s; ComPtr<IWICBitmapEncoder> en; ComPtr<IWICBitmapFrameEncode> fr; WICPixelFormatGUID px = GUID_WICPixelFormat32bppBGRA; HGLOBAL g = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&w))) && SUCCEEDED(w->CreateBitmapFromHBITMAP(bm, nullptr, WICBitmapUsePremultipliedAlpha, &b)) && SUCCEEDED(w->CreateBitmapScaler(&sc)) && SUCCEEDED(sc->Initialize(b.Get(), 64, 64, WICBitmapInterpolationModeFant)) &&
      SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &s)) && SUCCEEDED(w->CreateEncoder(GUID_ContainerFormatPng, nullptr, &en)) && SUCCEEDED(en->Initialize(s.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(en->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(64, 64)) &&
      SUCCEEDED(fr->SetPixelFormat(&px)) && SUCCEEDED(fr->WriteSource(sc.Get(), nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(en->Commit()) && SUCCEEDED(GetHGlobalFromStream(s.Get(), &g))) {
    STATSTG st{}; s->Stat(&st, STATFLAG_NONAME); if (auto *d = static_cast<const uint8_t *>(GlobalLock(g))) { r = "data:image/png;base64," + base64(d, size_t(st.cbSize.QuadPart)); GlobalUnlock(g); }
  }
  DeleteObject(bm); return r;
}

/// Beendet genau den angezeigten Prozess. `start` schützt davor, dass die Nummer inzwischen neu vergeben wurde.
json ProcessMonitor::terminate(DWORD pid, double start, bool force) {
  auto no = [](std::string m) { return json{{"ok", false}, {"message", std::move(m)}}; }; const auto all = snapshot(); auto r = std::find_if(all.begin(), all.end(), [&](auto &x) { return x.pid == pid; });
  Handle h(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid));      // hält die Nummer fest, solange wir arbeiten
  if (r == all.end() || std::fabs(r->start - start) > .01) return {{"ok", true}, {"gone", true}, {"message", "Der Prozess läuft bereits nicht mehr."}};
  BOOL crit = FALSE; if (h) IsProcessCritical(h.h, &crit); if (pid == GetCurrentProcessId() || crit || critical(r->name)) return no(quoted(r->name) + " ist für das System nötig und wird von Benchly nicht beendet.");
  if (!h || !ownedByMe(h.h)) return no(quoted(r->name) + " gehört dem System oder einem anderen Benutzer. Dafür sind Administratorrechte nötig.");
  const auto windows = AppCloser::windowsOf(pid);
  if (!force && !windows.empty()) for (HWND w : windows) PostMessageW(w, WM_CLOSE, 0, 0);      // höflich: Programme mit ungesicherten Änderungen fragen nach
  else { Handle k(OpenProcess(PROCESS_TERMINATE, FALSE, pid)); if (!k || !TerminateProcess(k.h, 1)) { const DWORD e = GetLastError(); if (WaitForSingleObject(h.h, 0) != WAIT_OBJECT_0) return no(quoted(r->name) + " konnte nicht beendet werden: " + errorText(e)); } }
  if (WaitForSingleObject(h.h, 3000) == WAIT_OBJECT_0) return {{"ok", true}, {"message", quoted(r->name) + " wurde beendet."}};
  return {{"ok", false}, {"stillRunning", true}, {"message", force ? quoted(r->name) + " reagiert nicht." : quoted(r->name) + " läuft noch. Vielleicht fragt das Programm, ob du etwas sichern willst, oder es läuft im Infobereich weiter."}};
}

// ───────── Andere Programme vor einem Test schließen ─────────
// Immer höflich (wie ein Klick auf das X), nie erzwungen: Programme mit ungesicherten Änderungen fragen dadurch selbst nach.
namespace {
/// Fenster, die auch in der Taskleiste stehen
bool inTaskbar(HWND w) {
  if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER)) return false; const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE); if ((ex & WS_EX_TOOLWINDOW) || ((ex & WS_EX_NOACTIVATE) && !(ex & WS_EX_APPWINDOW)) || !GetWindowTextLengthW(w)) return false;
  DWORD cloaked = 0; DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked); return !cloaked;
}
struct Window { HWND w; DWORD pid; std::wstring path, title; bool framed = false; };
std::vector<Window> taskbar() {
  std::vector<HWND> all; EnumWindows([](HWND w, LPARAM l) -> BOOL { if (inTaskbar(w)) reinterpret_cast<std::vector<HWND> *>(l)->push_back(w); return TRUE; }, reinterpret_cast<LPARAM>(&all)); std::vector<Window> r;
  for (HWND w : all) {
    Window x{w, 0, {}, {}}; GetWindowThreadProcessId(w, &x.pid); x.path = ProcessMonitor::pathOf(x.pid); wchar_t t[256] = L""; GetWindowTextW(w, t, 256); x.title = t;
    if (lower(fs::path(x.path).filename()) == L"applicationframehost.exe") {      // Store-Apps stecken in einem fremden Rahmen
      std::pair<DWORD, DWORD> ids{x.pid, 0}; EnumChildWindows(w, [](HWND c, LPARAM l) -> BOOL { auto *i = reinterpret_cast<std::pair<DWORD, DWORD> *>(l); DWORD p = 0; GetWindowThreadProcessId(c, &p); if (p != i->first) { i->second = p; return FALSE; } return TRUE; }, reinterpret_cast<LPARAM>(&ids));
      if (!ids.second) continue; x.framed = true; x.pid = ids.second; x.path = ProcessMonitor::pathOf(x.pid);
    }
    const std::wstring name = fs::path(x.path).filename(); if (x.path.empty() || x.pid == GetCurrentProcessId() || ProcessMonitor::critical(name) || startsWith(name, L"Benchly")) continue;
    r.push_back(std::move(x));
  }
  return r;
}
} // namespace
std::vector<HWND> AppCloser::windowsOf(DWORD pid) { std::vector<HWND> r; for (auto &w : taskbar()) if (w.pid == pid) r.push_back(w.w); return r; }
json AppCloser::list() {
  std::map<DWORD, Window> apps; for (auto &w : taskbar()) apps.emplace(w.pid, w); std::vector<std::pair<std::wstring, json>> v;
  for (auto &[pid, w] : apps) { std::wstring n = w.framed || belongsToWindows(w.path) ? w.title : ProcessMonitor::appName(w.path); v.push_back({n, {{"pid", pid}, {"name", utf8(n)}, {"path", utf8(w.path)}}}); }
  std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, a.first.c_str(), -1, b.first.c_str(), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN; });
  json out = json::array(); for (auto &x : v) out.push_back(std::move(x.second)); return out;
}
/// Schließt genau die übergebenen Programme und meldet nach spätestens 8 Sekunden die Namen derer, deren Fenster noch offen ist.
/// Manche Programme laufen danach im Infobereich weiter. Das ist ihre normale Einstellung und gilt hier als geschlossen.
void AppCloser::close(const json &wanted, std::function<void(json)> done) {
  std::vector<std::pair<DWORD, std::string>> left; const auto open = taskbar();
  if (wanted.is_array()) for (auto &a : wanted) { const DWORD pid = DWORD(num(a, "pid")); bool hit = false; for (auto &w : open) if (w.pid == pid && utf8(w.path) == str(a, "path")) { PostMessageW(w.w, WM_CLOSE, 0, 0); hit = true; } if (hit) left.push_back({pid, str(a, "name", "Programm")}); }
  background([left, done]() mutable {
    for (const double end = seconds() + 8; !left.empty() && seconds() < end;) { Sleep(150); left.erase(std::remove_if(left.begin(), left.end(), [](auto &x) { return windowsOf(x.first).empty(); }), left.end()); }
    json names = json::array(); for (auto &x : left) names.push_back(x.second); done(names);
  });
}
