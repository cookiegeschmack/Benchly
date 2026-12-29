// Gemeinsame Helfer der Windows-Hülle: Text, JSON, Dateien, Hintergrundarbeit.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <knownfolders.h>
#include <wrl/client.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <nlohmann/json.hpp>

using json = nlohmann::json;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
using Reply = std::function<void(json)>;

// ───────── Text ─────────
std::wstring wide(std::string_view s);
std::string utf8(std::wstring_view s);
std::wstring lower(std::wstring s);
inline std::string utf8(const std::wstring &s) { return utf8(std::wstring_view(s)); }
inline std::string utf8(const wchar_t *s) { return utf8(std::wstring_view(s)); }
inline std::string utf8(const fs::path &p) { return utf8(p.native()); }
bool startsWith(std::wstring_view s, std::wstring_view prefix);      // ohne Groß-/Kleinschreibung
std::string errorText(DWORD code);                                  // Windows-Fehlermeldung in der Systemsprache
/// JSON als Text. Ungültige Zeichen (z. B. aus Dateinamen) werden ersetzt statt einen Fehler auszulösen.
inline std::string dump(const json &j, int indent = -1) { return j.dump(indent, ' ', false, json::error_handler_t::replace); }

// Werte aus Anfragen der Oberfläche: falscher Typ oder fehlend → Vorgabe
inline std::string str(const json &a, const char *k, std::string d = "") { auto i = a.is_object() ? a.find(k) : a.end(); return i != a.end() && i->is_string() ? i->get<std::string>() : d; }
inline double num(const json &a, const char *k, double d = 0) { auto i = a.is_object() ? a.find(k) : a.end(); return i != a.end() && i->is_number() ? i->get<double>() : d; }
inline bool flag(const json &a, const char *k, bool d = false) { auto i = a.is_object() ? a.find(k) : a.end(); return i != a.end() && i->is_boolean() ? i->get<bool>() : d; }

// ───────── Dateien ─────────
std::optional<std::string> readFile(const fs::path &p, size_t limit = size_t(64) << 20);
void writeFile(const fs::path &p, const std::string &data);          // erst daneben schreiben, dann tauschen; wirft bei Fehlern
std::string sha256(const std::string &data);
std::string sha256File(const fs::path &p);                           // leer = nicht lesbar
struct FileInfo { std::wstring description, product, version; };
FileInfo fileInfo(const fs::path &exe);
fs::path exePath();
fs::path knownFolder(const GUID &id);
std::string base64(const uint8_t *p, size_t n);
std::string_view resource(int id);                                   // eingebettete Datei

// ───────── Threads ─────────
void onMain(std::function<void()> f);                                // im Fenster-Thread ausführen
void initMain();                                                     // einmal im Fenster-Thread aufrufen
void background(std::function<void()> f);                            // eigener Thread mit COM
/// Arbeitet Aufträge nacheinander in einem eigenen Thread ab
class SerialQueue {
public:
  SerialQueue();
  void run(std::function<void()> f);
private:
  std::mutex m; std::condition_variable cv; std::deque<std::function<void()>> jobs;
};
struct Handle {
  HANDLE h = nullptr;
  explicit Handle(HANDLE x = nullptr) : h(x == INVALID_HANDLE_VALUE ? nullptr : x) {}
  Handle(Handle &&o) noexcept : h(o.h) { o.h = nullptr; }
  Handle(const Handle &) = delete; Handle &operator=(const Handle &) = delete;
  ~Handle() { if (h) CloseHandle(h); }
  explicit operator bool() const { return h != nullptr; }
};
inline double seconds() { static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return double(q.QuadPart); }(); LARGE_INTEGER c; QueryPerformanceCounter(&c); return double(c.QuadPart) / f; }
