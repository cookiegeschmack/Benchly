#include "job.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <mutex>

namespace bl {
namespace {
constexpr float kPi = 3.14159265f;
struct V { float x = 0, y = 0, z = 0; };
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V operator*(V a, V b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V norm(V a) { return a * (1.0f / std::sqrt(dot(a, a))); }

inline uint32_t rgba(V c) {
  auto f = [](float v) { v = v / (1 + v * .6f); return uint32_t(255.0f * std::sqrt(std::min(1.0f, std::max(0.0f, v * 1.25f))) + .5f); };
  return f(c.x) | f(c.y) << 8 | f(c.z) << 16 | 0xFF000000u;
}

// ───────────── Raytracing: der Benchly-Engel aus Splittern, Kachel für Kachel per Path Tracing ─────────────
struct Raytrace : Kernel {
  static constexpr int W = 960, H = 540, TW = 40, TH = 36, SPP = 48;
  struct Tri { V a, e1, e2, n; int mat; };
  struct Group { V lo, hi; int from, to; };
  struct Ball { V c; float r; int mat; };
  struct Mat { V col; float metal, rough, glow; };
  std::vector<Tri> tris; std::vector<Group> groups; std::vector<Ball> balls;
  Mat mats[5] = {{{1.0f, .36f, .06f}, .55f, .22f, 0}, {{1.0f, .6f, .2f}, .55f, .16f, .0f}, {{.86f, .9f, .95f}, .95f, .03f, 0},
                 {{.05f, .5f, .6f}, .2f, .3f, .0f}, {{1.0f, .62f, .2f}, 0, 1, 3.2f}};
  std::vector<std::atomic<uint32_t>> img = std::vector<std::atomic<uint32_t>>(size_t(W * H));
  std::vector<int> order; std::atomic<uint64_t> next{0};

  void shard(std::array<std::array<float, 2>, 4> o, float depth, int mat) {   // o: Umriss, Grat von o[0] nach o[2]
    auto P = [&](int i, float z) { return V{(o[size_t(i)][0] - 512) / 260, (960 - o[size_t(i)][1]) / 260, z}; };
    V mid{0, 0, 0}; for (int i = 0; i < 4; i++) mid = mid + P(i, 0) * .25f;
    V front = mid + V{0, 0, depth}, back = mid - V{0, 0, depth};
    Group g{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}, int(tris.size()), 0};
    for (int s = 0; s < 2; s++) for (int i = 0; i < 4; i++) {
      V a = P(i, 0), b = P((i + 1) % 4, 0), c = s ? back : front;
      Tri t{a, b - a, c - a, norm(cross(b - a, c - a)), mat};
      tris.push_back(t);
      for (V p : {a, b, c}) { g.lo = {std::min(g.lo.x, p.x), std::min(g.lo.y, p.y), std::min(g.lo.z, p.z)}; g.hi = {std::max(g.hi.x, p.x), std::max(g.hi.y, p.y), std::max(g.hi.z, p.z)}; }
    }
    g.to = int(tris.size()); groups.push_back(g);
  }
  std::string prepare(Context &) override {
    using Q = std::array<std::array<float, 2>, 4>;
    Q wing[3] = {{{{1010, 96}, {806, 410}, {598, 452}, {720, 330}}}, {{{1064, 408}, {812, 566}, {606, 498}, {830, 452}}}, {{{930, 694}, {724, 700}, {598, 546}, {760, 616}}}};
    for (auto &q : wing) { shard(q, .1f, 0); for (auto &p : q) p[0] = 1024 - p[0]; shard(q, .1f, 0); }
    shard({{{512, 206}, {576, 274}, {512, 356}, {448, 274}}}, .16f, 1);
    shard({{{512, 384}, {632, 890}, {512, 948}, {392, 890}}}, .24f, 1);
    shard({{{626, 170}, {512, 140}, {398, 170}, {512, 122}}}, .05f, 4);
    balls = {{{-2.1f, .34f, 1.1f}, .34f, 2}, {{1.9f, .26f, 1.5f}, .26f, 2}, {{.95f, .15f, 1.9f}, .15f, 3}, {{-1.0f, .18f, 1.8f}, .18f, 0}};
    order.resize(size_t(W / TW * (H / TH)));
    for (size_t i = 0; i < order.size(); i++) order[i] = int(i);
    std::sort(order.begin(), order.end(), [](int a, int b) {
      auto d = [](int i) { float x = float(i % (W / TW)) - 11.5f, y = float(i / (W / TW)) - 7; return x * x + y * y; }; return d(a) < d(b); });
    for (auto &p : img) p.store(0xFF120D0Bu, std::memory_order_relaxed);
    return {};
  }
  struct Hit { float t = 1e9f; V n; int mat = -1; };
  bool trace(V o, V d, Hit &h) const {
    V inv{1 / d.x, 1 / d.y, 1 / d.z};
    if (d.y < 0) { float t = -o.y / d.y; if (t > 1e-3f) { h.t = t; h.n = {0, 1, 0}; h.mat = -2; } }
    for (auto &b : balls) {
      V oc = o - b.c; float B = dot(oc, d), q = B * B - dot(oc, oc) + b.r * b.r;
      if (q > 0) { q = std::sqrt(q); float t = -B - q; if (t > 1e-3f && t < h.t) { h.t = t; h.n = (o + d * t - b.c) * (1 / b.r); h.mat = b.mat; } }
    }
    for (auto &g : groups) {
      float x1 = (g.lo.x - o.x) * inv.x, x2 = (g.hi.x - o.x) * inv.x, y1 = (g.lo.y - o.y) * inv.y, y2 = (g.hi.y - o.y) * inv.y, z1 = (g.lo.z - o.z) * inv.z, z2 = (g.hi.z - o.z) * inv.z;
      float a = std::max(std::max(std::min(x1, x2), std::min(y1, y2)), std::min(z1, z2)), b = std::min(std::min(std::max(x1, x2), std::max(y1, y2)), std::max(z1, z2));
      if (b < std::max(a, 0.0f) || a > h.t) continue;
      for (int i = g.from; i < g.to; i++) {
        const Tri &t = tris[size_t(i)];
        V p = cross(d, t.e2); float det = dot(t.e1, p);
        if (std::fabs(det) < 1e-9f) continue;
        float f = 1 / det; V s = o - t.a; float u = f * dot(s, p);
        if (u < 0 || u > 1) continue;
        V q = cross(s, t.e1); float v = f * dot(d, q);
        if (v < 0 || u + v > 1) continue;
        float w = f * dot(t.e2, q);
        if (w > 1e-3f && w < h.t) { h.t = w; h.n = dot(t.n, d) < 0 ? t.n : t.n * -1; h.mat = t.mat; }
      }
    }
    return h.mat != -1;
  }
  static V sky(V d) {
    float up = std::max(0.0f, d.y);
    V c = V{.035f, .045f, .075f} + V{.03f, .05f, .1f} * up;
    auto box = [&](V dir, float sharp, V col) { float k = std::max(0.0f, dot(d, dir)); c = c + col * std::pow(k, sharp); };
    box(norm({-.55f, .6f, .75f}), 9, {4.6f, 4.0f, 3.5f});
    box(norm({.9f, .35f, .35f}), 22, {2.2f, 2.0f, 5.2f});
    box(norm({0, .5f, -1}), 10, {.9f, .35f, .12f});
    return c;
  }
  V radiance(V o, V d, Rng &r, uint64_t &rays) const {
    V thr{1, 1, 1}, sum;
    for (int b = 0; b < 5; b++) {
      Hit h; rays++;
      if (!trace(o, d, h)) { sum = sum + thr * sky(d); break; }
      V p = o + d * h.t; Mat m;
      if (h.mat == -2) {
        bool c = (int(std::floor(p.x * 1.6f)) + int(std::floor(p.z * 1.6f))) & 1;
        float fade = 1 / (1 + .02f * dot(p, p));
        m = {V{.09f, .1f, .13f} * ((c ? 1.0f : .45f) * fade + .15f), .12f, .1f, 0};
      } else m = mats[h.mat];
      if (m.glow > 0) { sum = sum + thr * m.col * m.glow; break; }
      o = p + h.n * 1e-3f;
      float fres = m.metal + (1 - m.metal) * .9f * std::pow(1 - std::min(1.0f, std::fabs(dot(d, h.n))), 5.0f);
      float z = 1 - 2 * r.unit(), a = 2 * kPi * r.unit(), q = std::sqrt(std::max(0.0f, 1 - z * z));
      V rnd{q * std::cos(a), q * std::sin(a), z};
      if (r.unit() < fres) { d = norm(d - h.n * (2 * dot(d, h.n)) + rnd * m.rough); if (dot(d, h.n) <= 0) d = norm(d - h.n * (2 * dot(d, h.n))); if (m.metal > .5f) thr = thr * m.col; }
      else { d = norm(h.n + rnd * .999f); thr = thr * m.col; }
      if (std::max(thr.x, std::max(thr.y, thr.z)) < .02f) break;
    }
    return sum;
  }
  void work(Context &c, int t) override {
    Rng r(uint32_t(t) + 11);
    while (!c.stop) {
      uint64_t n = next.fetch_add(1, std::memory_order_relaxed);
      int tile = order[size_t(n % order.size())]; float ang = float(n / order.size()) * .22f + .35f;
      float sw = std::sin(ang) * .75f;
      V eye{std::sin(sw) * 6.4f, 2.1f, std::cos(sw) * 6.4f}, at{0, 1.5f, 0}, f = norm(at - eye), rt = norm(cross(f, {0, 1, 0})), up = cross(rt, f);
      int x0 = tile % (W / TW) * TW, y0 = tile / (W / TW) * TH;
      for (int y = y0; y < y0 + TH && !c.stop; y++) {
        uint64_t rays = 0;
        for (int x = x0; x < x0 + TW; x++) {
          V s;
          for (int k = 0; k < SPP; k++) {
            float u = (2 * (float(x) + r.unit()) - W) / H * .4f, v = (H - 2 * (float(y) + r.unit())) / H * .4f;
            V q = radiance(eye, norm(f + rt * u + up * v), r, rays);
            s = s + V{std::min(q.x, 8.0f), std::min(q.y, 8.0f), std::min(q.z, 8.0f)};
          }
          img[size_t(y * W + x)].store(rgba(s * (1.0f / SPP)), std::memory_order_relaxed);
        }
        c.add(t, rays);
      }
    }
  }
  bool frame(uint8_t *out, int w, int h) override {
    auto *o = reinterpret_cast<uint32_t *>(out);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) o[y * w + x] = img[size_t(y * H / h * W + x * W / w)].load(std::memory_order_relaxed);
    return true;
  }
};

// Gemeinsame Punktwolken-Anzeige für Vektor- und Physiktest
struct Cloud : Kernel {
  std::mutex m; std::vector<V> pts; Clock::time_point last{}; float spin = 0;
  std::vector<float> acc;
  void publish(const float *x, const float *y, const float *z, size_t n) {   // höchstens 60×/s, blockiert nie
    auto now = Clock::now();
    if (secs(last, now) < 1.0 / 60) return;
    std::unique_lock<std::mutex> l(m, std::try_to_lock);
    if (!l) return;
    last = now; pts.resize(n);
    for (size_t i = 0; i < n; i++) pts[i] = {x[i], y[i], z[i]};
  }
  bool draw(uint8_t *out, int w, int h, float scale, float step, V lo, V hi, float gain, bool byRadius) {
    std::vector<V> p; { std::lock_guard<std::mutex> l(m); p = pts; }
    if (p.empty()) return false;
    if (acc.size() != size_t(w * h * 3)) acc.assign(size_t(w * h * 3), 0);
    for (float &v : acc) v *= .82f;             // Nachleuchten
    spin += step; float cs = std::cos(spin), sn = std::sin(spin), ct = std::cos(.42f), st = std::sin(.42f);
    for (V q : p) {
      V a{q.x * cs + q.z * sn, q.y, q.z * cs - q.x * sn}; a = {a.x, a.y * ct - a.z * st, a.y * st + a.z * ct};
      float pz = 3.2f - a.z * scale; if (pz < .4f) continue;
      float k = float(h) * 1.35f / pz; int X = int(float(w) * .5f + a.x * scale * k), Y = int(float(h) * .5f - a.y * scale * k);
      if (X < 1 || Y < 1 || X >= w - 1 || Y >= h - 1) continue;
      float near = std::min(1.0f, std::max(0.0f, byRadius ? 1.05f - std::sqrt(dot(q, q)) : (4.4f - pz) / 2.4f)); V c = (lo * (1 - near) + hi * near) * (gain * (.25f + near));
      for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
        float f = dx && dy ? .12f : dx || dy ? .35f : 1; float *o = &acc[size_t(((Y + dy) * w + X + dx) * 3)];
        o[0] += c.x * f; o[1] += c.y * f; o[2] += c.z * f;
      }
    }
    auto *o = reinterpret_cast<uint32_t *>(out);
    for (int i = 0; i < w * h; i++) o[i] = rgba({acc[size_t(i * 3)] + .004f, acc[size_t(i * 3 + 1)] + .005f, acc[size_t(i * 3 + 2)] + .009f});
    return true;
  }
};

// ───────────── Vektorgenerierung ─────────────
struct Vectors : Cloud {
  std::atomic<int> bad{0};
  void work(Context &c, int t) override {
    constexpr size_t N = 4096;
    alignas(64) uint32_t s1[N], s2[N], s3[N]; alignas(64) float x[N], y[N], z[N];
    Rng r(uint32_t(t) + 101);
    for (size_t i = 0; i < N; i++) { s1[i] = r.next() | 1; s2[i] = r.next() | 1; s3[i] = r.next() | 1; }
    float a = 0;
    while (!c.stop) {
      a += .001f; float cs = std::cos(a), sn = std::sin(a);
      for (int rep = 0; rep < 16; rep++) {
        for (size_t i = 0; i < N; i++) {
          uint32_t u = s1[i], v = s2[i], w = s3[i];
          u ^= u << 13; u ^= u >> 17; u ^= u << 5; v ^= v << 13; v ^= v >> 17; v ^= v << 5; w ^= w << 13; w ^= w >> 17; w ^= w << 5;
          s1[i] = u; s2[i] = v; s3[i] = w;
          float X = float(int32_t(u)) * 4.6566e-10f, Y = float(int32_t(v)) * 4.6566e-10f, Z = float(int32_t(w)) * 4.6566e-10f;
          float l = 1.0f / std::sqrt(X * X + Y * Y + Z * Z + 1e-12f); X *= l; Y *= l; Z *= l;
          float X2 = X * cs - Y * sn, Y2 = X * sn + Y * cs;
          x[i] = X2; y[i] = Y2 * cs - Z * sn; z[i] = Y2 * sn + Z * cs;
        }
        c.add(t, N);
      }
      size_t i = size_t(r.next()) % N; float l = x[i] * x[i] + y[i] * y[i] + z[i] * z[i];
      if (std::fabs(l - 1) > .01f) bad = 1;     // Länge muss nach Normieren und Drehen 1 sein
      if (t == 0) publish(x, y, z, N);
    }
  }
  int verify() override { return bad ? -1 : 1; }
  bool frame(uint8_t *o, int w, int h) override { return draw(o, w, h, 1.0f, .012f, {.05f, .25f, .7f}, {1.0f, .5f, .15f}, .55f, false); }
};

// ───────────── Physik: N-Körper-Simulation, jeder Kern rechnet eine eigene Galaxie ─────────────
struct Physics : Cloud {
  static constexpr size_t N = 2048;
  static constexpr float kCore = .8f;   // Zentralmasse hält die Galaxie zusammen
  void work(Context &c, int t) override {
    struct Body { alignas(64) float x[N], y[N], z[N], vx[N], vy[N], vz[N]; };
    auto b = std::make_unique<Body>(); Rng r(uint32_t(t) + 5);
    for (size_t i = 0; i < N; i++) {
      float d = .12f + .95f * std::sqrt(r.unit()), a = r.unit() * 2 * kPi, v = std::sqrt((kCore + (1 - kCore) * d * d / 1.15f) * d * d / std::pow(d * d + .004f, 1.5f));
      b->x[i] = d * std::cos(a); b->z[i] = d * std::sin(a); b->y[i] = (r.unit() - .5f) * .09f;
      b->vx[i] = -std::sin(a) * v; b->vz[i] = std::cos(a) * v; b->vy[i] = 0;
    }
    const float m = (1 - kCore) / N, dt = .0022f;
    while (!c.stop) {
      for (size_t i = 0; i < N; i++) {
        float ax = 0, ay = 0, az = 0, X = b->x[i], Y = b->y[i], Z = b->z[i];
        const float cd = X * X + Y * Y + Z * Z + .004f, ck = kCore / (cd * std::sqrt(cd));
        for (size_t j = 0; j < N; j++) {
          float dx = b->x[j] - X, dy = b->y[j] - Y, dz = b->z[j] - Z, d2 = dx * dx + dy * dy + dz * dz + .004f;
          float inv = 1.0f / std::sqrt(d2), k = inv * inv * inv;
          ax += dx * k; ay += dy * k; az += dz * k;
        }
        b->vx[i] += (ax * m - X * ck) * dt; b->vy[i] += (ay * m - Y * ck) * dt; b->vz[i] += (az * m - Z * ck) * dt;
        if ((i & 63) == 63) { c.add(t, 64 * N); if (c.stop) return; }
      }
      for (size_t i = 0; i < N; i++) { b->x[i] += b->vx[i] * dt; b->y[i] += b->vy[i] * dt; b->z[i] += b->vz[i] * dt; }
      if (t == 0) publish(b->x, b->y, b->z, N);
    }
  }
  bool frame(uint8_t *o, int w, int h) override { return draw(o, w, h, 1.15f, .004f, {.3f, .16f, .85f}, {1.0f, .62f, .25f}, .9f, true); }
};

// ───────────── SHA-256 ─────────────
struct Sha {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  static uint32_t rot(uint32_t x, int n) { return x >> n | x << (32 - n); }
  void block(const uint8_t *p) {
    static const uint32_t K[64] = {
      0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
      0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
      0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
      0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; i++) w[i] = uint32_t(p[i * 4]) << 24 | uint32_t(p[i * 4 + 1]) << 16 | uint32_t(p[i * 4 + 2]) << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ w[i - 2] >> 10);
    std::memcpy(s, h, sizeof s);
    for (int i = 0; i < 64; i++) {
      uint32_t a = s[7] + (rot(s[4], 6) ^ rot(s[4], 11) ^ rot(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
      uint32_t b = (rot(s[0], 2) ^ rot(s[0], 13) ^ rot(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
      s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + a; s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = a + b;
    }
    for (int i = 0; i < 8; i++) h[i] += s[i];
  }
};
struct Hash : Kernel {
  std::atomic<int> bad{0};
  std::string prepare(Context &) override {      // bekannter Prüfwert: SHA-256("abc")
    uint8_t p[64] = {'a', 'b', 'c', 0x80}; p[63] = 24; Sha s; s.block(p);
    return s.h[0] == 0xba7816bfu && s.h[7] == 0xf20015adu ? "" : "Selbsttest der Prüfsumme fehlgeschlagen.";
  }
  void work(Context &c, int t) override {
    constexpr size_t N = 32768; std::vector<uint8_t> d(N); Rng r(77);   // gleiche Daten auf jedem Kern
    for (auto &b : d) b = uint8_t(r.next() >> 11);
    uint32_t ref = 0;
    while (!c.stop) {
      Sha s; for (size_t i = 0; i < N; i += 64) s.block(&d[i]);
      if (!ref) ref = s.h[0]; else if (ref != s.h[0]) bad = 1;
      c.add(t, N);
    }
  }
  int verify() override { return bad ? -1 : 1; }
};

// ───────────── LZ-Kompression ─────────────
struct Compress : Kernel {
  std::atomic<int> bad{0};
  static constexpr size_t N = 131072;
  static size_t pack(const uint8_t *in, uint8_t *out, std::vector<int32_t> &tab) {
    std::fill(tab.begin(), tab.end(), -1);
    size_t i = 0, lit = 0, o = 0;
    auto len = [&](size_t v) { while (v >= 255) { out[o++] = 255; v -= 255; } out[o++] = uint8_t(v); };
    auto emit = [&](size_t match, size_t off) { len(i - lit); std::memcpy(out + o, in + lit, i - lit); o += i - lit; len(match); out[o++] = uint8_t(off); out[o++] = uint8_t(off >> 8); };
    while (i + 8 < N) {
      uint32_t v; std::memcpy(&v, in + i, 4); uint32_t h = v * 2654435761u >> 18; int32_t c = tab[h]; tab[h] = int32_t(i);
      uint32_t w = 0; if (c >= 0) std::memcpy(&w, in + c, 4);
      if (c >= 0 && w == v && i - size_t(c) < 65536) { size_t m = 4; while (i + m < N && in[size_t(c) + m] == in[i + m]) m++; emit(m, i - size_t(c)); i += m; lit = i; }
      else i++;
    }
    i = N; emit(0, 0); return o;
  }
  static bool unpack(const uint8_t *in, size_t n, std::vector<uint8_t> &out) {
    size_t i = 0; out.clear();
    auto len = [&] { size_t v = 0; uint8_t b; do { b = in[i++]; v += b; } while (b == 255); return v; };
    while (i < n) { size_t l = len(); out.insert(out.end(), in + i, in + i + l); i += l; size_t m = len(), off = in[i] | size_t(in[i + 1]) << 8; i += 2; if (off > out.size()) return false; for (size_t k = 0; k < m; k++) out.push_back(out[out.size() - off]); }
    return true;
  }
  void work(Context &c, int t) override {
    static const char *words[] = {"benchly ", "speicher ", "prozessor ", "grafik ", "messung ", "kern ", "takt ", "daten ", "splitter ", "engel ", "punkte ", "leistung "};
    std::vector<uint8_t> in; in.reserve(N + 16); Rng r(33);
    while (in.size() < N) { if (r.next() % 5 == 0) for (int k = 0; k < 6; k++) in.push_back(uint8_t(r.next() >> 9)); else { const char *w = words[r.next() % 12]; in.insert(in.end(), w, w + std::strlen(w)); } }
    in.resize(N);
    std::vector<uint8_t> out(N * 2), back; std::vector<int32_t> tab(1 << 14); size_t n = 0;
    while (!c.stop) { n = pack(in.data(), out.data(), tab); c.add(t, N); }
    if (n && (!unpack(out.data(), n, back) || back != in)) bad = 1;    // muss sich verlustfrei entpacken lassen
  }
  int verify() override { return bad ? -1 : 1; }
};
} // namespace

std::unique_ptr<Kernel> makeCpuKernel(int test) {
  switch (test) {
    case BL_CPU_RAYTRACE: return std::make_unique<Raytrace>();
    case BL_CPU_VECTORS: return std::make_unique<Vectors>();
    case BL_CPU_PHYSICS: return std::make_unique<Physics>();
    case BL_CPU_HASH: return std::make_unique<Hash>();
    default: return std::make_unique<Compress>();
  }
}
} // namespace bl
