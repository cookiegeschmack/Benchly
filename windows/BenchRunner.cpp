// Führt immer genau einen Test aus und meldet währenddessen Live-Werte. Die Reihenfolge bestimmt die Oberfläche.
#include "Benchly.h"
#include "benchly_core.h"
#include <timeapi.h>
#include <algorithm>

BenchRunner::BenchRunner(Stage &s, Storage &t) : stage(s), storage(t) {
  std::error_code e; for (const fs::path &d : {storage.dir, systemTemp()}) { fs::remove(d / testFileName, e); fs::remove(copyOf(d / testFileName), e); }      // nach einem Absturz liegen geblieben
}

/// Während einer Testreihe Bildschirm und Rechner wach halten
void BenchRunner::session(bool on) {
  if (on == awake) return; awake = on; SetThreadExecutionState(on ? ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED : ES_CONTINUOUS);
  if (on) timeBeginPeriod(1); else timeEndPeriod(1);
}
void BenchRunner::cancel() { bool g; { std::lock_guard<std::mutex> l(m); if (job) bl_cancel(job); g = gpu; } if (g) stage.cancel(); }

// ───────── Testdatei ─────────
/// Ablage auf dem Laufwerk des Rechners, auch wenn Benchly selbst vom Stick läuft
fs::path BenchRunner::systemTemp() {
  wchar_t b[MAX_PATH + 1] = L""; GetTempPathW(MAX_PATH + 1, b); fs::path p = b; if (Drives::rootOf(p) != Drives::systemRoot()) p = knownFolder(FOLDERID_LocalAppData);      // der Temp-Ordner kann verlegt sein
  return p;
}
fs::path BenchRunner::testFile(const fs::path &root) const {
  const fs::path home = Drives::rootOf(storage.dir); if (root == home) return storage.dir / testFileName;
  return (root == Drives::systemRoot() ? systemTemp() : root) / testFileName;      // nie direkt nach C:\, dort fehlen die Rechte
}
/// Diesen Namen vergibt der Rechenkern beim Kopiertest
fs::path BenchRunner::copyOf(const fs::path &file) { fs::path p = file; p += L".kopie"; return p; }
void BenchRunner::cleanup() { std::error_code e; for (auto &f : used) fs::remove(f, e); used.clear(); }

// ───────── Ablauf ─────────
void BenchRunner::start(const json &a, Reply done) {
  const std::string id = str(a, "id"); const double seconds = std::clamp(num(a, "seconds", 5), .5, 600.0);
  if (busy.exchange(true)) { done({{"ok", false}, {"error", "Es läuft bereits ein Test."}}); return; }
  Reply finish = [this, done](json r) { busy = false; done(std::move(r)); };
  if (Stage::isScene(id)) { runGpu(id, seconds, finish); return; }
  for (int t = 0; t < BL_TEST_COUNT; t++) if (id == bl_test_id(t)) { runCore(t, id, seconds, a, finish); return; }
  finish({{"ok", false}, {"error", "Unbekannter Test: " + id}});
}

void BenchRunner::runGpu(const std::string &id, double seconds, Reply done) {
  { std::lock_guard<std::mutex> l(m); gpu = true; } auto over = std::make_shared<std::atomic<bool>>(false);
  background([this, id, over] {
    while (!*over) { Sleep(50); if (*over) break; const GpuLive l = stage.live(); onLive({{"id", id}, {"current", l.fps}, {"average", l.average}, {"frameMs", l.frameMs}, {"progress", l.progress}, {"elapsed", l.elapsed}, {"frames", l.frames}}); }
  });
  background([this, id, seconds, done, over] {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); const GpuResult r = stage.run(id, seconds); *over = true; { std::lock_guard<std::mutex> l(m); gpu = false; }
    json d = {{"id", id}, {"ok", r.error.empty() && !r.cancelled}, {"cancelled", r.cancelled}, {"value", r.fps}, {"unit", "FPS"}, {"low1", r.low1}, {"min", r.minFps}, {"max", r.maxFps}, {"frames", r.frames}, {"elapsed", r.elapsed}};
    if (!r.error.empty()) d["error"] = r.error;
    done(std::move(d));
  });
}

void BenchRunner::runCore(int test, const std::string &id, double seconds, const json &a, Reply done) {
  background([this, test, id, seconds, a, done] {
    auto no = [&](const char *t) { done({{"id", id}, {"ok", false}, {"error", t}}); }; bl_config c{}; c.test = test; c.threads = int32_t(num(a, "threads")); c.seconds = seconds; std::string path; fs::path root;
    if (startsWith(wide(id), L"disk_")) {
      root = Drives::resolve(str(a, "volume", "/")); const fs::path f = testFile(root); path = utf8(f); c.file_bytes = uint64_t(std::max(16.0, num(a, "fileMB", 512))) << 20; const json info = Drives::describe(root); const uint64_t room = uint64_t(num(info, "free"));
      if (!info.contains("total")) return no("Das Laufwerk ist nicht mehr angeschlossen.");
      if (flag(info, "readOnly")) return no("Das Laufwerk ist schreibgeschützt.");
      c.external = flag(info, "external");      // Geschriebenes laufend sichern, sonst misst der Test nur den Zwischenspeicher
      if (id == "disk_seq_write" && room < c.file_bytes + (uint64_t(200) << 20)) return no("Zu wenig freier Speicherplatz für die Testdatei.");
      if (id == "disk_copy") { std::error_code e; uint64_t size = fs::file_size(f, e); if (e) size = 0; if (room < size + (uint64_t(50) << 20)) return no("Zu wenig freier Speicherplatz für die Kopie."); }
      std::lock_guard<std::mutex> l(m); used.insert(f); if (id == "disk_copy") used.insert(copyOf(f));
    }
    const auto before = path.empty() ? std::nullopt : Drives::counters(root); c.file = path.c_str(); bl_job *j = bl_start(&c); if (!j) return no("Der Test konnte nicht gestartet werden.");
    { std::lock_guard<std::mutex> l(m); job = j; }
    if (id == "cpu_raytrace" || id == "cpu_vectors" || id == "cpu_physics") stage.showFrames([this, j](uint8_t *px, int w, int h) { std::lock_guard<std::mutex> l(m); return job == j && bl_frame(j, px, w, h) == 1; });
    bl_live l{};
    do {
      Sleep(50); bl_poll(j, &l);
      onLive({{"id", id}, {"current", l.current}, {"average", l.average}, {"progress", l.progress}, {"elapsed", l.elapsed}, {"threads", l.threads}, {"bytesRead", l.bytes_read}, {"bytesWritten", l.bytes_written}});
    } while (!l.done);
    stage.stopFrames(); { std::lock_guard<std::mutex> g(m); job = nullptr; } bl_result r{}; bl_finish(j, &r);
    json d = {{"id", id}, {"ok", r.ok == 1}, {"cancelled", r.cancelled == 1}, {"value", r.value}, {"unit", bl_test_unit(test)}, {"threads", r.threads}, {"elapsed", r.elapsed}, {"verified", r.verified}, {"bytesRead", r.bytes_read}, {"bytesWritten", r.bytes_written}};
    if (*r.error) d["error"] = r.error;
    if (before) if (auto n = Drives::counters(root)) { d["deviceRead"] = n->read - before->read; d["deviceWritten"] = n->written - before->written; }
    done(std::move(d));
  });
}
