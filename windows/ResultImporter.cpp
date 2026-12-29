// Findet Benchly-Ergebnisse auf angeschlossenen Laufwerken oder in einem gewählten Ordner. Liest nur, ändert dort nie etwas.
#include "Benchly.h"
#include <shlobj.h>
#include <algorithm>

namespace {
/// 2025-03-01_14-05-09.json, optional mit laufender Nummer
bool isResult(const std::wstring &n) {
  static const std::wstring shape = L"dddd-dd-dd_dd-dd-dd"; if (n.size() < shape.size() + 5 || lower(n.substr(n.size() - 5)) != L".json") return false;
  auto digit = [](wchar_t c) { return c >= L'0' && c <= L'9'; }; for (size_t i = 0; i < shape.size(); i++) if (shape[i] == L'd' ? !digit(n[i]) : n[i] != shape[i]) return false;
  const std::wstring rest = n.substr(shape.size(), n.size() - 5 - shape.size()); return rest.empty() || (rest[0] == L'-' && rest.size() >= 2 && rest.size() <= 4 && std::all_of(rest.begin() + 1, rest.end(), digit));
}
/// Alle Ergebnisse unterhalb von `root`. Andere Dateien werden nicht geöffnet.
json read(const fs::path &root, const std::string &name, const fs::path &own, bool everywhere) {
  json results = json::array(); int broken = 0; bool found = false; const fs::path data = Storage::folderName; std::vector<fs::path> places = {root / L"Benchly" / data / L"Ergebnisse", root / data / L"Ergebnisse"}; if (everywhere) { places.push_back(root / L"Ergebnisse"); places.push_back(root); }
  for (auto &dir : places) {
    std::error_code e; if (!fs::is_directory(dir, e) || fs::equivalent(dir, own, e)) continue; std::vector<fs::path> files;
    for (fs::directory_iterator i(dir, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) if (isResult(i->path().filename())) files.push_back(i->path());
    std::sort(files.begin(), files.end()); if (files.size() > 3000) files.resize(3000);
    for (auto &f : files) {
      found = true; json o; if (fs::is_regular_file(f, e)) if (auto s = readFile(f, 2'000'000)) o = json::parse(*s, nullptr, false);
      if (o.is_object()) results.push_back(std::move(o)); else broken++;
    }
  }
  return found ? json{{"name", name}, {"results", results}, {"broken", broken}} : json();
}
} // namespace

/// Externe Laufwerke durchsuchen. `denied`: Laufwerke, die sich nicht lesen lassen.
json ResultImporter::scan(const fs::path &own) {
  json sources = json::array(), denied = json::array();
  for (auto &v : Drives::all()) {
    if (!flag(v, "external")) continue; const fs::path root = wide(str(v, "path")); const std::string name = str(v, "name"); std::error_code e; fs::directory_iterator probe(root, e); if (e) { denied.push_back(name); continue; }
    if (json s = read(root, name, own, false); !s.is_null()) sources.push_back(std::move(s));
  }
  return {{"sources", sources}, {"denied", denied}};
}

void ResultImporter::choose(HWND window, const fs::path &own, Reply done) {
  ComPtr<IFileOpenDialog> d; ComPtr<IShellItem> item; wchar_t *p = nullptr; FILEOPENDIALOGOPTIONS o = 0;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return done({{"cancelled", true}});
  d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST); d->SetTitle(L"USB-Stick oder Ordner „Benchly“ mit den Ergebnissen wählen"); d->SetOkButtonLabel(L"Auswählen");
  if (FAILED(d->Show(window)) || FAILED(d->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) return done({{"cancelled", true}});
  const fs::path path = p; CoTaskMemFree(p); std::string name = utf8(path); if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &p))) { name = utf8(p); CoTaskMemFree(p); }
  background([=] { json s = read(path, name, own, true); done({{"sources", s.is_null() ? json::array() : json::array({s})}, {"denied", json::array()}}); });
}
