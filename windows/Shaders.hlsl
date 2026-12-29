// Benchly-GPU-Szenen für Direct3D 12. Entspricht Zeile für Zeile macos/Shaders.metal; Abweichungen sind mit „Windows:“ markiert.
// Änderungen an Rechenaufwand oder Ablauf immer in beiden Dateien vornehmen, sonst sind die Punkte nicht mehr vergleichbar.
struct Uniforms { float4x4 vp; float4 eye, right, up, fwd; float time, dt, aspect; uint count; float hdr; uint3 pad; };
ConstantBuffer<Uniforms> u : register(b0);

// Der Benchly-Engel: 9 Splitter mit je 4 Umrisspunkten (Grat von Punkt 0 nach Punkt 2)
static const float2 ANGEL[36] = {
  {1010,96},{806,410},{598,452},{720,330},  {14,96},{218,410},{426,452},{304,330},
  {1064,408},{812,566},{606,498},{830,452}, {-40,408},{212,566},{418,498},{194,452},
  {930,694},{724,700},{598,546},{760,616},  {94,694},{300,700},{426,546},{264,616},
  {512,206},{576,274},{512,356},{448,274},  {512,384},{632,890},{512,948},{392,890},
  {626,170},{512,140},{398,170},{512,122} };
static const float ANGEL_DEPTH[9] = {.1,.1,.1,.1,.1,.1,.16,.24,.05};
float2 angelPoint(uint i) { float2 p = ANGEL[i]; return float2((p.x - 512) / 260, (560 - p.y) / 260); }

uint pcg(uint v) { uint s = v * 747796405u + 2891336453u; uint w = ((s >> ((s >> 28) + 4)) ^ s) * 277803737u; return (w >> 22) ^ w; }
float rnd(inout uint s) { s = pcg(s); return float(s >> 8) / 16777216.0; }
float3 skyColor(float3 d) {
  float3 c = lerp(float3(.012,.015,.03), float3(.03,.05,.1), saturate(d.y * .5 + .5));
  c += float3(1.5,.55,.16) * pow(saturate(dot(d, normalize(float3(-.4,.25,-1)))), 12.0);
  c += float3(.35,.4,1.5) * pow(saturate(dot(d, normalize(float3(.9,.35,.3)))), 16.0);
  c += float3(3.2,2.7,2.2) * pow(saturate(dot(d, normalize(float3(-.5,.7,.6)))), 60.0);
  return c;
}

// ───────────── Szene 1: Splittersturm – viele Objekte, Geometrie und Beleuchtung ─────────────
struct ShardOut { float4 pos : SV_Position; float3 world : A; nointerpolation float3 normal : B; nointerpolation float3 color : C; nointerpolation float glow : D; };
ShardOut shard_vertex(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
  uint tri = vid / 3, corner = vid % 3, edge = tri % 4; float side = tri < 4 ? 1 : -1;
  float3 p[3]; float3 color; float glow = 0;
  if (iid < 9) {
    float2 c = 0; for (uint i = 0; i < 4; i++) c += angelPoint(iid * 4 + i) * .25;
    p[0] = float3(angelPoint(iid * 4 + edge), 0); p[1] = float3(angelPoint(iid * 4 + (edge + 1) % 4), 0); p[2] = float3(c, side * ANGEL_DEPTH[iid]);
    float flap = iid < 6 ? sin(u.time * 1.6 + float(iid / 2) * .5) * .22 : 0;
    for (int j = 0; j < 3; j++) { p[j].z -= abs(p[j].x) * flap; p[j] *= 1.3; p[j].y += .95 + .12 * sin(u.time * .9); }
    color = iid < 6 ? float3(1,.34,.06) : float3(1,.6,.2); glow = iid == 8 ? 5 : .12;
  } else {
    uint s = iid * 7919u + 13u;
    float h1 = rnd(s), h2 = rnd(s), h3 = rnd(s), h4 = rnd(s), h5 = rnd(s), h6 = rnd(s);
    float r = 1.5 + 21 * h1 * h1, a = h2 * 6.28318 + u.time * 1.9 / sqrt(r);
    float y = -1.35 + (h3 - .5) * (.35 + r * .16) + sin(a * 3 + u.time) * .22 + smoothstep(9.0, 22.0, r) * (h4 * 9 - 1.5);
    float3 base = float3(cos(a) * r, y, sin(a) * r), tang = float3(-sin(a), .25 * cos(a * 3 + u.time), cos(a));
    float3 T = normalize(tang + (float3(h4,h5,h6) - .5) * .7), roll = normalize(float3(h5,h6,h4) - .5 + .01);
    float ang = u.time * (1 + 3 * h4) + h6 * 6.28; roll = roll * cos(ang) + cross(T, roll) * sin(ang);
    float3 B = normalize(cross(T, roll)), N = cross(B, T);
    float sc = lerp(.03, .12, h5 * h5) * (1 + smoothstep(9.0, 22.0, r) * 1.6);
    const float2 k[4] = { {0,1.6}, {.42,.1}, {0,-.8}, {-.42,.1} };
    float2 k0 = k[edge], k1 = k[(edge + 1) % 4];
    p[0] = base + (T * k0.y + B * k0.x) * sc; p[1] = base + (T * k1.y + B * k1.x) * sc; p[2] = base + (T * .2 + N * side * .3) * sc;
    color = lerp(float3(1,.3,.05), h4 > .82 ? float3(.1,.55,.7) : float3(1,.62,.2), h6); glow = h5 > .985 ? 4 : 0;
  }
  ShardOut o; float3 n = normalize(cross(p[1] - p[0], p[2] - p[0]));
  float3 mid = (p[0] + p[1] + p[2]) / 3; if (dot(n, u.eye.xyz - mid) < 0) n = -n;
  o.world = p[corner]; o.pos = mul(u.vp, float4(o.world, 1)); o.normal = n; o.color = color; o.glow = glow; return o;
}
float4 shard_fragment(ShardOut i0) : SV_Target {
  float3 N = i0.normal, V = normalize(u.eye.xyz - i0.world), c = 0; const float rough = .28, a2 = rough * rough * rough * rough;
  float3 F0 = lerp(float3(.04,.04,.04), i0.color, .6); float nv = max(dot(N, V), .05);
  for (int i = 0; i < 12; i++) {
    float t = float(i) * 2.399 + u.time * .4, r = 2.5 + float(i) * .75; float3 lp = float3(cos(t) * r, 1.8 * sin(t * 1.7 + float(i)), sin(t) * r);
    float3 L = lp - i0.world; float d2 = dot(L, L); L /= sqrt(d2);
    float3 lc = (i % 3 == 0 ? float3(.4,.5,1.6) : float3(1.7,.9,.45)) * 7 / (1 + d2);
    float3 H = normalize(L + V); float nl = max(dot(N, L), 0.0), nh = max(dot(N, H), 0.0), k = nh * nh * (a2 - 1) + 1;
    float3 F = F0 + (1 - F0) * pow(1 - max(dot(H, V), 0.0), 5.0);
    c += (i0.color * .3 + F * a2 / (3.14 * k * k) / (4 * nv * .5 + .3)) * lc * nl;
  }
  float3 R = reflect(-V, N); c += skyColor(R) * (F0 + (1 - F0) * pow(1 - nv, 5.0)) * 1.3 + i0.color * i0.glow;
  float fog = exp(-length(i0.world - u.eye.xyz) * .045);
  return float4(lerp(skyColor(-V) * .6, min(c, 24.0), fog), 1);
}

struct Full { float4 pos : SV_Position; float2 uv : A; };
Full full_vertex(uint v : SV_VertexID) { Full o; o.uv = float2((v << 1) & 2, v & 2); o.pos = float4(o.uv * 2 - 1, 1, 1); return o; }
float3 viewRay(float2 uv) { float2 p = (uv * 2 - 1) * float2(u.aspect, 1) * .52; return normalize(u.fwd.xyz + u.right.xyz * p.x + u.up.xyz * p.y); }
float4 sky_fragment(Full i0) : SV_Target { return float4(skyColor(viewRay(i0.uv)) * .6, 1); }

// ───────────── Szene 2: Kristallhalle – Raymarching mit Spiegelungen und weichen Schatten ─────────────
float octa(float3 p, float3 r) { p = abs(p); float k = dot(p / r, float3(1,1,1)) - 1; return k * min(min(r.x, r.y), r.z) * .58; }
/// Windows: Metal nutzt fract(sin(x) * 43758,5). Wie genau sin() rechnet, unterscheidet sich je Grafikkarte, und der Faktor vergrößert das:
/// Jede Karte sähe andere Säulen. Diese Variante kommt ohne sin() aus und liefert überall dieselbe Halle.
float cellHash(float2 p) { float3 q = frac(p.xyx * .1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
float2 hall(float3 p, float t) {
  float2 res = float2(p.y + 1.35 + .015 * sin(p.x * 5) * sin(p.z * 5), 0);
  float3 q = p; float2 cell = floor((q.xz + 1.6) / 3.2); q.xz = frac((q.xz + 1.6) / 3.2) * 3.2 - 1.6;
  float h = cellHash(cell), a = h * 6.28 + t * (.2 + .3 * h); float2 cs = float2(cos(a), sin(a));
  if (abs(cell.x) > .5) {
    q.xz = float2(q.x * cs.x - q.z * cs.y, q.x * cs.y + q.z * cs.x);
    float d = octa(q - float3(0, .1 + .9 * h, 0), float3(.55, 1.6 + 1.4 * h, .55)); if (d < res.x) res = float2(d, 1 + h);
    float d3 = octa(q - float3(.7, -1.1, .5), float3(.22, .65, .22)); if (d3 < res.x) res = float2(d3, 1.9);
  }
  float3 b = p; b.z = frac(b.z / 6.4) * 6.4 - 3.2; b.y -= .55 + .2 * sin(t + floor(p.z / 6.4) * 2); b.xz = float2(b.x * cos(t) - b.z * sin(t), b.x * sin(t) + b.z * cos(t));
  float d2 = octa(b, float3(.34, .62, .34)); if (d2 < res.x) res = float2(d2, 3);
  return res;
}
float2 march(float3 o, float3 d, float t, int steps, float far) {
  float s = .02; float m = -1;
  [loop] for (int i = 0; i < steps; i++) { float2 h = hall(o + d * s, t); if (h.x < .0012 * s + .0004) { m = h.y; break; } s += h.x * .85; if (s > far) break; }
  return float2(s, m);
}
float3 hallNormal(float3 p, float t) { float2 e = float2(.0015, -.0015); return normalize(e.xyy * hall(p + e.xyy, t).x + e.yyx * hall(p + e.yyx, t).x + e.yxy * hall(p + e.yxy, t).x + e.xxx * hall(p + e.xxx, t).x); }
float4 hall_fragment(Full i0) : SV_Target {
  float t = u.time; float3 o = float3(sin(t * .3) * .55, .15 + .2 * sin(t * .4), -t * 1.1);
  float2 p = (i0.uv * 2 - 1) * float2(u.aspect, 1); float yaw = sin(t * .23) * .35; float3 f = float3(sin(yaw), -.06, -cos(yaw)), r = normalize(cross(f, float3(0,1,0)));
  float3 d = normalize(f * 1.35 + r * p.x + cross(r, f) * p.y), sum = 0, thr = 1; const float3 L = normalize(float3(-.5,.8,.35));
  [loop] for (int b = 0; b < 3; b++) {
    float2 h = march(o, d, t, b == 0 ? 110 : 60, 38); float3 bg = skyColor(d) * .32 + float3(.012,.008,.02);
    if (h.y < 0) { sum += thr * bg; break; }
    float3 x = o + d * h.x, n = hallNormal(x, t); float3 col = h.y < .5 ? float3(.05,.055,.075) : h.y > 2.5 ? float3(1,.55,.15) : lerp(float3(1,.3,.07), float3(.2,.28,.95), step(1.62, h.y));
    float sh = 1, s = .05; [loop] for (int i = 0; i < 20; i++) { float k = hall(x + L * s, t).x; sh = min(sh, 9 * k / s); s += clamp(k, .03, .4); if (sh < .01 || s > 9) break; } sh = saturate(sh);
    float ao = 1, w = .5; for (int j = 1; j < 5; j++) { float e = .09 * float(j); ao -= w * (e - hall(x + n * e, t).x); w *= .6; } ao = saturate(ao);
    float nl = saturate(dot(n, L)), fr = pow(1 - saturate(dot(n, -d)), 5.0);
    float3 c = col * (nl * sh * float3(1.25,1.0,.85) + ao * float3(.05,.06,.11)) + pow(saturate(dot(reflect(d, n), L)), 60.0) * sh * 2.5;
    if (h.y > 2.5) c += col * 2.2; else { float gz = frac(x.z / 6.4) * 6.4 - 3.2; c += col * float3(1,.55,.15) * 1.6 * ao / (1 + 2.2 * (x.x * x.x + gz * gz + (x.y - .5) * (x.y - .5))); }
    float fog = exp(-h.x * .045); sum += thr * lerp(bg, c, fog);
    thr *= fog * (h.y < .5 ? (.34 + .6 * fr).xxx : col * .3 + .6 * fr); if (max(thr.x, max(thr.y, thr.z)) < .03) break;
    o = x + n * .006; d = reflect(d, n);
  }
  return float4(min(sum, 24.0), 1);
}

// ───────────── Szene 3: Funkenflug – Millionen Partikel per Compute ─────────────
struct Particle { float3 p; float seed; float3 v; float heat; };
RWStructuredBuffer<Particle> ps : register(u0);
RWStructuredBuffer<uint> quads : register(u0);
StructuredBuffer<Particle> drawn : register(t0);
[numthreads(256, 1, 1)] void particle_init(uint i : SV_DispatchThreadID) {
  if (i >= u.count) return;
  uint s = i + 1; float x = rnd(s), y = rnd(s), z = rnd(s); Particle a; a.p = (float3(x, y, z) * 2 - 1) * float3(4,2.5,3); a.v = 0; a.seed = rnd(s); a.heat = 0; ps[i] = a;
}
float3 curl(float3 p) { return float3(sin(p.y * 1.7 + p.z) - cos(p.z * 2.1 - p.x), sin(p.z * 1.5 + p.x) - cos(p.x * 1.9 - p.y), sin(p.x * 1.6 + p.y) - cos(p.y * 2.3 - p.z)); }
[numthreads(256, 1, 1)] void particle_step(uint i : SV_DispatchThreadID) {
  if (i >= u.count) return;
  Particle a = ps[i]; uint s = i * 31u + 7u; uint k = pcg(i) % 12u; k = k > 8 ? 7 : k;       // Körper bekommt mehr Partikel
  float2 c = 0; for (uint j = 0; j < 4; j++) c += angelPoint(k * 4 + j) * .25;
  uint e = pcg(i + 77u) % 4u; float r1 = sqrt(rnd(s)), r2 = rnd(s); float side = rnd(s) > .5 ? 1 : -1;
  float3 A = float3(c, side * ANGEL_DEPTH[k]), B = float3(angelPoint(k * 4 + e), 0), C = float3(angelPoint(k * 4 + (e + 1) % 4), 0);
  float3 goal = A * (1 - r1) + B * (r1 * (1 - r2)) + C * (r1 * r2); float flap = k < 6 ? sin(u.time * 1.8) * .3 : 0; goal.z -= abs(goal.x) * flap;
  float cyc = frac(u.time / 9.0), pull = smoothstep(.0, .3, cyc) * (1 - smoothstep(.8, .86, cyc)) * step(.22, a.seed);
  float3 p = a.p, v = a.v, f = (goal - p) * lerp(.35, 26.0, pull);
  for (int o = 1; o <= 6; o++) f += curl(p * float(o) * .9 + u.time * .5 + a.seed) * (lerp(4.5, .35, pull) / float(o));
  float burst = smoothstep(.8, .82, cyc) * (1 - smoothstep(.82, .85, cyc)); f += normalize(p + .001) * burst * 95 * (.3 + a.seed);
  float dt = min(u.dt, .02); v = (v + f * dt) * exp(-dt * lerp(1.1, 5.5, pull)); p += v * dt;
  a.p = p; a.v = v; a.heat = lerp(a.heat, saturate(length(v) * .22), .1); ps[i] = a;
}
/// Windows: Direct3D kennt nur Punkte von einem Pixel. Jeder Partikel ist deshalb ein Quadrat aus 4 Ecken und 2 Dreiecken, das dieselben Pixel bedeckt.
[numthreads(256, 1, 1)] void quad_init(uint i : SV_DispatchThreadID) {
  if (i >= u.count) return;
  uint q = i * 6, v = i * 4; quads[q] = v; quads[q + 1] = v + 1; quads[q + 2] = v + 2; quads[q + 3] = v + 2; quads[q + 4] = v + 1; quads[q + 5] = v + 3;
}
struct PointOut { float4 pos : SV_Position; nointerpolation float3 color : A; };
PointOut particle_vertex(uint id : SV_VertexID) {
  PointOut o; Particle a = drawn[id >> 2]; o.pos = mul(u.vp, float4(a.p, 1)); float size = clamp(9.0 / o.pos.w, 1.0, 3.0);
  o.pos.xy += (float2(id & 1, (id >> 1) & 1) * 2 - 1) * size * o.pos.w / float2(2560, 1440);
  float3 c = lerp(lerp(float3(1,.28,.05), float3(1,.62,.2), a.seed), float3(.35,.45,1.6), smoothstep(.25, 1.0, a.heat)); o.color = c * .055; return o;
}
float4 particle_fragment(PointOut i0) : SV_Target { return float4(i0.color, 1); }

// ───────────── Ausgabe auf den Bildschirm ─────────────
Texture2D<float4> tex : register(t1);
SamplerState smp : register(s0);
float4 present_fragment(Full i0) : SV_Target {
  float2 uv = float2(i0.uv.x, 1 - i0.uv.y); float3 c = tex.SampleLevel(smp, uv, 0).rgb;
  if (u.hdr > .5) {
    float w, h; tex.GetDimensions(w, h); float3 b = 0; float2 px = 1 / float2(w, h);
    for (int i = 2; i < 7; i++) { float2 o = px * exp2(float(i)) * .75; for (int k = 0; k < 9; k++) { float2 q = float2(k % 3 - 1, k / 3 - 1); b += tex.SampleLevel(smp, uv + q * o, float(i)).rgb * (q.x == 0 ? 2.0 : 1.0) * (q.y == 0 ? 2.0 : 1.0) / 16; } }
    c += b * .055;
    c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); c = pow(saturate(c), 1 / 2.2);
    float2 q2 = i0.uv - .5; c *= 1 - dot(q2, q2) * .55;
  }
  return float4(c, 1);
}

/// Windows: Metal erzeugt verkleinerte Bildstufen selbst, Direct3D nicht. Mittelwert aus 2 × 2 Bildpunkten je Stufe.
RWTexture2D<float4> smaller : register(u1);
[numthreads(8, 8, 1)] void mip_down(uint2 i : SV_DispatchThreadID) {
  float2 size; smaller.GetDimensions(size.x, size.y); if (i.x >= uint(size.x) || i.y >= uint(size.y)) return;
  smaller[i] = tex.SampleLevel(smp, (float2(i) + .5) / size, 0);
}
