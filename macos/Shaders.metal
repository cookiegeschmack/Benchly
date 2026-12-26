// Benchly-GPU-Szenen. Wird beim Start aus dem Quelltext übersetzt (kein Xcode nötig).
#include <metal_stdlib>
using namespace metal;

struct Uniforms { float4x4 vp; float4 eye, right, up, fwd; float time, dt, aspect; uint count; };

// Der Benchly-Engel: 9 Splitter mit je 4 Umrisspunkten (Grat von Punkt 0 nach Punkt 2)
constant float2 ANGEL[36] = {
  {1010,96},{806,410},{598,452},{720,330},  {14,96},{218,410},{426,452},{304,330},
  {1064,408},{812,566},{606,498},{830,452}, {-40,408},{212,566},{418,498},{194,452},
  {930,694},{724,700},{598,546},{760,616},  {94,694},{300,700},{426,546},{264,616},
  {512,206},{576,274},{512,356},{448,274},  {512,384},{632,890},{512,948},{392,890},
  {626,170},{512,140},{398,170},{512,122} };
constant float ANGEL_DEPTH[9] = {.1,.1,.1,.1,.1,.1,.16,.24,.05};
static float2 angelPoint(uint i) { float2 p = ANGEL[i]; return float2((p.x - 512) / 260, (560 - p.y) / 260); }

static uint pcg(uint v) { uint s = v * 747796405u + 2891336453u; uint w = ((s >> ((s >> 28) + 4)) ^ s) * 277803737u; return (w >> 22) ^ w; }
static float rnd(thread uint &s) { s = pcg(s); return float(s >> 8) / 16777216.0; }
static float3 skyColor(float3 d) {
  float3 c = mix(float3(.012,.015,.03), float3(.03,.05,.1), saturate(d.y * .5 + .5));
  c += float3(1.5,.55,.16) * pow(saturate(dot(d, normalize(float3(-.4,.25,-1)))), 12.0);
  c += float3(.35,.4,1.5) * pow(saturate(dot(d, normalize(float3(.9,.35,.3)))), 16.0);
  c += float3(3.2,2.7,2.2) * pow(saturate(dot(d, normalize(float3(-.5,.7,.6)))), 60.0);
  return c;
}

// ───────────── Szene 1: Splittersturm – viele Objekte, Geometrie und Beleuchtung ─────────────
struct ShardOut { float4 pos [[position]]; float3 world; float3 normal [[flat]]; float3 color [[flat]]; float glow [[flat]]; };
vertex ShardOut shard_vertex(uint vid [[vertex_id]], uint iid [[instance_id]], constant Uniforms &u [[buffer(0)]]) {
  uint tri = vid / 3, corner = vid % 3, edge = tri % 4; float side = tri < 4 ? 1 : -1;
  float3 p[3]; float3 color; float glow = 0;
  if (iid < 9) {
    float2 c = 0; for (uint i = 0; i < 4; i++) c += angelPoint(iid * 4 + i) * .25;
    p[0] = float3(angelPoint(iid * 4 + edge), 0); p[1] = float3(angelPoint(iid * 4 + (edge + 1) % 4), 0); p[2] = float3(c, side * ANGEL_DEPTH[iid]);
    float flap = iid < 6 ? sin(u.time * 1.6 + float(iid / 2) * .5) * .22 : 0;
    for (int i = 0; i < 3; i++) { p[i].z -= abs(p[i].x) * flap; p[i] *= 1.3; p[i].y += .95 + .12 * sin(u.time * .9); }
    color = iid < 6 ? float3(1,.34,.06) : float3(1,.6,.2); glow = iid == 8 ? 5 : .12;
  } else {
    uint s = iid * 7919u + 13u;
    float h1 = rnd(s), h2 = rnd(s), h3 = rnd(s), h4 = rnd(s), h5 = rnd(s), h6 = rnd(s);
    float r = 1.5 + 21 * h1 * h1, a = h2 * 6.28318 + u.time * 1.9 / sqrt(r) ;
    float y = -1.35 + (h3 - .5) * (.35 + r * .16) + sin(a * 3 + u.time) * .22 + smoothstep(9.0, 22.0, r) * (h4 * 9 - 1.5);
    float3 base = float3(cos(a) * r, y, sin(a) * r), tang = float3(-sin(a), .25 * cos(a * 3 + u.time), cos(a));
    float3 T = normalize(tang + (float3(h4,h5,h6) - .5) * .7), roll = normalize(float3(h5,h6,h4) - .5 + float3(.01));
    float ang = u.time * (1 + 3 * h4) + h6 * 6.28; roll = roll * cos(ang) + cross(T, roll) * sin(ang);
    float3 B = normalize(cross(T, roll)), N = cross(B, T);
    float sc = mix(.03, .12, h5 * h5) * (1 + smoothstep(9.0, 22.0, r) * 1.6);
    float2 k[4] = { {0,1.6}, {.42,.1}, {0,-.8}, {-.42,.1} };
    float2 k0 = k[edge], k1 = k[(edge + 1) % 4];
    p[0] = base + (T * k0.y + B * k0.x) * sc; p[1] = base + (T * k1.y + B * k1.x) * sc; p[2] = base + (T * .2 + N * side * .3) * sc;
    color = mix(float3(1,.3,.05), h4 > .82 ? float3(.1,.55,.7) : float3(1,.62,.2), h6); glow = h5 > .985 ? 4 : 0;
  }
  ShardOut o; float3 n = normalize(cross(p[1] - p[0], p[2] - p[0]));
  float3 mid = (p[0] + p[1] + p[2]) / 3; if (dot(n, u.eye.xyz - mid) < 0) n = -n;
  o.world = p[corner]; o.pos = u.vp * float4(o.world, 1); o.normal = n; o.color = color; o.glow = glow; return o;
}
fragment half4 shard_fragment(ShardOut in [[stage_in]], constant Uniforms &u [[buffer(0)]]) {
  float3 N = in.normal, V = normalize(u.eye.xyz - in.world), c = 0; const float rough = .28, a2 = rough * rough * rough * rough;
  float3 F0 = mix(float3(.04), in.color, .6); float nv = max(dot(N, V), .05);
  for (int i = 0; i < 12; i++) {
    float t = float(i) * 2.399 + u.time * .4, r = 2.5 + float(i) * .75; float3 lp = float3(cos(t) * r, 1.8 * sin(t * 1.7 + float(i)), sin(t) * r);
    float3 L = lp - in.world; float d2 = dot(L, L); L /= sqrt(d2);
    float3 lc = (i % 3 == 0 ? float3(.4,.5,1.6) : float3(1.7,.9,.45)) * 7 / (1 + d2);
    float3 H = normalize(L + V); float nl = max(dot(N, L), 0.0), nh = max(dot(N, H), 0.0), k = nh * nh * (a2 - 1) + 1;
    float3 F = F0 + (1 - F0) * pow(1 - max(dot(H, V), 0.0), 5.0);
    c += (in.color * .3 + F * a2 / (3.14 * k * k) / (4 * nv * .5 + .3)) * lc * nl;
  }
  float3 R = reflect(-V, N); c += skyColor(R) * (F0 + (1 - F0) * pow(1 - nv, 5.0)) * 1.3 + in.color * in.glow;
  float fog = exp(-length(in.world - u.eye.xyz) * .045);
  return half4(half3(mix(skyColor(-V) * .6, min(c, 24.0), fog)), 1);
}

struct Full { float4 pos [[position]]; float2 uv; };
vertex Full full_vertex(uint v [[vertex_id]]) { Full o; o.uv = float2((v << 1) & 2, v & 2); o.pos = float4(o.uv * 2 - 1, 1, 1); return o; }
static float3 viewRay(float2 uv, constant Uniforms &u) { float2 p = (uv * 2 - 1) * float2(u.aspect, 1) * .52; return normalize(u.fwd.xyz + u.right.xyz * p.x + u.up.xyz * p.y); }
fragment half4 sky_fragment(Full in [[stage_in]], constant Uniforms &u [[buffer(0)]]) { return half4(half3(skyColor(viewRay(in.uv, u)) * .6), 1); }

// ───────────── Szene 2: Kristallhalle – Raymarching mit Spiegelungen und weichen Schatten ─────────────
static float octa(float3 p, float3 r) { p = abs(p); float k = dot(p / r, float3(1)) - 1; return k * min(min(r.x, r.y), r.z) * .58; }
static float2 hall(float3 p, float t) {
  float2 res = float2(p.y + 1.35 + .015 * sin(p.x * 5) * sin(p.z * 5), 0);
  float3 q = p; float2 cell = floor((q.xz + 1.6) / 3.2); q.xz = fract((q.xz + 1.6) / 3.2) * 3.2 - 1.6;
  float h = fract(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453), a = h * 6.28 + t * (.2 + .3 * h); float2 cs = float2(cos(a), sin(a));
  if (abs(cell.x) > .5) {
    q.xz = float2(q.x * cs.x - q.z * cs.y, q.x * cs.y + q.z * cs.x);
    float d = octa(q - float3(0, .1 + .9 * h, 0), float3(.55, 1.6 + 1.4 * h, .55)); if (d < res.x) res = float2(d, 1 + h);
    float d3 = octa(q - float3(.7, -1.1, .5), float3(.22, .65, .22)); if (d3 < res.x) res = float2(d3, 1.9);
  }
  float3 b = p; b.z = fract(b.z / 6.4) * 6.4 - 3.2; b.y -= .55 + .2 * sin(t + floor(p.z / 6.4) * 2); b.xz = float2(b.x * cos(t) - b.z * sin(t), b.x * sin(t) + b.z * cos(t));
  float d2 = octa(b, float3(.34, .62, .34)); if (d2 < res.x) res = float2(d2, 3);
  return res;
}
static float2 march(float3 o, float3 d, float t, int steps, float far) {
  float s = .02; float m = -1;
  for (int i = 0; i < steps; i++) { float2 h = hall(o + d * s, t); if (h.x < .0012 * s + .0004) { m = h.y; break; } s += h.x * .85; if (s > far) break; }
  return float2(s, m);
}
static float3 hallNormal(float3 p, float t) { float2 e = float2(.0015, -.0015); return normalize(e.xyy * hall(p + e.xyy, t).x + e.yyx * hall(p + e.yyx, t).x + e.yxy * hall(p + e.yxy, t).x + e.xxx * hall(p + e.xxx, t).x); }
fragment half4 hall_fragment(Full in [[stage_in]], constant Uniforms &u [[buffer(0)]]) {
  float t = u.time; float3 o = float3(sin(t * .3) * .55, .15 + .2 * sin(t * .4), -t * 1.1);
  float2 p = (in.uv * 2 - 1) * float2(u.aspect, 1); float yaw = sin(t * .23) * .35; float3 f = float3(sin(yaw), -.06, -cos(yaw)), r = normalize(cross(f, float3(0,1,0)));
  float3 d = normalize(f * 1.35 + r * p.x + cross(r, f) * p.y), sum = 0, thr = 1; const float3 L = normalize(float3(-.5,.8,.35));
  for (int b = 0; b < 3; b++) {
    float2 h = march(o, d, t, b == 0 ? 110 : 60, 38); float3 bg = skyColor(d) * .32 + float3(.012,.008,.02);
    if (h.y < 0) { sum += thr * bg; break; }
    float3 x = o + d * h.x, n = hallNormal(x, t); float3 col = h.y < .5 ? float3(.05,.055,.075) : h.y > 2.5 ? float3(1,.55,.15) : mix(float3(1,.3,.07), float3(.2,.28,.95), step(1.62, h.y));
    float sh = 1, s = .05; for (int i = 0; i < 20; i++) { float k = hall(x + L * s, t).x; sh = min(sh, 9 * k / s); s += clamp(k, .03, .4); if (sh < .01 || s > 9) break; } sh = saturate(sh);
    float ao = 1, w = .5; for (int i = 1; i < 5; i++) { float e = .09 * float(i); ao -= w * (e - hall(x + n * e, t).x); w *= .6; } ao = saturate(ao);
    float nl = saturate(dot(n, L)), fr = pow(1 - saturate(dot(n, -d)), 5.0);
    float3 c = col * (nl * sh * float3(1.25,1.0,.85) + ao * float3(.05,.06,.11)) + pow(saturate(dot(reflect(d, n), L)), 60.0) * sh * 2.5;
    if (h.y > 2.5) c += col * 2.2; else { float gz = fract(x.z / 6.4) * 6.4 - 3.2; c += col * float3(1,.55,.15) * 1.6 * ao / (1 + 2.2 * (x.x * x.x + gz * gz + (x.y - .5) * (x.y - .5))); }
    float fog = exp(-h.x * .045); sum += thr * mix(bg, c, fog);
    thr *= fog * (h.y < .5 ? .34 + .6 * fr : col * .3 + .6 * fr); if (max(thr.x, max(thr.y, thr.z)) < .03) break;
    o = x + n * .006; d = reflect(d, n);
  }
  return half4(half3(min(sum, 24.0)), 1);
}

// ───────────── Szene 3: Funkenflug – Millionen Partikel per Compute ─────────────
struct Particle { packed_float3 p; float seed; packed_float3 v; float heat; };
kernel void particle_init(device Particle *ps [[buffer(0)]], uint i [[thread_position_in_grid]]) {
  uint s = i + 1; float3 q = float3(rnd(s), rnd(s), rnd(s)) * 2 - 1; ps[i].p = q * float3(4,2.5,3); ps[i].v = float3(0); ps[i].seed = rnd(s); ps[i].heat = 0;
}
static float3 curl(float3 p) { return float3(sin(p.y * 1.7 + p.z) - cos(p.z * 2.1 - p.x), sin(p.z * 1.5 + p.x) - cos(p.x * 1.9 - p.y), sin(p.x * 1.6 + p.y) - cos(p.y * 2.3 - p.z)); }
kernel void particle_step(device Particle *ps [[buffer(0)]], constant Uniforms &u [[buffer(1)]], uint i [[thread_position_in_grid]]) {
  Particle a = ps[i]; uint s = i * 31u + 7u; uint k = pcg(i) % 12u; k = k > 8 ? 7 : k;       // Körper bekommt mehr Partikel
  float2 c = 0; for (uint j = 0; j < 4; j++) c += angelPoint(k * 4 + j) * .25;
  uint e = pcg(i + 77u) % 4u; float r1 = sqrt(rnd(s)), r2 = rnd(s); float side = rnd(s) > .5 ? 1 : -1;
  float3 A = float3(c, side * ANGEL_DEPTH[k]), B = float3(angelPoint(k * 4 + e), 0), C = float3(angelPoint(k * 4 + (e + 1) % 4), 0);
  float3 target = A * (1 - r1) + B * (r1 * (1 - r2)) + C * (r1 * r2); float flap = k < 6 ? sin(u.time * 1.8) * .3 : 0; target.z -= abs(target.x) * flap;
  float cyc = fract(u.time / 9.0), pull = smoothstep(.0, .3, cyc) * (1 - smoothstep(.8, .86, cyc)) * step(.22, a.seed);
  float3 p = a.p, v = a.v, f = (target - p) * mix(.35, 26.0, pull); 
  for (int o = 1; o <= 6; o++) f += curl(p * float(o) * .9 + u.time * .5 + a.seed) * (mix(4.5, .35, pull) / float(o));
  float burst = smoothstep(.8, .82, cyc) * (1 - smoothstep(.82, .85, cyc)); f += normalize(p + .001) * burst * 95 * (.3 + a.seed);
  float dt = min(u.dt, .02); v = (v + f * dt) * exp(-dt * mix(1.1, 5.5, pull)); p += v * dt;
  a.p = p; a.v = v; a.heat = mix(a.heat, saturate(length(v) * .22), .1); ps[i] = a;
}
struct PointOut { float4 pos [[position]]; float size [[point_size]]; half3 color [[flat]]; };
vertex PointOut particle_vertex(uint i [[vertex_id]], const device Particle *ps [[buffer(1)]], constant Uniforms &u [[buffer(0)]]) {
  PointOut o; Particle a = ps[i]; o.pos = u.vp * float4(float3(a.p), 1); o.size = clamp(9.0 / o.pos.w, 1.0, 3.0);
  float3 c = mix(mix(float3(1,.28,.05), float3(1,.62,.2), a.seed), float3(.35,.45,1.6), smoothstep(.25, 1.0, a.heat)); o.color = half3(c * .055); return o;
}
fragment half4 particle_fragment(PointOut in [[stage_in]]) { return half4(in.color, 1); }

// ───────────── Ausgabe auf den Bildschirm ─────────────
fragment half4 present_fragment(Full in [[stage_in]], texture2d<float> tex [[texture(0)]], constant float &hdr [[buffer(0)]]) {
  constexpr sampler s(filter::linear, mip_filter::linear, address::clamp_to_edge); float2 uv = float2(in.uv.x, 1 - in.uv.y);
  float3 c = tex.sample(s, uv, level(0)).rgb;
  if (hdr > .5) {
    float3 b = 0; float2 px = 1 / float2(tex.get_width(), tex.get_height());
    for (int i = 2; i < 7; i++) { float2 o = px * exp2(float(i)) * .75; for (int k = 0; k < 9; k++) { float2 q = float2(k % 3 - 1, k / 3 - 1); b += tex.sample(s, uv + q * o, level(float(i))).rgb * (q.x == 0 ? 2.0 : 1.0) * (q.y == 0 ? 2.0 : 1.0) / 16; } }
    c += b * .055;
    c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); c = pow(saturate(c), 1 / 2.2);
    float2 q = in.uv - .5; c *= 1 - dot(q, q) * .55;
  }
  return half4(half3(c), 1);
}
