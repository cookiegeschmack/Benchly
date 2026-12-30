// Bausteine der Windows-Hülle. Aufteilung und Namen entsprechen den Swift-Dateien in macos/.
#pragma once
#include "Common.h"

// ───────── Speicherort der Daten (Storage.cpp) ─────────
class Storage {
public:
  static constexpr const wchar_t *folderName = L"Benchly-Daten";
  fs::path dir; bool portable = false;
  std::atomic<uint64_t> ownBytesWritten{0};       // von Benchly selbst gespeicherte Daten in dieser Sitzung
  Storage();
  fs::path results() const { return dir / L"Ergebnisse"; }
  json settings() const;
  void saveSettings(const json &o);
  void saveResult(const std::string &id, const json &o);
  json listResults() const;
  void deleteResult(const std::string &id);
private:
  fs::path file(const std::string &id) const;     // wirft bei ungültigem Namen
  void write(const fs::path &p, const std::string &d) { writeFile(p, d); ownBytesWritten += d.size(); }
};

// ───────── Laufwerke (Drives.cpp) ─────────
struct DriveCounters { uint64_t read = 0, written = 0, idle = 0, time = 0; };      // idle/time: Leerlauf und Uhr des Laufwerks
namespace Drives {
fs::path systemRoot();                                       // „C:\“
fs::path rootOf(const fs::path &p);                          // „E:\Benchly\x“ → „E:\“
fs::path resolve(const std::string &volume);                 // „/“ steht für das Laufwerk dieses Rechners
std::optional<DriveCounters> counters(const fs::path &root); // Zähler des Geräts, ohne Administratorrechte lesbar
json describe(const fs::path &root);
json all();
bool external(const fs::path &root);
int usbSpeed(const fs::path &root);                          // 0–1: USB 1, 2: USB 2, 3: 5 Gbit/s, 4: 10 Gbit/s, -1 = unbekannt
}

// ───────── Bühne (Stage.cpp) ─────────
struct GpuLive { double fps = 0, average = 0, frameMs = 0, progress = 0, elapsed = 0; int frames = 0; };
struct GpuResult { double fps = 0, low1 = 0, minFps = 0, maxFps = 0, elapsed = 0; int frames = 0; bool cancelled = false; std::string error; };
class Stage {
public:
  static bool isScene(const std::string &id);
  Stage(); ~Stage();
  std::string setupError() const; std::string gpuName() const;
  json gpu() const;                                          // Name, Speicher und Treiber, so wie sie im Ergebnis stehen
  ComPtr<IUnknown> swapchain();                              // für die Fensterebene
  std::function<void()> onSwapchain;                         // Anzeige wurde neu erzeugt (nach einem Treiber-Neustart)
  static SIZE displaySize(int w, int h);                     // Bildpunkte der Anzeige für ein Fenster dieser Größe
  void resize(int w, int h);
  std::atomic<bool> visible{true};
  /// Blockiert den aufrufenden Hintergrund-Thread, bis die Szene fertig ist
  GpuResult run(const std::string &scene, double seconds, const fs::path &snapshot = {});
  void cancel(); GpuLive live();
  using Frame = std::function<bool(uint8_t *, int, int)>;
  void showFrames(Frame f); void stopFrames();               // Bilder der CPU-Tests, 30-mal pro Sekunde
private:
  struct Impl; std::unique_ptr<Impl> d;
};

// ───────── Testablauf (BenchRunner.cpp) ─────────
struct bl_job;
class BenchRunner {
public:
  BenchRunner(Stage &s, Storage &t);
  std::function<void(json)> onLive;
  bool running() const { return busy; }
  void session(bool on);                                     // im Fenster-Thread aufrufen
  void start(const json &a, Reply done);
  void cancel(); void cleanup();
private:
  static constexpr const wchar_t *testFileName = L".benchly-test.tmp";
  Stage &stage; Storage &storage; std::mutex m; bl_job *job = nullptr; bool gpu = false; std::atomic<bool> busy{false}; bool awake = false; std::set<fs::path> used;
  fs::path testFile(const fs::path &root) const; static fs::path systemTemp(); static fs::path copyOf(const fs::path &file);
  void runGpu(const std::string &id, double seconds, Reply done);
  void runCore(int test, const std::string &id, double seconds, const json &a, Reply done);
};

// ───────── Systemwerte (SystemMonitor.cpp) ─────────
class SystemMonitor {
public:
  SystemMonitor(); ~SystemMonitor();
  json sample();
  static json machine(const json &card);                     // card: Grafikkarte aus Stage::gpu()
  static json facts();                                       // Rohdaten, bewertet wird in app/js/analysis.js
  static double dischargeWatts();                            // was der Akku gerade abgibt, 0 = unbekannt
private:
  std::vector<std::pair<uint64_t, uint64_t>> last;           // je Kern: gesamt, untätig
  void *query = nullptr, *load = nullptr, *memory = nullptr;
  json gpu();
};

// ───────── Sensoren für die Live-Werte (Sensors.cpp) ─────────
class Sensors {
public:
  Sensors(); ~Sensors();
  json sample();                                             // immer im selben Thread, Raten gelten seit dem letzten Aufruf
  static json drive(const fs::path &root);                   // Selbstauskunft des Laufwerks (SMART)
  static json memoryModules();
  static int hardwareErrors();
private:
  struct Gpu; std::unique_ptr<Gpu> graphics;
  void *query = nullptr, *performance = nullptr, *frequency = nullptr, *limit = nullptr, *zones = nullptr, *energy = nullptr;
  std::map<std::wstring, std::pair<double, double>> range;   // je Wärmezone: kleinster und größter Wert
  std::optional<DriveCounters> last; double lastAt = 0, healthAt = -1e9; json health = json::object();
};

// ───────── Prozesse (ProcessMonitor.cpp) ─────────
class ProcessMonitor {
public:
  json sample();
  static json terminate(DWORD pid, double start, bool force);
  static json icon(const std::string &path);
  static bool critical(const std::wstring &name);
  static std::wstring appName(const std::wstring &exe);      // „Google Chrome“ statt „chrome.exe“
  static std::wstring pathOf(DWORD pid);
private:
  struct Last { uint64_t cpu, io, start; double at; };
  std::map<DWORD, Last> last;
};
namespace AppCloser {
json list();
void close(const json &wanted, std::function<void(json)> done);
std::vector<HWND> windowsOf(DWORD pid);
}

// ───────── USB-Stick und Import ─────────
namespace PortableInstaller { json install(const std::string &volume); }
namespace ResultImporter {
json scan(const fs::path &own);
void choose(HWND window, const fs::path &own, Reply done);   // im Fenster-Thread aufrufen
}

// ───────── Updates (UpdateManager.cpp) ─────────
class UpdateManager {
public:
  UpdateManager(fs::path dir, std::string version, bool prototype);
  HWND window = nullptr;
  std::function<void(const char *fn, json)> send;            // ruft UpdateFeature.<fn>(…) in der Oberfläche auf
  std::function<void()> quit;                                // Daten sichern und Benchly beenden
  void handle(const std::string &name, const json &body);
  void launchChecks();
private:
  fs::path dir; std::string version, feed, digest, url; std::mutex m; std::atomic<bool> working{false};
  void check(bool manual, const std::string &simulated);
  void download();
  void chooseLocal(bool useDownloads);
  void install(const fs::path &source, bool remove);
  void progress(const char *stage, int percent, const std::string &text) { send("onProgress", {{"stage", stage}, {"percent", percent}, {"message", text}}); }
};
int compareVersions(const std::string &a, const std::string &b);
