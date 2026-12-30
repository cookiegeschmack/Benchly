// Die Bühne: zeichnet die GPU-Szenen (und die Bilder der CPU-Tests) hinter der durchsichtigen Web-Oberfläche.
// Gerendert wird immer in fester interner Auflösung und so schnell wie möglich; angezeigt werden höchstens 61 Bilder/s davon.
// Entspricht macos/Stage.swift. Auflösung, Objektzahl und Ablauf müssen gleich bleiben, sonst sind die Punkte nicht vergleichbar.
#include "Benchly.h"
#include "Assets.h"
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wincodec.h>
#include <algorithm>
#include <cmath>

namespace {
constexpr int W = 2560, H = 1440, SLOTS = 3, BUFFERS = 3, MIPS = 12, FW = 960, FH = 540;
constexpr double SCENE = 10.0, DISPLAY_PIXELS = 2440.0 * 1600.0;      // so groß war die Anzeige bei den Referenzmessungen
constexpr UINT SHARDS = 200'000, PARTICLES = 2'000'000;
constexpr DXGI_FORMAT HDR = DXGI_FORMAT_R16G16B16A16_FLOAT, DEPTH = DXGI_FORMAT_D32_FLOAT, SCREEN = DXGI_FORMAT_B8G8R8A8_UNORM;
constexpr auto READ = D3D12_RESOURCE_STATES(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

struct V3 { float x, y, z; };
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 norm(V3 a) { float l = std::sqrt(dot(a, a)); return {a.x / l, a.y / l, a.z / l}; }

struct Uniforms { float vp[16]; float eye[4], right[4], up[4], fwd[4]; float time, dt, aspect; UINT count; float hdr; UINT pad[3]; };
static_assert(sizeof(Uniforms) == 160);

struct Failure : std::runtime_error { HRESULT hr; Failure(HRESULT h) : std::runtime_error(errorText(DWORD(h))), hr(h) {} };
void must(HRESULT hr) { if (FAILED(hr)) throw Failure(hr); }

D3D12_RESOURCE_BARRIER change(ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b, UINT sub = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES) {
  D3D12_RESOURCE_BARRIER x{}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition = {r, sub, a, b}; return x;
}
D3D12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE t) { D3D12_HEAP_PROPERTIES h{}; h.Type = t; h.CreationNodeMask = h.VisibleNodeMask = 1; return h; }
D3D12_RESOURCE_DESC texture(DXGI_FORMAT f, UINT w, UINT h, UINT16 mips, UINT samples, D3D12_RESOURCE_FLAGS flags) {
  D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = mips; d.Format = f; d.SampleDesc.Count = samples; d.Flags = flags; return d;
}
D3D12_RESOURCE_DESC buffer(UINT64 n, D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) {
  D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = n; d.Height = d.DepthOrArraySize = d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; d.Flags = flags; return d;
}
enum Scene { ShardsScene, HallScene, ParticlesScene };
const std::map<std::string, Scene> SCENES = {{"gpu_shards", ShardsScene}, {"gpu_hall", HallScene}, {"gpu_particles", ParticlesScene}};
// Plätze im Deskriptor-Verzeichnis für Texturen
enum Slot { HdrAll = 0, HdrMip = 1, HdrWrite = HdrMip + MIPS, Picture = HdrWrite + MIPS, SlotCount };
enum Target { HdrTarget = 0, MsaaTarget, ShotTarget, ScreenTarget, TargetCount = ScreenTarget + BUFFERS };
} // namespace

struct Stage::Impl {
  Stage *owner = nullptr;
  std::string error, name; json card = json::object();      // card: Speicher und Treiber der gewählten Grafikkarte
  ComPtr<IDXGIFactory6> factory; ComPtr<ID3D12Device> device; ComPtr<ID3D12CommandQueue> queue; ComPtr<IDXGISwapChain3> swap; HANDLE swapReady = nullptr;
  ComPtr<ID3D12RootSignature> root; std::map<std::string, ComPtr<ID3D12PipelineState>> pipes;
  ComPtr<ID3D12DescriptorHeap> views, targets, depths; UINT viewStep = 0, targetStep = 0;
  ComPtr<ID3D12Resource> screen[BUFFERS], hdr, msaa, depth, particles, quads;
  ComPtr<ID3D12Fence> fence; UINT64 fenceValue = 0; HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  std::mutex gpu;                                          // Warteschlange, Anzeige und Zähler gehören immer nur einem Thread

  std::mutex m; GpuLive now; std::atomic<bool> stop{false}; std::vector<double> ends;      // m schützt now und ends
  Frame provider; bool showing = false; std::mutex frames;
  SIZE want{2440, 1600}, have{0, 0}; std::mutex size;

  ~Impl() { if (event) CloseHandle(event); if (swapReady) CloseHandle(swapReady); }

  // ───────── Aufbau ─────────
  void create() {
    error.clear(); UINT flags = 0;
    if (GetEnvironmentVariableW(L"BENCHLY_D3D_DEBUG", nullptr, 0)) {      // Prüfschicht, nur mit installierten „Grafiktools“
      ComPtr<ID3D12Debug> dbg; if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg)))) { dbg->EnableDebugLayer(); flags = DXGI_CREATE_FACTORY_DEBUG; }
    }
    if (FAILED(CreateDXGIFactory2(flags, IID_PPV_ARGS(&factory))) && FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)))) { error = "Direct3D 12 ist auf diesem Rechner nicht verfügbar."; return; }
    ComPtr<IDXGIAdapter1> a;                               // schnellste Grafikkarte zuerst, wichtig bei Notebooks mit zwei
    const bool soft = GetEnvironmentVariableW(L"BENCHLY_ALLOW_WARP", nullptr, 0) != 0;     // nur für Tests ohne Grafikkarte
    for (UINT i = 0; !device && factory->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&a)) == S_OK; i++) {
      DXGI_ADAPTER_DESC1 d; a->GetDesc1(&d); if ((d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && !soft) continue;
      ComPtr<ID3D12Device> x; if (FAILED(D3D12CreateDevice(a.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&x)))) { if (name.empty()) name = utf8(d.Description); continue; }
      D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_0}; name = utf8(d.Description); card = json::object(); card["gpuMemory"] = double(d.DedicatedVideoMemory);
      if (LARGE_INTEGER v{}; SUCCEEDED(a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v))) card["gpuDriver"] = std::to_string(HIWORD(v.HighPart)) + "." + std::to_string(LOWORD(v.HighPart)) + "." + std::to_string(HIWORD(v.LowPart)) + "." + std::to_string(LOWORD(v.LowPart));
      if (FAILED(x->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm)) || sm.HighestShaderModel < D3D_SHADER_MODEL_6_0) continue;
      device = x;
    }
    if (!device) { error = name.empty() ? "Keine Grafikkarte mit Direct3D 12 gefunden." : "Die Grafikkarte „" + name + "“ oder ihr Treiber unterstützt Direct3D 12 nicht ausreichend. Ein aktueller Grafiktreiber könnte helfen."; return; }
    try { build(); } catch (const Failure &f) { error = std::string("Die Grafikeinheit konnte nicht vorbereitet werden: ") + f.what(); device.Reset(); }
  }

  D3D12_CPU_DESCRIPTOR_HANDLE view(int i) const { auto h = views->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(i) * viewStep; return h; }
  D3D12_GPU_DESCRIPTOR_HANDLE viewGpu(int i) const { auto h = views->GetGPUDescriptorHandleForHeapStart(); h.ptr += UINT64(i) * viewStep; return h; }
  D3D12_CPU_DESCRIPTOR_HANDLE target(int i) const { auto h = targets->GetCPUDescriptorHandleForHeapStart(); h.ptr += SIZE_T(i) * targetStep; return h; }

  void build() {
    D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT; must(device->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue)));
    fenceValue = 0; must(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
    auto makeHeap = [&](D3D12_DESCRIPTOR_HEAP_TYPE t, UINT n, bool gpuVisible, ComPtr<ID3D12DescriptorHeap> &h) { D3D12_DESCRIPTOR_HEAP_DESC d{t, n, gpuVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0}; must(device->CreateDescriptorHeap(&d, IID_PPV_ARGS(&h))); };
    makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, SlotCount, true, views); makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, TargetCount, false, targets); makeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, false, depths);
    viewStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); targetStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    // Eine gemeinsame Signatur: 0 Werte (b0), 1 Partikel schreiben (u0), 2 Partikel lesen (t0), 3 Textur lesen (t1), 4 Textur schreiben (u1)
    D3D12_DESCRIPTOR_RANGE srv{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1, 0, 0}, uav{D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 1, 0, 0};
    D3D12_ROOT_PARAMETER p[5]{}; p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[0].Constants = {0, 0, sizeof(Uniforms) / 4};
    p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV; p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    p[3].ParameterType = p[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[3].DescriptorTable = {1, &srv}; p[4].DescriptorTable = {1, &uav};
    D3D12_STATIC_SAMPLER_DESC s{}; s.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; s.MaxLOD = D3D12_FLOAT32_MAX; s.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL; s.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    D3D12_ROOT_SIGNATURE_DESC rd{5, p, 1, &s, D3D12_ROOT_SIGNATURE_FLAG_NONE}; ComPtr<ID3DBlob> blob, msg;
    must(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &msg)); must(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root)));

    auto code = [](const char *n) { auto b = asset(std::string("shader/") + n); return D3D12_SHADER_BYTECODE{b.data(), b.size()}; };
    auto render = [&](const char *n, const char *v, const char *f, UINT samples, DXGI_FORMAT fmt, bool depthOn, bool add) {
      D3D12_GRAPHICS_PIPELINE_STATE_DESC g{}; g.pRootSignature = root.Get(); g.VS = code(v); g.PS = code(f); g.SampleMask = UINT_MAX; g.SampleDesc.Count = samples; g.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
      g.NumRenderTargets = 1; g.RTVFormats[0] = fmt; g.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; g.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; g.RasterizerState.DepthClipEnable = TRUE;
      auto &b = g.BlendState.RenderTarget[0]; b.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
      if (add) { b.BlendEnable = TRUE; b.SrcBlend = b.DestBlend = b.SrcBlendAlpha = b.DestBlendAlpha = D3D12_BLEND_ONE; b.BlendOp = b.BlendOpAlpha = D3D12_BLEND_OP_ADD; }
      if (depthOn) { g.DSVFormat = DEPTH; g.DepthStencilState.DepthEnable = TRUE; g.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; g.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; }
      must(device->CreateGraphicsPipelineState(&g, IID_PPV_ARGS(&pipes[n])));
    };
    pipes.clear();
    render("shard", "shard_vertex", "shard_fragment", 4, HDR, true, false); render("sky", "full_vertex", "sky_fragment", 4, HDR, true, false); render("hall", "full_vertex", "hall_fragment", 1, HDR, false, false);
    render("particle", "particle_vertex", "particle_fragment", 1, HDR, false, true); render("present", "full_vertex", "present_fragment", 1, SCREEN, false, false);
    for (const char *k : {"particle_init", "particle_step", "quad_init", "mip_down"}) { D3D12_COMPUTE_PIPELINE_STATE_DESC c{}; c.pRootSignature = root.Get(); c.CS = code(k); must(device->CreateComputePipelineState(&c, IID_PPV_ARGS(&pipes[k]))); }

    { std::lock_guard<std::mutex> l(size); have = want; }
    DXGI_SWAP_CHAIN_DESC1 sd{}; sd.Width = UINT(have.cx); sd.Height = UINT(have.cy); sd.Format = SCREEN; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = BUFFERS;
    sd.Scaling = DXGI_SCALING_STRETCH; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE; sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    ComPtr<IDXGISwapChain1> sc; must(factory->CreateSwapChainForComposition(queue.Get(), &sd, nullptr, &sc)); must(sc.As(&swap));
    swap->SetMaximumFrameLatency(2); if (swapReady) CloseHandle(swapReady); swapReady = swap->GetFrameLatencyWaitableObject(); takeBuffers();
  }
  void takeBuffers() { for (UINT i = 0; i < BUFFERS; i++) { must(swap->GetBuffer(i, IID_PPV_ARGS(&screen[i]))); device->CreateRenderTargetView(screen[i].Get(), nullptr, target(ScreenTarget + int(i))); } }

  /// Nach einem Treiber-Neustart ist alles ungültig und wird neu angelegt
  void rebuild() {
    dropScene(); for (auto &s : screen) s.Reset(); swap.Reset(); pipes.clear(); root.Reset(); views.Reset(); targets.Reset(); depths.Reset(); fence.Reset(); queue.Reset(); device.Reset(); factory.Reset(); name.clear(); card = json::object();
    create(); if (owner->onSwapchain) owner->onSwapchain();
  }

  ComPtr<ID3D12Resource> make(const D3D12_RESOURCE_DESC &d, D3D12_RESOURCE_STATES s, D3D12_HEAP_TYPE t = D3D12_HEAP_TYPE_DEFAULT, const D3D12_CLEAR_VALUE *c = nullptr) {
    ComPtr<ID3D12Resource> r; auto h = heap(t); must(device->CreateCommittedResource(&h, D3D12_HEAP_FLAG_NONE, &d, s, c, IID_PPV_ARGS(&r))); return r;
  }
  void dropScene() { hdr.Reset(); msaa.Reset(); depth.Reset(); particles.Reset(); quads.Reset(); }

  void signal(UINT64 &v) { v = ++fenceValue; must(queue->Signal(fence.Get(), v)); }
  void waitFor(UINT64 v) {
    if (fence->GetCompletedValue() >= v) { must(device->GetDeviceRemovedReason()); return; }
    must(fence->SetEventOnCompletion(v, event)); if (WaitForSingleObject(event, 20000) != WAIT_OBJECT_0) throw Failure(DXGI_ERROR_DEVICE_HUNG);
    must(device->GetDeviceRemovedReason());
  }
  /// Einmalige Arbeit ausführen und abwarten
  void once(const std::function<void(ID3D12GraphicsCommandList *)> &f) {
    ComPtr<ID3D12CommandAllocator> a; ComPtr<ID3D12GraphicsCommandList> c; must(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a))); must(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, a.Get(), nullptr, IID_PPV_ARGS(&c)));
    begin(c.Get()); f(c.Get()); must(c->Close()); ID3D12CommandList *l[] = {c.Get()}; queue->ExecuteCommandLists(1, l); UINT64 v; signal(v); waitFor(v);
  }
  void begin(ID3D12GraphicsCommandList *c) { ID3D12DescriptorHeap *h[] = {views.Get()}; c->SetDescriptorHeaps(1, h); c->SetGraphicsRootSignature(root.Get()); c->SetComputeRootSignature(root.Get()); c->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); }

  // ───────── Szenen ─────────
  void makeScene(Scene s) {
    D3D12_CLEAR_VALUE cc{}; cc.Format = HDR; cc.Color[0] = .004f; cc.Color[1] = .005f; cc.Color[2] = .011f; cc.Color[3] = 1;
    hdr = make(texture(HDR, W, H, MIPS, 1, D3D12_RESOURCE_FLAGS(D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)), READ, D3D12_HEAP_TYPE_DEFAULT, &cc);
    D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = HDR; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = MIPS; device->CreateShaderResourceView(hdr.Get(), &sv, view(HdrAll));
    for (UINT i = 0; i < MIPS; i++) {
      sv.Texture2D.MostDetailedMip = i; sv.Texture2D.MipLevels = 1; device->CreateShaderResourceView(hdr.Get(), &sv, view(HdrMip + int(i)));
      D3D12_UNORDERED_ACCESS_VIEW_DESC uv{}; uv.Format = HDR; uv.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; uv.Texture2D.MipSlice = i; device->CreateUnorderedAccessView(hdr.Get(), nullptr, &uv, view(HdrWrite + int(i)));
    }
    D3D12_RENDER_TARGET_VIEW_DESC rv{}; rv.Format = HDR; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; device->CreateRenderTargetView(hdr.Get(), &rv, target(HdrTarget));
    if (s == ShardsScene) {
      D3D12_CLEAR_VALUE dc{}; dc.Format = DEPTH; dc.DepthStencil.Depth = 1;
      msaa = make(texture(HDR, W, H, 1, 4, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_HEAP_TYPE_DEFAULT, &cc); device->CreateRenderTargetView(msaa.Get(), nullptr, target(MsaaTarget));
      depth = make(texture(DEPTH, W, H, 1, 4, D3D12_RESOURCE_FLAGS(D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)), D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_HEAP_TYPE_DEFAULT, &dc); device->CreateDepthStencilView(depth.Get(), nullptr, depths->GetCPUDescriptorHandleForHeapStart());
    }
    if (s == ParticlesScene) {
      particles = make(buffer(UINT64(PARTICLES) * 32, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS), D3D12_RESOURCE_STATE_COMMON); quads = make(buffer(UINT64(PARTICLES) * 24, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS), D3D12_RESOURCE_STATE_COMMON);
      once([&](ID3D12GraphicsCommandList *c) {
        Uniforms u{}; u.count = PARTICLES; c->SetComputeRoot32BitConstants(0, sizeof u / 4, &u, 0);
        D3D12_RESOURCE_BARRIER b[] = {change(particles.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS), change(quads.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_UNORDERED_ACCESS)}; c->ResourceBarrier(2, b);
        c->SetPipelineState(pipes["particle_init"].Get()); c->SetComputeRootUnorderedAccessView(1, particles->GetGPUVirtualAddress()); c->Dispatch((PARTICLES + 255) / 256, 1, 1);
        c->SetPipelineState(pipes["quad_init"].Get()); c->SetComputeRootUnorderedAccessView(1, quads->GetGPUVirtualAddress()); c->Dispatch((PARTICLES + 255) / 256, 1, 1);
        D3D12_RESOURCE_BARRIER e[] = {change(particles.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE), change(quads.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_INDEX_BUFFER)}; c->ResourceBarrier(2, e);
      });
    }
  }

  static Uniforms uniforms(Scene s, float time, float dt) {
    Uniforms u{}; u.time = time; u.dt = dt; u.aspect = float(W) / float(H); const bool sh = s == ShardsScene;
    const float a = time * .22f + .4f, r = sh ? 7.6f : 6.2f, swing = std::sin(a) * (sh ? 1.1f : .7f);
    const V3 eye{std::sin(swing) * r, (sh ? 1.6f : 1.1f) + .7f * std::sin(time * .31f), std::cos(swing) * r}, f = norm(V3{0, sh ? .55f : .05f, 0} - eye), right = norm(cross(f, {0, 1, 0})), up = cross(right, f);
    auto set = [](float *d, V3 v, float w) { d[0] = v.x; d[1] = v.y; d[2] = v.z; d[3] = w; }; set(u.eye, eye, 1); set(u.right, right, 0); set(u.up, up, 0); set(u.fwd, f, 0);
    const float k = 1 / .52f, n = .1f, z = 80, view[16] = {right.x, up.x, -f.x, 0, right.y, up.y, -f.y, 0, right.z, up.z, -f.z, 0, -dot(right, eye), -dot(up, eye), dot(f, eye), 1}, proj[16] = {k / u.aspect, 0, 0, 0, 0, k, 0, 0, 0, 0, z / (n - z), -1, 0, 0, n * z / (n - z), 0};
    for (int c = 0; c < 4; c++) for (int l = 0; l < 4; l++) for (int i = 0; i < 4; i++) u.vp[c * 4 + l] += proj[i * 4 + l] * view[c * 4 + i];      // Spalten zuerst, wie in Metal
    u.count = sh ? SHARDS : PARTICLES; return u;
  }

  void encode(Scene s, ID3D12GraphicsCommandList *c, const Uniforms &u) {
    begin(c); c->SetGraphicsRoot32BitConstants(0, sizeof u / 4, &u, 0); c->SetComputeRoot32BitConstants(0, sizeof u / 4, &u, 0);
    D3D12_VIEWPORT vp{0, 0, float(W), float(H), 0, 1}; D3D12_RECT rc{0, 0, W, H}; c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &rc);
    if (s == ShardsScene) {
      auto rt = target(MsaaTarget), ds = depths->GetCPUDescriptorHandleForHeapStart(); c->DiscardResource(msaa.Get(), nullptr); c->OMSetRenderTargets(1, &rt, FALSE, &ds); c->ClearDepthStencilView(ds, D3D12_CLEAR_FLAG_DEPTH, 1, 0, 0, nullptr);
      c->SetPipelineState(pipes["shard"].Get()); c->DrawInstanced(24, SHARDS, 0, 0); c->SetPipelineState(pipes["sky"].Get()); c->DrawInstanced(3, 1, 0, 0);
      D3D12_RESOURCE_BARRIER b[] = {change(msaa.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE), change(hdr.Get(), READ, D3D12_RESOURCE_STATE_RESOLVE_DEST, 0)}; c->ResourceBarrier(2, b);
      c->ResolveSubresource(hdr.Get(), 0, msaa.Get(), 0, HDR);
      D3D12_RESOURCE_BARRIER e[] = {change(msaa.Get(), D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET), change(hdr.Get(), D3D12_RESOURCE_STATE_RESOLVE_DEST, READ, 0)}; c->ResourceBarrier(2, e);
    } else {
      if (s == ParticlesScene) {
        auto b = change(particles.Get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); c->ResourceBarrier(1, &b);
        c->SetPipelineState(pipes["particle_step"].Get()); c->SetComputeRootUnorderedAccessView(1, particles->GetGPUVirtualAddress()); c->Dispatch((PARTICLES + 255) / 256, 1, 1); std::swap(b.Transition.StateBefore, b.Transition.StateAfter); c->ResourceBarrier(1, &b);
      }
      auto rt = target(HdrTarget); auto b = change(hdr.Get(), READ, D3D12_RESOURCE_STATE_RENDER_TARGET, 0); c->ResourceBarrier(1, &b); c->OMSetRenderTargets(1, &rt, FALSE, nullptr);
      if (s == HallScene) { c->SetPipelineState(pipes["hall"].Get()); c->DrawInstanced(3, 1, 0, 0); }
      else {
        const float clear[4] = {.004f, .005f, .011f, 1}; c->ClearRenderTargetView(rt, clear, 0, nullptr); D3D12_INDEX_BUFFER_VIEW iv{quads->GetGPUVirtualAddress(), PARTICLES * 24, DXGI_FORMAT_R32_UINT};
        c->SetPipelineState(pipes["particle"].Get()); c->SetGraphicsRootShaderResourceView(2, particles->GetGPUVirtualAddress()); c->IASetIndexBuffer(&iv); c->DrawIndexedInstanced(PARTICLES * 6, 1, 0, 0, 0);
      }
      std::swap(b.Transition.StateBefore, b.Transition.StateAfter); c->ResourceBarrier(1, &b);
    }
    // Verkleinerte Bildstufen für das Leuchten
    D3D12_RESOURCE_BARRIER b[MIPS - 1]; for (UINT i = 1; i < MIPS; i++) b[i - 1] = change(hdr.Get(), READ, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, i);
    c->ResourceBarrier(MIPS - 1, b); c->SetPipelineState(pipes["mip_down"].Get());
    for (UINT i = 1; i < MIPS; i++) {
      c->SetComputeRootDescriptorTable(3, viewGpu(HdrMip + int(i) - 1)); c->SetComputeRootDescriptorTable(4, viewGpu(HdrWrite + int(i)));
      c->Dispatch((std::max(1u, UINT(W) >> i) + 7) / 8, (std::max(1u, UINT(H) >> i) + 7) / 8, 1); auto e = change(hdr.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, READ, i); c->ResourceBarrier(1, &e);
    }
  }

  /// Bild formatfüllend und ohne Verzerrung ausgeben (überstehende Ränder werden abgeschnitten)
  void encodePresent(ID3D12GraphicsCommandList *c, int src, double sw, double sh, int dst, int w, int h, bool isHdr) {
    const double k = std::max(w / sw, h / sh); D3D12_VIEWPORT vp{float((w - sw * k) / 2), float((h - sh * k) / 2), float(sw * k), float(sh * k), 0, 1}; D3D12_RECT rc{0, 0, w, h}; auto rt = target(dst);
    Uniforms u{}; u.hdr = isHdr ? 1.f : 0.f; c->SetGraphicsRoot32BitConstants(0, sizeof u / 4, &u, 0); c->SetPipelineState(pipes["present"].Get()); c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &rc);
    c->OMSetRenderTargets(1, &rt, FALSE, nullptr); c->SetGraphicsRootDescriptorTable(3, viewGpu(src)); c->DrawInstanced(3, 1, 0, 0);
  }
  /// Fenstergröße übernehmen. Nur aufrufen, wenn die Grafikkarte gerade nichts mit der Anzeige zu tun hat.
  bool sizeChanged() { std::lock_guard<std::mutex> l(size); return want.cx != have.cx || want.cy != have.cy; }
  void applySize() {
    SIZE s; { std::lock_guard<std::mutex> l(size); s = want; } UINT64 v; signal(v); waitFor(v); for (auto &b : screen) b.Reset();
    must(swap->ResizeBuffers(0, UINT(s.cx), UINT(s.cy), DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT)); have = s; takeBuffers();
  }
  bool displayReady() { return owner->visible && WaitForSingleObject(swapReady, 0) == WAIT_OBJECT_0; }      // Anzeige noch beschäftigt: Bild auslassen, nie warten
  void toScreen(ID3D12GraphicsCommandList *c, int src, double sw, double sh, bool isHdr) {
    const int i = int(swap->GetCurrentBackBufferIndex()); auto b = change(screen[i].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET); c->ResourceBarrier(1, &b);
    encodePresent(c, src, sw, sh, ScreenTarget + i, int(have.cx), int(have.cy), isHdr); std::swap(b.Transition.StateBefore, b.Transition.StateAfter); c->ResourceBarrier(1, &b);
  }

  // ───────── Messung ─────────
  struct FrameSlot { ComPtr<ID3D12CommandAllocator> a; ComPtr<ID3D12GraphicsCommandList> c; UINT64 done = 0; };
  void frameDone(double end, double from, double seconds) {
    if (end < from) return;
    std::lock_guard<std::mutex> l(m); ends.push_back(end); if (ends.size() < 2) return;
    size_t i = ends.size() - 1; while (i > 0 && end - ends[i - 1] < .25) i--; if (i == ends.size() - 1) i--;
    const double n = double(ends.size() - 1 - i), dt = end - ends[i], total = end - ends[0];
    now = {dt > 0 ? n / dt : 0, total > 0 ? double(ends.size() - 1) / total : 0, n > 0 ? dt / n * 1000 : 0, std::min(1.0, total / seconds), total, int(ends.size())};
  }

  void measure(Scene s, double seconds, const fs::path &snapshot) {
    makeScene(s);
    ComPtr<ID3D12QueryHeap> q; D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, SLOTS, 0}; must(device->CreateQueryHeap(&qd, IID_PPV_ARGS(&q)));
    auto back = make(buffer(SLOTS * 8), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_HEAP_TYPE_READBACK); UINT64 freq = 0, gpu0 = 0, cpu0 = 0; must(queue->GetTimestampFrequency(&freq)); must(queue->GetClockCalibration(&gpu0, &cpu0));
    LARGE_INTEGER qpf; QueryPerformanceFrequency(&qpf); const double cpuBase = double(cpu0) / double(qpf.QuadPart);
    FrameSlot slot[SLOTS]; for (auto &f : slot) { must(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&f.a))); must(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, f.a.Get(), nullptr, IID_PPV_ARGS(&f.c))); must(f.c->Close()); }

    // Jede Testdauer zeigt denselben 10-Sekunden-Ablauf (gestreckt oder gerafft), sonst wären „Kurz“ und „Gründlich“ nicht vergleichbar.
    // Der Dauertest wiederholt ihn in identischen Schleifen.
    const double warmup = .6; const bool looping = seconds > 60; const double speed = looping ? 1 : SCENE / seconds, start = ::seconds(); double lastScene = 0, lastShown = 0;
    auto finish = [&](FrameSlot &f, int i) {      // Endzeitpunkt des Bildes laut Uhr der Grafikkarte
      if (!f.done) return; waitFor(f.done); f.done = 0; UINT64 *t = nullptr; D3D12_RANGE r{SIZE_T(i) * 8, SIZE_T(i) * 8 + 8}, none{0, 0}; must(back->Map(0, &r, reinterpret_cast<void **>(&t))); const UINT64 v = t[i]; back->Unmap(0, &none);
      frameDone(cpuBase + double(int64_t(v - gpu0)) / double(freq), start + warmup, seconds);
    };
    int n = 0;
    for (;; n++) {
      const double t0 = ::seconds(), t = t0 - start; if (t >= warmup + seconds || stop) break;
      const int i = n % SLOTS; FrameSlot &f = slot[i]; finish(f, i); must(f.a->Reset()); must(f.c->Reset(f.a.Get(), nullptr));
      const double run = std::max(0.0, t - warmup) * speed, at = looping ? std::fmod(run, SCENE) : run; const Uniforms u = uniforms(s, float(at), float(std::max(0.0, run - lastScene))); lastScene = run;
      if (sizeChanged()) applySize();
      encode(s, f.c.Get(), u);
      const bool show = t0 - lastShown >= 1.0 / 61 && displayReady(); if (show) { lastShown = t0; toScreen(f.c.Get(), HdrAll, W, H, true); }
      f.c->EndQuery(q.Get(), D3D12_QUERY_TYPE_TIMESTAMP, UINT(i)); f.c->ResolveQueryData(q.Get(), D3D12_QUERY_TYPE_TIMESTAMP, UINT(i), 1, back.Get(), UINT64(i) * 8); must(f.c->Close());
      ID3D12CommandList *l[] = {f.c.Get()}; queue->ExecuteCommandLists(1, l); if (show) must(swap->Present(0, 0)); signal(f.done);
    }
    for (int k = 0; k < SLOTS; k++) finish(slot[(n + k) % SLOTS], (n + k) % SLOTS);
    if (!snapshot.empty()) save(snapshot);
  }

  void save(const fs::path &file) {
    constexpr int w = 1280, h = 720; auto t = make(texture(SCREEN, w, h, 1, 1, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET), D3D12_RESOURCE_STATE_RENDER_TARGET); device->CreateRenderTargetView(t.Get(), nullptr, target(ShotTarget));
    auto d = t->GetDesc(); D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{}; UINT64 total = 0; device->GetCopyableFootprints(&d, 0, 1, 0, &fp, nullptr, nullptr, &total); auto back = make(buffer(total), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_HEAP_TYPE_READBACK);
    once([&](ID3D12GraphicsCommandList *c) {
      encodePresent(c, HdrAll, W, H, ShotTarget, w, h, true); auto b = change(t.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE); c->ResourceBarrier(1, &b);
      D3D12_TEXTURE_COPY_LOCATION to{}, from{}; to.pResource = back.Get(); to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; to.PlacedFootprint = fp; from.pResource = t.Get(); from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; c->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    });
    BYTE *p = nullptr; must(back->Map(0, nullptr, reinterpret_cast<void **>(&p)));
    ComPtr<IWICImagingFactory> wic; ComPtr<IWICStream> st; ComPtr<IWICBitmapEncoder> en; ComPtr<IWICBitmapFrameEncode> fr; WICPixelFormatGUID px = GUID_WICPixelFormat32bppBGR;
    must(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))); must(wic->CreateStream(&st)); must(st->InitializeFromFilename(file.c_str(), GENERIC_WRITE)); must(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &en));
    must(en->Initialize(st.Get(), WICBitmapEncoderNoCache)); must(en->CreateNewFrame(&fr, nullptr)); must(fr->Initialize(nullptr)); must(fr->SetSize(w, h)); must(fr->SetPixelFormat(&px));
    ComPtr<IWICBitmap> bm; must(wic->CreateBitmapFromMemory(w, h, GUID_WICPixelFormat32bppBGR, fp.Footprint.RowPitch, fp.Footprint.RowPitch * h, p, &bm)); must(fr->WriteSource(bm.Get(), nullptr)); must(fr->Commit()); must(en->Commit()); back->Unmap(0, nullptr);
  }

  // ───────── Bilder der CPU-Tests ─────────
  void frameLoop() {
    std::vector<uint8_t> px(size_t(FW * FH * 4)); ComPtr<ID3D12Resource> pic, up; ComPtr<ID3D12Device> made;
    while (true) {
      Frame f; { std::lock_guard<std::mutex> l(frames); f = provider; if (!f) { showing = false; return; } }
      if (owner->visible && f(px.data(), FW, FH)) {
        std::lock_guard<std::mutex> g(gpu);
        try {
          if (!device) throw Failure(E_FAIL);
          if (made != device) {
            pic = make(texture(DXGI_FORMAT_R8G8B8A8_UNORM, FW, FH, 1, 1, D3D12_RESOURCE_FLAG_NONE), READ); up = make(buffer(UINT64(FW * 4) * FH), D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_HEAP_TYPE_UPLOAD); made = device;      // 3840 Byte je Zeile sind durch 256 teilbar
            D3D12_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sv.Texture2D.MipLevels = 1; device->CreateShaderResourceView(pic.Get(), &sv, view(Picture));
          }
          if (sizeChanged()) applySize();
          if (displayReady()) {
            void *p = nullptr; D3D12_RANGE none{0, 0}; must(up->Map(0, &none, &p)); memcpy(p, px.data(), px.size()); up->Unmap(0, nullptr);
            once([&](ID3D12GraphicsCommandList *c) {
              auto b = change(pic.Get(), READ, D3D12_RESOURCE_STATE_COPY_DEST); c->ResourceBarrier(1, &b); D3D12_TEXTURE_COPY_LOCATION to{}, from{}; to.pResource = pic.Get(); to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
              from.pResource = up.Get(); from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; from.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, FW, FH, 1, FW * 4}; c->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
              std::swap(b.Transition.StateBefore, b.Transition.StateAfter); c->ResourceBarrier(1, &b); toScreen(c, Picture, FW, FH, false);
            });
            must(swap->Present(0, 0));
          }
        } catch (const Failure &) { std::lock_guard<std::mutex> l(frames); provider = nullptr; showing = false; return; }      // Anzeige ist nur Beiwerk, der CPU-Test läuft weiter
      }
      Sleep(33);
    }
  }
};

bool Stage::isScene(const std::string &id) { return SCENES.count(id) > 0; }
Stage::Stage() : d(std::make_unique<Impl>()) { d->owner = this; d->create(); }
Stage::~Stage() = default;
std::string Stage::setupError() const { return d->error; }
std::string Stage::gpuName() const { return d->name.empty() ? "Keine Grafikeinheit" : d->name; }
json Stage::gpu() const { json r = d->card; r["gpu"] = gpuName(); return r; }
ComPtr<IUnknown> Stage::swapchain() { ComPtr<IUnknown> u; if (d->swap) d->swap.As(&u); return u; }
SIZE Stage::displaySize(int w, int h) { const double k = std::sqrt(DISPLAY_PIXELS / (std::max(1, w) * double(std::max(1, h)))); return {std::max(1L, std::lround(w * k)), std::max(1L, std::lround(h * k))}; }
void Stage::resize(int w, int h) { std::lock_guard<std::mutex> l(d->size); d->want = displaySize(w, h); }
void Stage::cancel() { d->stop = true; }
GpuLive Stage::live() { std::lock_guard<std::mutex> l(d->m); return d->now; }

GpuResult Stage::run(const std::string &id, double seconds, const fs::path &snapshot) {
  GpuResult r; auto s = SCENES.find(id); if (s == SCENES.end()) { r.error = "Unbekannte Szene."; return r; }
  std::lock_guard<std::mutex> g(d->gpu); { std::lock_guard<std::mutex> l(d->m); d->now = {}; d->ends.clear(); d->ends.reserve(size_t(seconds * 2000)); } d->stop = false;
  if (!d->device) { r.error = d->error.empty() ? "Keine Grafikeinheit." : d->error; return r; }
  try { d->measure(s->second, seconds, snapshot); d->dropScene(); }
  catch (const Failure &f) {
    const HRESULT why = d->device ? d->device->GetDeviceRemovedReason() : S_OK;
    if (f.hr == E_OUTOFMEMORY) r.error = "Zu wenig Grafikspeicher für diese Szene.";
    else if (FAILED(why) || f.hr == DXGI_ERROR_DEVICE_HUNG) r.error = "Der Grafiktreiber wurde während des Tests neu gestartet. Meist ist die Grafikkarte für diese Szene zu langsam, übertaktet oder der Treiber veraltet.";
    else r.error = std::string("Die Grafikeinheit meldet einen Fehler: ") + f.what();
    if (FAILED(why) || f.hr == DXGI_ERROR_DEVICE_HUNG) d->rebuild(); else { try { UINT64 v; d->signal(v); d->waitFor(v); } catch (const Failure &) {} d->dropScene(); }
  }
  std::vector<double> e; { std::lock_guard<std::mutex> l(d->m); e = d->ends; } r.cancelled = d->stop;
  if (e.size() <= 2) { if (!r.cancelled && r.error.empty()) r.error = "Es konnten keine Bilder gemessen werden."; return r; }
  std::vector<double> ms; ms.reserve(e.size()); for (size_t i = 1; i < e.size(); i++) ms.push_back(std::max(1e-5, e[i] - e[i - 1]));
  const double total = e.back() - e.front(); r.frames = int(ms.size()); r.elapsed = total; r.fps = double(ms.size()) / total;
  std::sort(ms.begin(), ms.end(), std::greater<>()); const size_t worst = std::max<size_t>(1, ms.size() / 100); double sum = 0; for (size_t i = 0; i < worst; i++) sum += ms[i]; r.low1 = double(worst) / sum;
  double lo = INFINITY, hi = 0;      // niedrigster und höchster Wert über halbe Sekunden
  for (size_t i = 0; i + 1 < e.size();) { size_t j = i; while (j + 1 < e.size() && e[j] - e[i] < .5) j++; const double t = e[j] - e[i]; if (t >= .4) { const double f = double(j - i) / t; lo = std::min(lo, f); hi = std::max(hi, f); } i = j; }
  r.minFps = std::isfinite(lo) ? lo : r.fps; r.maxFps = std::max(hi, r.fps); return r;
}

void Stage::showFrames(Frame f) {
  std::lock_guard<std::mutex> l(d->frames); d->provider = std::move(f); if (d->showing) return; d->showing = true;
  background([this] { d->frameLoop(); });
}
void Stage::stopFrames() { std::lock_guard<std::mutex> l(d->frames); d->provider = nullptr; }
