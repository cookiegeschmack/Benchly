#pragma once
#include "benchly_core.h"
#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace bl {
using Clock = std::chrono::steady_clock;
inline double secs(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double>(b - a).count(); }

// Eigene Cache-Zeile pro Thread, damit sich die Zähler nicht gegenseitig ausbremsen
struct alignas(128) Counter { std::atomic<uint64_t> units{0}; };

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed * 2654435761u + 0x9E3779B9u) { if (!s) s = 1; }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float unit() { return (next() >> 8) * (1.0f / 16777216.0f); }
};

struct Context {
  bl_config cfg{};
  std::string file;
  int threads = 1;
  std::vector<Counter> counters;
  std::atomic<bool> stop{false};        // Arbeiter sollen aufhören
  std::atomic<bool> finished{false};    // Test ist von sich aus fertig (Disk: Datei vollständig)
  std::atomic<double> ownProgress{-1};  // Fortschritt nach Datenmenge statt nach Zeit
  std::atomic<uint64_t> bytesRead{0}, bytesWritten{0};
  void add(int t, uint64_t n) { counters[size_t(t)].units.fetch_add(n, std::memory_order_relaxed); }
  uint64_t total() const { uint64_t s = 0; for (auto &c : counters) s += c.units.load(std::memory_order_relaxed); return s; }
};

struct Kernel {
  virtual ~Kernel() = default;
  virtual std::string prepare(Context &) { return {}; }   // Rückgabe: Fehlertext oder leer
  virtual void work(Context &, int thread) = 0;           // läuft, bis ctx.stop gesetzt ist
  virtual std::string finish(Context &) { return {}; }
  virtual int verify() { return 0; }
  virtual bool frame(uint8_t *, int, int) { return false; }
  virtual double warmup() const { return 0.4; }
  virtual int maxThreads() const { return 1 << 16; }
  // Einheiten pro Sekunde → Messwert
  virtual double toValue(double units, double seconds) const { return seconds > 0 ? units / seconds / 1e6 : 0; }
};

std::unique_ptr<Kernel> makeCpuKernel(int test);
std::unique_ptr<Kernel> makeRamKernel(int test);
std::unique_ptr<Kernel> makeDiskKernel(int test);
} // namespace bl
