// Speicherort der Daten. Vom USB-Stick gestartet bleibt alles im Ordner „Benchly-Daten“ neben der exe.
#include "Benchly.h"
#include <shlobj.h>
#include <algorithm>

static bool writable(const fs::path &dir) {
  const fs::path p = dir / (L".benchly-" + std::to_wstring(GetCurrentProcessId()));
  return bool(Handle(CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr)));
}

Storage::Storage() {
  const fs::path parent = exePath().parent_path(), beside = parent / folderName; std::error_code e;
  portable = (Drives::external(Drives::rootOf(parent)) || fs::is_directory(beside, e)) && writable(parent);
  dir = portable ? beside : knownFolder(FOLDERID_LocalAppData) / L"Benchly";
  fs::create_directories(results(), e);
}

json Storage::settings() const {
  auto s = readFile(dir / L"einstellungen.json"); auto j = s ? json::parse(*s, nullptr, false) : json(); return j.is_object() ? j : json::object();
}
void Storage::saveSettings(const json &o) {
  const std::string s = dump(o); const fs::path p = dir / L"einstellungen.json";
  if (readFile(p) != s) write(p, s);      // schont den Stick: nur bei Änderungen schreiben
}

fs::path Storage::file(const std::string &id) const {
  if (id.empty() || id.size() > 80 || !std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_'; })) throw std::runtime_error("Ungültiger Name");
  return results() / wide(id + ".json");
}
void Storage::saveResult(const std::string &id, const json &o) { write(file(id), dump(o, 2)); }
void Storage::deleteResult(const std::string &id) { std::error_code e; if (!fs::remove(file(id), e) && e) throw std::runtime_error("Löschen fehlgeschlagen: " + errorText(DWORD(e.value()))); }
json Storage::listResults() const {
  std::vector<fs::path> files; std::error_code e;
  for (auto &f : fs::directory_iterator(results(), e)) if (lower(f.path().extension()) == L".json" && f.path().filename().wstring()[0] != L'.') files.push_back(f.path());
  std::sort(files.rbegin(), files.rend()); json out = json::array();
  for (auto &f : files) if (auto s = readFile(f)) { auto j = json::parse(*s, nullptr, false); if (j.is_object()) out.push_back(std::move(j)); }
  return out;
}
