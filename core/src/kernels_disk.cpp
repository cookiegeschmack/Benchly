// Laufwerkstests. Der Dateicache des Systems wird umgangen, damit wirklich das Laufwerk gemessen wird.
#include "job.h"
#include <algorithm>
#include <cstring>
#include <new>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace bl {
namespace {
constexpr size_t kBig = size_t(4) << 20, kSmall = 4096;

struct File {
#if defined(_WIN32)
  HANDLE h = INVALID_HANDLE_VALUE;
  bool open(const std::string &path, bool write, bool create) {
    int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0); std::wstring w(size_t(n), 0);
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    h = CreateFileW(w.c_str(), GENERIC_READ | (write ? GENERIC_WRITE : 0), FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                    create ? CREATE_ALWAYS : OPEN_EXISTING, FILE_FLAG_NO_BUFFERING, nullptr);      // wie auf dem Mac: am Dateicache vorbei, erst sync() leert den Cache im Laufwerk
    return h != INVALID_HANDLE_VALUE;
  }
  int64_t io(void *b, size_t n, uint64_t off, bool write) {
    OVERLAPPED o{}; o.Offset = DWORD(off); o.OffsetHigh = DWORD(off >> 32); DWORD d = 0;
    BOOL ok = write ? WriteFile(h, b, DWORD(n), &d, &o) : ReadFile(h, b, DWORD(n), &d, &o); return ok ? int64_t(d) : -1;
  }
  bool sync() { return FlushFileBuffers(h); }
  uint64_t size() { LARGE_INTEGER s; return GetFileSizeEx(h, &s) ? uint64_t(s.QuadPart) : 0; }
  ~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
  static std::string why() { return "Fehlercode " + std::to_string(GetLastError()); }
#else
  int fd = -1;
  bool open(const std::string &path, bool write, bool create) {
    fd = ::open(path.c_str(), (write ? O_RDWR : O_RDONLY) | (create ? O_CREAT | O_TRUNC : 0), 0600);
#if defined(__APPLE__)
    if (fd >= 0) { fcntl(fd, F_NOCACHE, 1); fcntl(fd, F_RDAHEAD, 0); }
#endif
    return fd >= 0;
  }
  int64_t io(void *b, size_t n, uint64_t off, bool write) { return write ? ::pwrite(fd, b, n, off_t(off)) : ::pread(fd, b, n, off_t(off)); }
  bool sync() {
#if defined(__APPLE__)
    if (fcntl(fd, F_FULLFSYNC) == 0) return true;   // bis auf den Datenträger, nicht nur in dessen Cache
#endif
    return ::fsync(fd) == 0;
  }
  uint64_t size() { struct stat s; return fstat(fd, &s) == 0 ? uint64_t(s.st_size) : 0; }
  ~File() { if (fd >= 0) ::close(fd); }
  static std::string why() { return std::strerror(errno); }
#endif
};
struct Aligned { uint8_t *p; explicit Aligned(size_t n) : p(static_cast<uint8_t *>(::operator new(n, std::align_val_t(16384)))) {} ~Aligned() { ::operator delete(p, std::align_val_t(16384)); } };

struct Disk : Kernel {
  int mode; File f; uint64_t size = 0; std::atomic<uint64_t> cursor{0}; std::atomic<bool> failed{false}; std::string err;
  explicit Disk(int m) : mode(m) {}
  bool writes() const { return mode == BL_DISK_SEQ_WRITE || mode == BL_DISK_RND_WRITE; }
  bool random() const { return mode == BL_DISK_RND_WRITE || mode == BL_DISK_RND_READ; }
  double warmup() const override { return 0; }
  int maxThreads() const override { return random() ? 4 : 1; }
  double toValue(double u, double s) const override { return s > 0 ? (random() ? u / s : u / s / 1e6) : 0; }
  std::string prepare(Context &c) override {
    if (c.file.empty()) return "Kein Ziel für den Laufwerkstest angegeben.";
    bool create = mode == BL_DISK_SEQ_WRITE;
    if (!f.open(c.file, writes(), create)) return "Testdatei konnte nicht geöffnet werden: " + File::why();
    size = create ? std::max<uint64_t>(kBig, c.cfg.file_bytes / kBig * kBig) : f.size();
    if (size < kBig) return "Die Testdatei fehlt oder ist zu klein.";
    return {};
  }
  void fail(Context &c, const char *what) { if (!failed.exchange(true)) err = std::string(what) + File::why(); c.finished = true; }
  void work(Context &c, int t) override {
    const size_t block = random() ? kSmall : kBig; Aligned buf(kBig); Rng r(uint32_t(t) + 900);
    auto *w = reinterpret_cast<uint32_t *>(buf.p); for (size_t i = 0; i < kBig / 4; i++) w[i] = r.next();   // nicht komprimierbar
    const uint64_t rndLimit = uint64_t(64) << 20;     // höchstens 64 MB Zufalls-Schreiben, schont USB-Sticks
    while (!c.stop) {
      uint64_t off;
      if (random()) {
        if (writes()) { uint64_t n = cursor.fetch_add(block); if (n >= rndLimit) { c.finished = true; break; } c.ownProgress = double(n) / double(rndLimit); }
        off = ((uint64_t(r.next()) << 16 ^ r.next()) % (size / block)) * block;
      } else {
        off = cursor.fetch_add(block);
        if (writes()) { if (off >= size) { c.finished = true; break; } c.ownProgress = double(off) / double(size); }
        else off %= size / block * block;
      }
      if (writes()) w[0] = uint32_t(off / block);
      int64_t n = f.io(buf.p, block, off, writes());
      if (n != int64_t(block)) { fail(c, writes() ? "Schreibfehler: " : "Lesefehler: "); break; }
      (writes() ? c.bytesWritten : c.bytesRead).fetch_add(block, std::memory_order_relaxed);
      c.add(t, random() ? 1 : block);
    }
    if (writes() && t == 0 && !failed) f.sync();
  }
  std::string finish(Context &) override { return failed ? err : std::string(); }
};
} // namespace
std::unique_ptr<Kernel> makeDiskKernel(int test) { return std::make_unique<Disk>(test); }
} // namespace bl
