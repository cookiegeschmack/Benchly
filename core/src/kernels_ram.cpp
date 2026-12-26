#include "job.h"
#include <algorithm>
#include <cstring>
#include <new>
#include <numeric>

namespace bl {
namespace {
constexpr size_t kChunk = 1 << 20;            // Fortschritt wird pro MiB gezählt
constexpr size_t kTotal = size_t(512) << 20;  // größer als jeder übliche CPU-Cache

struct Buffer {
  uint64_t *p = nullptr; size_t bytes = 0;
  bool alloc(size_t n) { p = static_cast<uint64_t *>(::operator new(n, std::align_val_t(16384), std::nothrow)); bytes = n; return p; }
  ~Buffer() { if (p) ::operator delete(p, std::align_val_t(16384)); }
};
std::atomic<uint64_t> gSink{0};   // verhindert, dass der Compiler Lesezugriffe wegoptimiert

struct Bandwidth : Kernel {
  int mode; Buffer a, b; std::atomic<int> bad{0};
  explicit Bandwidth(int m) : mode(m) {}
  double toValue(double u, double s) const override { return s > 0 ? u / s / 1e9 : 0; }
  std::string prepare(Context &) override {
    if (!a.alloc(kTotal) || (mode == BL_RAM_COPY && !b.alloc(kTotal))) return "Zu wenig freier Arbeitsspeicher für diesen Test.";
    for (size_t i = 0; i < kTotal / 8; i++) a.p[i] = i;
    if (b.p) std::memset(b.p, 1, kTotal);
    return {};
  }
  void work(Context &c, int t) override {
    size_t chunks = kTotal / kChunk, from = chunks * size_t(t) / size_t(c.threads), to = chunks * size_t(t + 1) / size_t(c.threads);
    uint64_t sink = 0, pattern = 0;
    const size_t n = kChunk / 8;
    while (!c.stop) {
      pattern++;
      for (size_t k = from; k < to && !c.stop; k++) {
        uint64_t *p = a.p + k * n;
        if (mode == BL_RAM_READ) {
          uint64_t s[16] = {};
          for (size_t i = 0; i < n; i += 16) for (size_t l = 0; l < 16; l++) s[l] += p[i + l];
          for (uint64_t v : s) sink += v;
          c.add(t, kChunk);
        } else if (mode == BL_RAM_WRITE) {
          for (size_t i = 0; i < n; i++) p[i] = pattern + i;
          if (p[n - 1] != pattern + n - 1) bad = 1;
          c.add(t, kChunk);
        } else {
          std::memcpy(b.p + k * n, p, kChunk);
          if (b.p[k * n + n / 2] != p[n / 2]) bad = 1;
          c.add(t, 2 * kChunk);               // Kopieren = lesen + schreiben
        }
      }
    }
    gSink += sink;
  }
  int verify() override { return mode == BL_RAM_READ ? 0 : bad ? -1 : 1; }
};

// Zeigerkette in zufälliger Reihenfolge: Jeder Zugriff hängt vom vorigen ab, Vorausladen hilft nicht.
struct Latency : Kernel {
  Buffer a;
  int maxThreads() const override { return 1; }
  double toValue(double u, double s) const override { return u > 0 ? s * 1e9 / u : 0; }
  std::string prepare(Context &) override {
    constexpr size_t bytes = size_t(256) << 20, stride = 128 / 8, n = bytes / 128;
    if (!a.alloc(bytes)) return "Zu wenig freier Arbeitsspeicher für diesen Test.";
    std::vector<uint32_t> order(n);
    std::iota(order.begin(), order.end(), 0u);
    Rng r(7);
    for (size_t i = n - 1; i > 0; i--) std::swap(order[i], order[r.next() % (i + 1)]);
    for (size_t i = 0; i < n; i++) a.p[size_t(order[i]) * stride] = uint64_t(order[(i + 1) % n]) * stride;
    return {};
  }
  void work(Context &c, int t) override {
    uint64_t i = 0;
    while (!c.stop) { for (int k = 0; k < 8192; k++) i = a.p[i]; c.add(t, 8192); }
    gSink += i;
  }
};
} // namespace
std::unique_ptr<Kernel> makeRamKernel(int test) {
  if (test == BL_RAM_LATENCY) return std::make_unique<Latency>();
  return std::make_unique<Bandwidth>(test);
}
} // namespace bl
