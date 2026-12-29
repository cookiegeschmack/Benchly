#include "Common.h"
#include <bcrypt.h>
#include <shlobj.h>
#include <fstream>

std::wstring wide(std::string_view s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0); std::wstring w(size_t(n), 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n); return w;
}
std::string utf8(std::wstring_view s) {
  if (s.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr); std::string r(size_t(n), 0);
  WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), r.data(), n, nullptr, nullptr); return r;
}
std::wstring lower(std::wstring s) { if (!s.empty()) CharLowerBuffW(s.data(), DWORD(s.size())); return s; }
bool startsWith(std::wstring_view s, std::wstring_view p) {
  return s.size() >= p.size() && CompareStringOrdinal(s.data(), int(p.size()), p.data(), int(p.size()), TRUE) == CSTR_EQUAL;
}
std::string errorText(DWORD code) {
  wchar_t *b = nullptr;
  DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code, 0, reinterpret_cast<wchar_t *>(&b), 0, nullptr);
  std::wstring s = n ? std::wstring(b, n) : L"Fehlercode " + std::to_wstring(code); if (b) LocalFree(b);
  while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L' ')) s.pop_back();
  return utf8(s);
}

// ───────── Dateien ─────────
std::optional<std::string> readFile(const fs::path &p, size_t limit) {
  std::error_code e; auto n = fs::file_size(p, e); if (e || n > limit) return std::nullopt;
  std::ifstream f(p, std::ios::binary); if (!f) return std::nullopt;
  std::string s(size_t(n), 0); f.read(s.data(), std::streamsize(n)); s.resize(size_t(f.gcount())); return s;
}
void writeFile(const fs::path &p, const std::string &data) {
  fs::path tmp = p; tmp += L".neu";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f.write(data.data(), std::streamsize(data.size())); f.flush();
    if (!f) { DWORD e = GetLastError(); f.close(); DeleteFileW(tmp.c_str()); throw std::runtime_error("Speichern fehlgeschlagen: " + errorText(e ? e : ERROR_WRITE_FAULT)); }
  }
  if (!MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DWORD e = GetLastError(); DeleteFileW(tmp.c_str()); throw std::runtime_error("Speichern fehlgeschlagen: " + errorText(e)); }
}

namespace {
struct Hasher {
  BCRYPT_HASH_HANDLE h = nullptr;
  Hasher() { BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &h, nullptr, 0, nullptr, 0, 0); }
  ~Hasher() { if (h) BCryptDestroyHash(h); }
  void add(const void *p, size_t n) { BCryptHashData(h, static_cast<PUCHAR>(const_cast<void *>(p)), ULONG(n), 0); }
  std::string hex() { uint8_t d[32] = {}; BCryptFinishHash(h, d, 32, 0); std::string s; char b[3]; for (uint8_t x : d) { snprintf(b, 3, "%02x", x); s += b; } return s; }
};
} // namespace
std::string sha256(const std::string &data) { Hasher h; h.add(data.data(), data.size()); return h.hex(); }
std::string sha256File(const fs::path &p) {
  std::ifstream f(p, std::ios::binary); if (!f) return {};
  Hasher h; std::vector<char> b(1 << 20);
  while (f) { f.read(b.data(), std::streamsize(b.size())); if (f.gcount() > 0) h.add(b.data(), size_t(f.gcount())); }
  return f.eof() ? h.hex() : std::string();
}

FileInfo fileInfo(const fs::path &exe) {
  FileInfo r; DWORD z = 0, n = GetFileVersionInfoSizeExW(FILE_VER_GET_NEUTRAL, exe.c_str(), &z); if (!n) return r;
  std::vector<uint8_t> b(n); if (!GetFileVersionInfoExW(FILE_VER_GET_NEUTRAL, exe.c_str(), 0, n, b.data())) return r;
  struct Lang { WORD lang, page; } *l = nullptr; UINT len = 0; std::vector<std::pair<WORD, WORD>> langs;
  if (VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void **>(&l), &len)) for (UINT i = 0; i < len / sizeof(Lang); i++) langs.push_back({l[i].lang, l[i].page});
  langs.push_back({0x0409, 1200}); langs.push_back({0x0409, 1252});
  auto get = [&](const wchar_t *key) {
    for (auto &[a, c] : langs) {
      wchar_t q[80]; swprintf_s(q, L"\\StringFileInfo\\%04x%04x\\%s", a, c, key); wchar_t *v = nullptr; UINT k = 0;
      if (VerQueryValueW(b.data(), q, reinterpret_cast<void **>(&v), &k) && k > 1) { std::wstring s(v); auto i = s.find_first_not_of(L" \t"), j = s.find_last_not_of(L" \t"); if (i != std::wstring::npos) return s.substr(i, j - i + 1); }
    }
    return std::wstring();
  };
  r.description = get(L"FileDescription"); r.product = get(L"ProductName"); r.version = get(L"ProductVersion"); return r;
}
fs::path exePath() { std::wstring b(32768, 0); b.resize(GetModuleFileNameW(nullptr, b.data(), DWORD(b.size()))); return b; }
fs::path knownFolder(const GUID &id) { wchar_t *p = nullptr; fs::path r; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) r = p; CoTaskMemFree(p); return r; }

std::string base64(const uint8_t *p, size_t n) {
  static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::string s; s.reserve((n + 2) / 3 * 4);
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = uint32_t(p[i]) << 16 | (i + 1 < n ? uint32_t(p[i + 1]) << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    s += t[v >> 18]; s += t[v >> 12 & 63]; s += i + 1 < n ? t[v >> 6 & 63] : '='; s += i + 2 < n ? t[v & 63] : '=';
  }
  return s;
}
std::string_view resource(int id) {
  HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA); if (!r) return {};
  return {static_cast<const char *>(LockResource(LoadResource(nullptr, r))), SizeofResource(nullptr, r)};
}

// ───────── Threads ─────────
namespace { HWND gMain = nullptr; std::mutex gLock; std::deque<std::function<void()>> gJobs; }
void initMain() {
  WNDCLASSW c{}; c.lpszClassName = L"BenchlyAuftraege"; c.hInstance = GetModuleHandleW(nullptr);
  c.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
    if (m != WM_APP) return DefWindowProcW(h, m, w, l);
    std::function<void()> f; { std::lock_guard<std::mutex> g(gLock); if (!gJobs.empty()) { f = std::move(gJobs.front()); gJobs.pop_front(); } }
    if (f) f(); return 0;
  };
  RegisterClassW(&c); HWND h = CreateWindowW(c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, c.hInstance, nullptr);
  size_t waiting; { std::lock_guard<std::mutex> g(gLock); gMain = h; waiting = gJobs.size(); }
  while (waiting--) PostMessageW(h, WM_APP, 0, 0);
}
void onMain(std::function<void()> f) { std::lock_guard<std::mutex> g(gLock); gJobs.push_back(std::move(f)); if (gMain) PostMessageW(gMain, WM_APP, 0, 0); }
void background(std::function<void()> f) { std::thread([f = std::move(f)] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); f(); CoUninitialize(); }).detach(); }
SerialQueue::SerialQueue() {
  background([this] {
    while (true) { std::function<void()> f; { std::unique_lock<std::mutex> l(m); cv.wait(l, [this] { return !jobs.empty(); }); f = std::move(jobs.front()); jobs.pop_front(); } f(); }
  });
}
void SerialQueue::run(std::function<void()> f) { { std::lock_guard<std::mutex> l(m); jobs.push_back(std::move(f)); } cv.notify_one(); }
