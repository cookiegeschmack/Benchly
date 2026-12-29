// Kopiert Benchly auf ein externes Laufwerk: <Laufwerk>\Benchly\Benchly.exe plus Datenordner daneben.
#include "Benchly.h"

json PortableInstaller::install(const std::string &volume) {
  auto no = [](std::string m) { return json{{"ok", false}, {"message", std::move(m)}}; };
  const fs::path root = Drives::resolve(volume); json v; for (auto &d : Drives::all()) if (str(d, "path") == utf8(root)) v = d;
  if (!flag(v, "external")) return no("Das Laufwerk ist nicht mehr angeschlossen.");
  if (flag(v, "readOnly")) return no("Das Laufwerk ist schreibgeschützt.");
  std::error_code e; const fs::path src = exePath(), folder = root / L"Benchly", dest = folder / src.filename(); const std::wstring pid = std::to_wstring(GetCurrentProcessId()); const fs::path tmp = folder / (L".neu-" + pid + L".exe"), old = folder / (L".alt-" + pid + L".exe");
  if (fs::equivalent(src, dest, e)) return no("Benchly läuft bereits von diesem Laufwerk.");
  if (num(v, "free") < double(fs::file_size(src, e)) + 20e6) return no("Auf dem Laufwerk ist zu wenig Platz.");
  auto failed = [&](DWORD code) { DeleteFileW(tmp.c_str()); return no("Kopieren fehlgeschlagen: " + errorText(code)); };
  fs::create_directories(folder / Storage::folderName / L"Ergebnisse", e); if (e) return failed(DWORD(e.value()));
  // Nur den Inhalt kopieren: Ein „aus dem Internet“-Vermerk würde auf dem nächsten Rechner bei jedem Start nachfragen
  try { auto data = readFile(src); if (!data) return failed(GetLastError()); writeFile(tmp, *data); } catch (const std::exception &x) { DeleteFileW(tmp.c_str()); return no(x.what()); }
  if (sha256File(tmp) != sha256File(src)) { DeleteFileW(tmp.c_str()); return no("Die Kopie ist beschädigt. Prüfe das Laufwerk: Rechtsklick im Explorer → Eigenschaften → Tools → Prüfen."); }
  const bool had = fs::exists(dest, e); if (had && !MoveFileExW(dest.c_str(), old.c_str(), 0)) return failed(GetLastError());
  if (!MoveFileExW(tmp.c_str(), dest.c_str(), MOVEFILE_WRITE_THROUGH)) { const DWORD c = GetLastError(); if (had) MoveFileExW(old.c_str(), dest.c_str(), 0); return failed(c); }
  DeleteFileW(old.c_str()); return {{"ok", true}, {"path", utf8(dest)}, {"message", "Benchly liegt jetzt auf „" + str(v, "name") + "“ im Ordner „Benchly“."}};
}
