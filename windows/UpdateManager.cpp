// Updates: neuestes GitHub-Release prüfen, Benchly.exe laden, Prüfsumme vergleichen, austauschen, genau einmal neu starten.
// Entspricht macos/UpdateManager.swift. Eine laufende exe darf Windows nicht überschreiben, aber umbenennen. Darauf beruht der Austausch.
#include "Benchly.h"
#include <shellapi.h>
#include <shlobj.h>
#include <winhttp.h>
#include <algorithm>
#include <fstream>

namespace {
const char *kRepo = "cookiegeschmack/Benchly"; constexpr const wchar_t *kAsset = L"Benchly.exe";
std::string releasePage() { return std::string("https://github.com/") + kRepo + "/releases/latest"; }
std::string plain(std::string v) { while (!v.empty() && (v[0] == 'v' || v[0] == 'V' || v[0] == ' ')) v.erase(0, 1); return v; }
struct Http { HINTERNET h = nullptr; ~Http() { if (h) WinHttpCloseHandle(h); } explicit operator bool() const { return h != nullptr; } };
using Sink = std::function<bool(const char *, size_t, uint64_t)>;      // Daten, Länge, Gesamtgröße (0 = unbekannt)
/// GET. Rückgabe: HTTP-Status oder 0 ohne Verbindung. Von https wird nie auf http weitergeleitet.
int get(const std::string &url, const std::string &version, const Sink &sink, std::string &error) {
  URL_COMPONENTS u{}; u.dwStructSize = sizeof u; wchar_t host[256], path[4096]; u.lpszHostName = host; u.dwHostNameLength = 256; u.lpszUrlPath = path; u.dwUrlPathLength = 4096; const std::wstring w = wide(url);
  auto fail = [&] { const DWORD c = GetLastError(); wchar_t b[512] = L""; FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_IGNORE_INSERTS, GetModuleHandleW(L"winhttp.dll"), c, 0, b, 512, nullptr); error = *b ? utf8(b) : errorText(c); while (!error.empty() && (error.back() == '\n' || error.back() == '\r')) error.pop_back(); return 0; };
  if (!WinHttpCrackUrl(w.c_str(), 0, 0, &u)) return fail(); const bool tls = u.nScheme == INTERNET_SCHEME_HTTPS; Http s, c, r;
  if (!(s.h = WinHttpOpen(wide("Benchly-Updater/" + version).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0))) return fail(); WinHttpSetTimeouts(s.h, 10000, 10000, 10000, 30000);
  if (!(c.h = WinHttpConnect(s.h, host, u.nPort, 0)) || !(r.h = WinHttpOpenRequest(c.h, L"GET", path, nullptr, nullptr, nullptr, tls ? WINHTTP_FLAG_SECURE : 0))) return fail();
  if (!WinHttpSendRequest(r.h, L"Accept: application/vnd.github+json, application/octet-stream\r\nCache-Control: no-cache\r\n", DWORD(-1), nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r.h, nullptr)) return fail();
  DWORD status = 0, n = sizeof status; WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &n, nullptr); wchar_t len[32] = L""; n = sizeof len; WinHttpQueryHeaders(r.h, WINHTTP_QUERY_CONTENT_LENGTH, nullptr, len, &n, nullptr); const uint64_t total = _wcstoui64(len, nullptr, 10);
  if (status != 200) return int(status); std::vector<char> b(1 << 16); uint64_t got = 0;
  while (true) { if (!WinHttpReadData(r.h, b.data(), DWORD(b.size()), &n)) return fail(); if (!n) break; got += n; if (!sink(b.data(), n, total)) { error = "Speichern fehlgeschlagen."; return 0; } }
  if (total && got != total) { error = "Die Verbindung ist abgebrochen."; return 0; } return 200;
}
bool allowed(const std::string &url, const std::string &feed) { return url.rfind(std::string("https://github.com/") + kRepo + "/releases/download/", 0) == 0 || (!feed.empty() && url.rfind(feed.substr(0, feed.find('/', 8)) + "/", 0) == 0); }
fs::path downloaded() { return knownFolder(FOLDERID_Downloads) / kAsset; }
fs::path side(const wchar_t *what) { return exePath().parent_path() / (std::wstring(L".Benchly-") + what + L"-" + std::to_wstring(GetCurrentProcessId()) + L".exe"); }
} // namespace

int compareVersions(const std::string &a, const std::string &b) {
  auto parts = [](const std::string &v) { std::vector<int> r; const std::string s = plain(v); for (size_t i = 0; i <= s.size();) { size_t e = s.find_first_of(".-", i); r.push_back(atoi(s.substr(i, e - i).c_str())); if (e == std::string::npos || s[e] == '-') break; i = e + 1; } return r; };
  auto x = parts(a), y = parts(b); x.resize(std::max(x.size(), y.size())); y.resize(x.size()); return x == y ? 0 : x > y ? 1 : -1;
}

UpdateManager::UpdateManager(fs::path d, std::string v, bool prototype) : dir(std::move(d)), version(std::move(v)) {
  wchar_t b[1024]; if (prototype && GetEnvironmentVariableW(L"BENCHLY_UPDATE_FEED", b, 1024)) feed = utf8(b);      // abweichende Quelle, nur für Tests mit Prototypen
}

void UpdateManager::handle(const std::string &name, const json &body) {
  if (name == "nativeCheckUpdate") { const bool manual = flag(body, "manual"); const std::string sim = str(body, "simulatedCurrentVersion"); background([=] { check(manual, sim); }); }
  else if (name == "nativePerformUpdate") background([this] { download(); });
  else if (name == "nativeInstallLocalDMG") chooseLocal(flag(body, "useDownloads"));
  else if (name == "nativeOpenURL" && body.is_string()) { const std::wstring u = wide(body.get<std::string>()); if (startsWith(u, L"https://")) ShellExecuteW(window, L"open", u.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
}

// ───────── 1) Prüfen ─────────
void UpdateManager::check(bool manual, const std::string &simulated) {
  std::error_code e; const std::string local = simulated.empty() ? version : simulated; std::string text, error; const std::string from = feed.empty() ? std::string("https://api.github.com/repos/") + kRepo + "/releases/latest" : feed;
  int status = get(from, version, [&](const char *p, size_t n, uint64_t) { text.append(p, n); return text.size() < 8'000'000; }, error); const json j = json::parse(text, nullptr, false), *exe = nullptr;
  if (status == 200 && j.is_object() && j.contains("assets")) for (auto &a : j["assets"]) if (lower(wide(str(a, "name"))) == lower(kAsset)) exe = &a;
  const std::string tag = str(j, "tag_name"); json r = {{"manual", manual}, {"currentVersion", local}, {"hasDownloadsDMG", fs::exists(downloaded(), e)}, {"downloadsDMGPath", utf8(downloaded())}};
  if (status != 200 || tag.empty() || !exe) {      // Release ohne Benchly.exe: Für Windows ist noch nichts erschienen
    if (status == 200) status = 404; r.update({{"ok", false}, {"statusCode", status}, {"authRequired", false}, {"releasePageUrl", releasePage()}}); send("onCheckResult", r); return;
  }
  { std::lock_guard<std::mutex> l(m); url = str(*exe, "browser_download_url"); const std::string d = str(*exe, "digest"); digest = d.rfind("sha256:", 0) == 0 ? utf8(lower(wide(d.substr(7)))) : ""; }
  r.update({{"ok", true}, {"updateAvailable", compareVersions(tag, local) > 0}, {"latestVersion", plain(tag)}, {"tagName", tag}, {"releaseName", str(j, "name", tag)}, {"releaseNotes", str(j, "body")}, {"htmlUrl", str(j, "html_url", releasePage())}, {"assetApiUrl", ""}, {"assetBrowserUrl", str(*exe, "browser_download_url")}});
  send("onCheckResult", r);
}

// ───────── 2) Laden ─────────
/// Adresse und Prüfsumme stammen aus der eigenen Abfrage, nie aus der Oberfläche
void UpdateManager::download() {
  if (working.exchange(true)) return; std::string from, want, error; { std::lock_guard<std::mutex> l(m); from = url; want = digest; } auto stop = [&](const std::string &t) { working = false; progress("error", 0, t); };
  if (!allowed(from, feed)) return stop("Die Update-Adresse ist ungültig. Bitte lade Benchly direkt von GitHub.");
  if (want.size() != 64) return stop("GitHub liefert zu dieser Datei keine Prüfsumme. Bitte lade Benchly direkt von GitHub.");
  wchar_t t[MAX_PATH + 1] = L""; GetTempPathW(MAX_PATH + 1, t); const fs::path file = fs::path(t) / (L"Benchly-Update-" + std::to_wstring(GetCurrentProcessId()) + L".exe"); std::error_code e; int status; double shown = 0; uint64_t got = 0;
  progress("downloading", 5, "Verbinde mit GitHub und starte den Download…");
  {
    std::ofstream f(file, std::ios::binary | std::ios::trunc);
    status = get(from, version, [&](const char *p, size_t n, uint64_t total) {
      f.write(p, std::streamsize(n)); got += n; if (seconds() - shown > .1) { shown = seconds(); char b[96]; snprintf(b, sizeof b, "Lade Benchly.exe herunter (%.1f / %.1f MB)…", double(got) / 1048576, double(total) / 1048576); progress("downloading", total ? std::clamp(int(double(got) / double(total) * 82), 5, 82) : 45, b); }
      return bool(f);
    }, error);
    f.close(); if (status == 200 && !f) { status = 0; error = "Speichern fehlgeschlagen."; }
  }
  if (status != 200) { fs::remove(file, e); return stop("Automatischer Download nicht möglich (" + (error.empty() ? "HTTP " + std::to_string(status) : error) + "). Nutze „Direkt herunterladen“ und danach „Heruntergeladene Datei installieren“."); }
  if (sha256File(file) != want) { fs::remove(file, e); return stop("Die heruntergeladene Datei ist beschädigt (Prüfsumme stimmt nicht). Bitte erneut versuchen."); }
  install(file, true);
}

void UpdateManager::chooseLocal(bool useDownloads) {
  std::error_code e; fs::path file; if (useDownloads && fs::exists(downloaded(), e)) file = downloaded();
  else {
    ComPtr<IFileOpenDialog> d; ComPtr<IShellItem> item, start; wchar_t *p = nullptr; const COMDLG_FILTERSPEC spec[] = {{L"Benchly für Windows", L"*.exe"}}; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return;
    d->SetTitle(L"Heruntergeladene Benchly.exe zum Aktualisieren wählen"); d->SetFileTypes(1, spec); d->SetOkButtonLabel(L"Installieren und neu starten"); if (SUCCEEDED(SHCreateItemFromParsingName(downloaded().parent_path().c_str(), nullptr, IID_PPV_ARGS(&start)))) d->SetDefaultFolder(start.Get());
    if (FAILED(d->Show(window)) || FAILED(d->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) return; file = p; CoTaskMemFree(p);
  }
  if (!working.exchange(true)) background([this, file] { install(file, false); });
}

// ───────── 3) Austauschen ─────────
void UpdateManager::install(const fs::path &source, bool remove) {
  std::error_code e; const fs::path dest = exePath(), fresh = side(L"neu"), old = side(L"alt"); const FileInfo info = fileInfo(source); const std::string next = utf8(info.version);
  auto stop = [&](const std::string &t) { DeleteFileW(fresh.c_str()); if (remove) fs::remove(source, e); working = false; progress("error", 0, t); };
  DWORD type = 0; if (!GetBinaryTypeW(source.c_str(), &type) || type != SCS_64BIT_BINARY || info.product != L"Benchly" || next.empty()) return stop("Die gewählte Datei ist keine gültige Benchly.exe.");
  if (fs::equivalent(source, dest, e)) return stop("Das ist die Kopie, die gerade läuft. Bitte wähle die neu heruntergeladene Datei.");
  progress("installing", 90, "Setze die neue Version ein und starte neu…");
  // Erst daneben kopieren und vergleichen. Scheitert das, läuft die alte Version unverändert weiter.
  if (!CopyFileW(source.c_str(), fresh.c_str(), FALSE)) { const std::string why = errorText(GetLastError()); return stop("Im Ordner von Benchly fehlen die Schreibrechte oder der Platz: " + why + " Verschiebe Benchly in einen eigenen Ordner, zum Beispiel nach „Dokumente“."); }
  if (sha256File(fresh) != sha256File(source)) return stop("Die neue Version konnte nicht vollständig kopiert werden.");
  if (!MoveFileExW(dest.c_str(), old.c_str(), 0)) return stop("Windows hat das Ersetzen der alten Version blockiert: " + errorText(GetLastError()));
  auto back = [&] { MoveFileExW(dest.c_str(), fresh.c_str(), MOVEFILE_REPLACE_EXISTING); MoveFileExW(old.c_str(), dest.c_str(), 0); };
  if (!MoveFileExW(fresh.c_str(), dest.c_str(), MOVEFILE_WRITE_THROUGH)) { const std::string why = errorText(GetLastError()); back(); return stop("Die neue Version konnte nicht eingesetzt werden: " + why); }
  try { writeFile(dir / L"update-status.json", dump({{"expected", next}, {"from", version}})); } catch (const std::exception &) {}      // ohne Datei fehlt nur die Erfolgsmeldung
  std::wstring cmd = L"\"" + dest.wstring() + L"\" --nach-update " + std::to_wstring(GetCurrentProcessId()); STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
  if (!CreateProcessW(dest.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dest.parent_path().c_str(), &si, &pi)) { const std::string why = errorText(GetLastError()); fs::remove(dir / L"update-status.json", e); back(); return stop("Die neue Version startet nicht: " + why + " Die bisherige Version bleibt erhalten."); }
  AllowSetForegroundWindow(pi.dwProcessId); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); if (remove) fs::remove(source, e); quit();
}

// ───────── 4) Beim Start: Ergebnis melden und aufräumen ─────────
void UpdateManager::launchChecks() {
  const fs::path file = dir / L"update-status.json"; std::error_code e; if (auto s = readFile(file, 100'000)) {
    fs::remove(file, e); const std::string want = str(json::parse(*s, nullptr, false), "expected"); if (!want.empty() && compareVersions(version, want) >= 0) send("toast", "Update auf v" + version + " installiert ✓");
  }
  background([] {      // die alte exe lässt sich erst löschen, wenn ihr Prozess ganz beendet ist
    for (int i = 0; i < 20; i++) {
      bool left = false; std::error_code x; for (fs::directory_iterator f(exePath().parent_path(), x), end; !x && f != end; f.increment(x)) { const std::wstring n = f->path().filename(); if ((startsWith(n, L".Benchly-alt-") || startsWith(n, L".Benchly-neu-")) && lower(f->path().extension()) == L".exe" && !DeleteFileW(f->path().c_str())) left = true; }
      if (!left) return; Sleep(500);
    }
  });
}
