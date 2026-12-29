// Kommandozeilen-Version: benchly-cli [cpu|ram|disk|all|<test-id>] [--threads N] [--seconds S] [--file PFAD] [--mb N] [--frame out.ppm]
#include "benchly_core.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
int main(int argc, char **argv) {
  std::string what = "all", file = "benchly-test.tmp", ppm; int threads = 0, external = 0; double seconds = 3; uint64_t mb = 256;
  for (int i = 1; i < argc; i++) {
    auto val = [&] { return i + 1 < argc ? argv[++i] : ""; };
    if (!std::strcmp(argv[i], "--threads")) threads = std::atoi(val());
    else if (!std::strcmp(argv[i], "--seconds")) seconds = std::atof(val());
    else if (!std::strcmp(argv[i], "--file")) file = val();
    else if (!std::strcmp(argv[i], "--mb")) mb = std::strtoull(val(), nullptr, 10);
    else if (!std::strcmp(argv[i], "--frame")) ppm = val();
    else if (!std::strcmp(argv[i], "--external")) external = 1;
    else what = argv[i];
  }
  int bad = 0, ran = 0; bool disk = false;
  // Kopieren direkt nach dem Lesen: Die zufälligen Schreibzugriffe zerstückeln die Testdatei und würden es verfälschen
  std::vector<int> order; for (int t = 0; t < BL_TEST_COUNT; t++) if (t != BL_DISK_COPY) { order.push_back(t); if (t == BL_DISK_SEQ_READ) order.push_back(BL_DISK_COPY); }
  for (int t : order) {
    std::string id = bl_test_id(t);
    if (what != "all" && id.rfind(what, 0) != 0) continue;
    bool isDisk = t >= BL_DISK_SEQ_WRITE; disk |= isDisk;
    bl_config c{t, threads, seconds, file.c_str(), mb << 20, external};
    bl_job *j = bl_start(&c); bl_live l{};
    std::vector<uint8_t> px(960 * 540 * 4); bool pic = false;
    do { std::this_thread::sleep_for(std::chrono::milliseconds(50)); bl_poll(j, &l); if (!ppm.empty()) pic = bl_frame(j, px.data(), 960, 540) || pic; } while (!l.done);
    bl_result r; bl_finish(j, &r); ran++;
    std::printf("%-16s %12.1f %-8s %2d Threads  %.2f s  R %.1f MB  W %.1f MB  %s%s\n", id.c_str(), r.value, bl_test_unit(t), r.threads, r.elapsed,
                double(r.bytes_read) / 1e6, double(r.bytes_written) / 1e6, r.ok ? (r.verified ? "geprüft" : "ok") : "FEHLER: ", r.error);
    if (!r.ok) bad++;
    if (pic) if (FILE *f = std::fopen((ppm + "-" + id + ".ppm").c_str(), "wb")) { std::fprintf(f, "P6\n960 540\n255\n"); for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f); std::fclose(f); }
  }
  if (disk) { std::remove(file.c_str()); std::remove((file + ".kopie").c_str()); }
  if (!ran) { std::fprintf(stderr, "Unbekannter Test: %s\n", what.c_str()); return 2; }
  return bad ? 1 : 0;
}
