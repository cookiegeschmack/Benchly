// Benchly-Rechenkern: C-Schnittstelle, die jede Oberfläche (Swift unter macOS, später C++/WebView2 unter Windows) nutzt.
// Ein Test läuft als „Job“ im Hintergrund. Die Oberfläche fragt ihn mit bl_poll ab und blockiert ihn dabei nie.
#ifndef BENCHLY_CORE_H
#define BENCHLY_CORE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
  BL_CPU_RAYTRACE = 0,   // Mrays/s   Bild wird per Path Tracing berechnet
  BL_CPU_VECTORS,        // MVec/s    3D-Vektoren erzeugen, normieren, drehen
  BL_CPU_PHYSICS,        // MWW/s     N-Körper-Simulation (Wechselwirkungen)
  BL_CPU_HASH,           // MB/s      SHA-256 in Software
  BL_CPU_COMPRESS,       // MB/s      LZ-Kompression
  BL_RAM_READ,           // GB/s
  BL_RAM_WRITE,          // GB/s
  BL_RAM_COPY,           // GB/s
  BL_RAM_LATENCY,        // ns        kleiner ist besser
  BL_DISK_SEQ_WRITE,     // MB/s
  BL_DISK_SEQ_READ,      // MB/s
  BL_DISK_RND_WRITE,     // IOPS      4-KB-Blöcke
  BL_DISK_RND_READ,      // IOPS      4-KB-Blöcke
  BL_DISK_COPY,          // MB/s      Testdatei auf demselben Laufwerk kopieren (<Datei>.kopie)
  BL_TEST_COUNT
} bl_test;

typedef struct {
  int32_t test;          // bl_test
  int32_t threads;       // 0 = alle Kerne
  double seconds;        // Messdauer (Disk-Schreibtests: Obergrenze)
  const char *file;      // nur Disk: Pfad der Testdatei
  uint64_t file_bytes;   // nur Disk: Größe der Testdatei
  int32_t external;      // nur Disk: 1 = USB-Stick o. Ä., Geschriebenes laufend wirklich sichern statt erst am Ende
} bl_config;

typedef struct {
  double progress;       // 0…1
  double current;        // Messwert der letzten ~0,25 s
  double average;        // Messwert seit Messbeginn
  double elapsed;        // Sekunden seit Messbeginn
  uint64_t bytes_read;   // vom Laufwerk gelesen (nur Disk)
  uint64_t bytes_written;// aufs Laufwerk geschrieben (nur Disk)
  int32_t threads;
  int32_t done;
} bl_live;

typedef struct {
  double value;
  double elapsed;
  uint64_t bytes_read, bytes_written;
  int32_t threads;
  int32_t ok;            // 0 = Fehler, siehe error
  int32_t cancelled;
  int32_t verified;      // 1 = Rechenergebnis wurde geprüft und stimmt, 0 = nicht prüfbar, -1 = falsch
  char error[256];
} bl_result;

typedef struct bl_job bl_job;

const char *bl_test_id(int32_t test);     // z. B. "cpu_raytrace"
const char *bl_test_unit(int32_t test);   // z. B. "Mrays/s"
int32_t bl_hardware_threads(void);

bl_job *bl_start(const bl_config *cfg);
void bl_poll(bl_job *job, bl_live *out);  // nur von einem Thread aus aufrufen
void bl_cancel(bl_job *job);
void bl_finish(bl_job *job, bl_result *out); // wartet auf das Ende und gibt den Job frei

// Aktuelles Bild des Tests als RGBA8. Rückgabe 1 = Bild geschrieben, 0 = Test hat kein Bild.
int32_t bl_frame(bl_job *job, uint8_t *rgba, int32_t width, int32_t height);

#ifdef __cplusplus
}
#endif
#endif
