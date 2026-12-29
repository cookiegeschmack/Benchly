#include "job.h"
#include <algorithm>
#include <cstring>
#include <deque>
#if defined(__APPLE__)
#include <pthread/qos.h>
#elif defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#endif

using namespace bl;

static const char *kIds[] = {"cpu_raytrace", "cpu_vectors", "cpu_physics", "cpu_hash", "cpu_compress", "ram_read", "ram_write",
                             "ram_copy", "ram_latency", "disk_seq_write", "disk_seq_read", "disk_rnd_write", "disk_rnd_read", "disk_copy"};
static const char *kUnits[] = {"Mrays/s", "MVec/s", "MWW/s", "MB/s", "MB/s", "GB/s", "GB/s", "GB/s", "ns", "MB/s", "MB/s", "IOPS", "IOPS", "MB/s"};

struct bl_job {
  Context ctx;
  std::unique_ptr<Kernel> kernel;
  std::thread coordinator;
  std::atomic<bool> prepared{false}, measuring{false}, done{false}, cancelled{false};
  Clock::time_point t0;
  uint64_t base = 0;
  double finalUnits = 0, finalSeconds = 0;
  std::string error;
  int verified = 0;
  std::deque<std::pair<double, uint64_t>> window;   // nur für bl_poll

  static void boost() {
#if defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#elif defined(_WIN32)
    // Keine Energiespar-Drosselung, auch wenn das Fenster kurz den Fokus verliert
    THREAD_POWER_THROTTLING_STATE p{}; p.Version = THREAD_POWER_THROTTLING_CURRENT_VERSION; p.ControlMask = THREAD_POWER_THROTTLING_EXECUTION_SPEED;
    SetThreadInformation(GetCurrentThread(), ThreadPowerThrottling, &p, sizeof p); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
#endif
  }

  void run() {
    boost();
    error = kernel->prepare(ctx);
    if (!error.empty()) { ctx.stop = true; done = true; return; }
    prepared = true;
    std::vector<std::thread> workers;
    for (int i = 0; i < ctx.threads; i++) workers.emplace_back([this, i] { boost(); kernel->work(ctx, i); });
    auto wait = [&](double s) {
      auto start = Clock::now();
      while (!cancelled && !ctx.finished && secs(start, Clock::now()) < s) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    };
    wait(kernel->warmup());
    base = kernel->warmup() > 0 ? ctx.total() : 0;
    t0 = Clock::now();
    measuring.store(true, std::memory_order_release);
    wait(ctx.cfg.seconds);
    auto t1 = Clock::now();
    uint64_t end = ctx.total();
    ctx.stop = true;
    for (auto &w : workers) w.join();
    if (kernel->warmup() == 0) { t1 = Clock::now(); end = ctx.total(); }   // Disk: inklusive abschließendem Sync
    finalUnits = double(end - base);
    finalSeconds = secs(t0, t1);
    error = kernel->finish(ctx);
    if (error.empty() && !cancelled) {
      verified = kernel->verify();
      if (verified < 0) error = "Rechenergebnis falsch: Der Prozessor oder Arbeitsspeicher arbeitet nicht stabil.";
      else if (finalUnits <= 0) error = "Es konnten keine Messwerte erfasst werden.";
    }
    done.store(true, std::memory_order_release);
  }
};

const char *bl_test_id(int32_t t) { return t >= 0 && t < BL_TEST_COUNT ? kIds[t] : ""; }
const char *bl_test_unit(int32_t t) { return t >= 0 && t < BL_TEST_COUNT ? kUnits[t] : ""; }
int32_t bl_hardware_threads(void) { return std::max(1, int(std::thread::hardware_concurrency())); }

bl_job *bl_start(const bl_config *cfg) {
  if (!cfg || cfg->test < 0 || cfg->test >= BL_TEST_COUNT) return nullptr;
  auto *j = new bl_job();
  j->ctx.cfg = *cfg;
  if (cfg->file) j->ctx.file = cfg->file;
  j->ctx.cfg.file = nullptr;   // Zeiger des Aufrufers nicht behalten
  j->kernel = cfg->test <= BL_CPU_COMPRESS ? makeCpuKernel(cfg->test) : cfg->test <= BL_RAM_LATENCY ? makeRamKernel(cfg->test) : makeDiskKernel(cfg->test);
  const int want = cfg->threads > 0 ? cfg->threads : bl_hardware_threads();      // 0 = ein Thread je Kern
  j->ctx.threads = std::max(1, std::min(want, j->kernel->maxThreads()));
  j->ctx.counters = std::vector<Counter>(size_t(j->ctx.threads));
  j->coordinator = std::thread([j] { j->run(); });
  return j;
}

void bl_poll(bl_job *j, bl_live *o) {
  std::memset(o, 0, sizeof *o);
  if (!j) { o->done = 1; return; }
  o->threads = j->ctx.threads;
  o->bytes_read = j->ctx.bytesRead; o->bytes_written = j->ctx.bytesWritten;
  o->done = j->done.load(std::memory_order_acquire);
  if (!j->measuring.load(std::memory_order_acquire)) return;
  double now = o->done ? j->finalSeconds : secs(j->t0, Clock::now());
  uint64_t u = j->ctx.total();
  u = u > j->base ? u - j->base : 0;
  o->elapsed = now;
  double own = j->ctx.ownProgress;
  o->progress = o->done ? 1 : std::min(1.0, std::max(own, now / std::max(0.001, j->ctx.cfg.seconds)));
  o->average = o->done ? j->kernel->toValue(j->finalUnits, j->finalSeconds) : j->kernel->toValue(double(u), now);
  j->window.emplace_back(now, u);
  while (j->window.size() > 2 && now - j->window.front().first > 0.25) j->window.pop_front();
  auto &f = j->window.front();
  double dt = now - f.first;
  o->current = dt > 0.02 && u > f.second ? j->kernel->toValue(double(u - f.second), dt) : o->average;
}

void bl_cancel(bl_job *j) { if (j) { j->cancelled = true; j->ctx.stop = true; } }

void bl_finish(bl_job *j, bl_result *r) {
  if (r) std::memset(r, 0, sizeof *r);
  if (!j) { if (r) std::strncpy(r->error, "Unbekannter Test.", sizeof r->error - 1); return; }
  if (j->coordinator.joinable()) j->coordinator.join();
  if (r) {
    r->value = j->finalSeconds > 0 ? j->kernel->toValue(j->finalUnits, j->finalSeconds) : 0;
    r->elapsed = j->finalSeconds;
    r->bytes_read = j->ctx.bytesRead; r->bytes_written = j->ctx.bytesWritten;
    r->threads = j->ctx.threads;
    r->cancelled = j->cancelled;
    r->ok = j->error.empty() && !j->cancelled;
    r->verified = j->verified;
    std::strncpy(r->error, j->error.c_str(), sizeof r->error - 1);
  }
  delete j;
}

int32_t bl_frame(bl_job *j, uint8_t *rgba, int32_t w, int32_t h) {
  return j && j->prepared && rgba && w > 0 && h > 0 && j->kernel->frame(rgba, w, h) ? 1 : 0;
}
