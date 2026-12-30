// Benchly für Windows: Fenster, Web-Oberfläche und Brücke zwischen beiden. Entspricht macos/main.swift.
// Unten liegt die Direct3D-Bühne, darüber die durchsichtige Oberfläche. Beides setzt DirectComposition zusammen.
#include "Benchly.h"
#include "Assets.h"
#include "version.h"
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>
#include <d2d1.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <uiautomation.h>
#include <windowsx.h>
#include <wrl.h>
#include <algorithm>

using Microsoft::WRL::Callback;
namespace {
constexpr const wchar_t *kHost = L"https://benchly.example/"; constexpr COLORREF kBackground = RGB(0x0b, 0x0d, 0x13);
constexpr const char *kRuntime = "https://go.microsoft.com/fwlink/p/?LinkId=2124703";      // Installationsprogramm der WebView2-Laufzeit von Microsoft

/// Bildet die Schnittstelle nach, die WKWebView auf dem Mac mitbringt. bridge.js und der Updater bleiben dadurch gleich.
constexpr const char *kBridge = R"js((() => {
  const w = window, c = w.chrome.webview, wait = new Map(); let n = 0;
  const handlers = { benchly: { postMessage: body => new Promise((ok, no) => { const id = ++n; wait.set(id, [ok, no]); c.postMessage({ name: 'benchly', id, body }); }) } };
  if (!w.__BENCHLY_WINDOW__) for (const name of ['nativeCheckUpdate', 'nativePerformUpdate', 'nativeInstallLocalDMG', 'nativeOpenURL']) handlers[name] = { postMessage: body => c.postMessage({ name, body }) };
  w.webkit = { messageHandlers: handlers };
  c.addEventListener('message', ({ data: d }) => {
    if (d.id) { const p = wait.get(d.id); wait.delete(d.id); if (p) 'error' in d ? p[1](new Error(d.error)) : p[0](d.value); }
    else if (d.event) { if (w.Bridge) w.Bridge.emit(d.event, d.data); }
    else if (d.update) { const u = w.UpdateFeature; if (u && u[d.update]) u[d.update](d.data); }
    else if (d.quit) w.dispatchEvent(new Event('pagehide'));
  });
})();)js";

void open(HWND h, const std::wstring &what, const wchar_t *args = nullptr) { ShellExecuteW(h, nullptr, what.c_str(), args, nullptr, SW_SHOWNORMAL); }
void after(DWORD ms, std::function<void()> f) { background([ms, f = std::move(f)] { Sleep(ms); onMain(f); }); }
std::wstring mime(const std::string &path) {
  const std::string e = path.substr(path.rfind('.') + 1); static const std::map<std::string, const wchar_t *> t = {{"html", L"text/html; charset=utf-8"}, {"js", L"text/javascript; charset=utf-8"}, {"css", L"text/css; charset=utf-8"}, {"svg", L"image/svg+xml"}, {"png", L"image/png"}};
  auto i = t.find(e); return i == t.end() ? L"application/octet-stream" : i->second;
}

/// Ein Fenster mit Web-Oberfläche
struct View {
  HWND hwnd = nullptr; bool results = false, tracking = false; int minW = 0, minH = 0; HCURSOR cursor = nullptr;
  ComPtr<IDCompositionTarget> target; ComPtr<IDCompositionVisual> root, stage, page;
  ComPtr<ICoreWebView2CompositionController> input; ComPtr<ICoreWebView2Controller> control; ComPtr<ICoreWebView2> web;
  void post(const json &j) { if (web) web->PostWebMessageAsJson(wide(dump(j)).c_str()); }
  void emit(const char *event, const json &data) { post({{"event", event}, {"data", data}}); }
  SIZE size() const { RECT r{}; GetClientRect(hwnd, &r); return {r.right, r.bottom}; }
};
using ViewPtr = std::shared_ptr<View>;

class App {
public:
  Storage storage; Stage stage; BenchRunner runner{stage, storage}; SystemMonitor monitor; Sensors sensors; ProcessMonitor processes; UpdateManager updater; const bool prototype;
  App(bool proto) : updater(storage.dir, BENCHLY_VERSION, proto), prototype(proto) {}
  int run();
private:
  ViewPtr main, results; json filter = json::object(); ComPtr<ICoreWebView2Environment> env; ComPtr<IDCompositionDevice> dcomp; SerialQueue monitorQueue, processQueue, iconQueue; fs::path webData; HANDLE browser = nullptr; bool ready = false;
  bool closing = false, full = false, fullByUs = false; std::atomic<bool> tracking{false};      // Live-Werte: Sensoren nur lesen, solange die Oberfläche sie braucht. Benchmarks bleiben ungestört.
  WINDOWPLACEMENT before{}; std::optional<DriveCounters> driveStart; const fs::path driveHome = Drives::rootOf(exePath());

  const wchar_t *title() const { return prototype ? L"Benchly Prototyp" : L"Benchly"; }
  static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l);
  ViewPtr of(HWND h) const { return main && main->hwnd == h ? main : results && results->hwnd == h ? results : nullptr; }
  ViewPtr makeWindow(const wchar_t *name, bool isResults, int w, int h, int minW, int minH);
  bool makeWeb(const ViewPtr &v); void prepare(const ViewPtr &v, const json &boot); void layout(View &v); void attachStage();
  json bootInfo(); void message(const ViewPtr &v, const json &m); void command(const ViewPtr &v, const std::string &cmd, const json &a, Reply reply);
  bool mouse(View &v, UINT m, WPARAM w, LPARAM l); bool shortcut(UINT key, bool ctrl); void metrics();
  void openResults(const json *f); void resultsChanged(const ViewPtr &except); void setFull(bool on); void fullscreen(bool on, std::function<void()> done); void shutdown(); void finish(); void setVisible(View &v, bool on);
  void fail(const std::wstring &text) { MessageBoxW(main ? main->hwnd : nullptr, text.c_str(), title(), MB_ICONERROR | MB_OK); }
};
App *gApp = nullptr; HANDLE gSingle = nullptr;      // Sperre gegen zwei Kopien mit demselben Datenordner

// ───────── Fenster ─────────
ViewPtr App::makeWindow(const wchar_t *name, bool isResults, int w, int h, int minW, int minH) {
  auto v = std::make_shared<View>(); v->results = isResults; v->minW = minW; v->minH = minH;
  const HINSTANCE inst = GetModuleHandleW(nullptr); const wchar_t *cls = L"BenchlyFenster"; static const ATOM made = [&] { WNDCLASSEXW c{}; c.cbSize = sizeof c; c.lpfnWndProc = proc; c.hInstance = inst; c.hCursor = LoadCursorW(nullptr, IDC_ARROW); c.hbrBackground = CreateSolidBrush(kBackground); c.lpszClassName = cls; c.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1)); return RegisterClassExW(&c); }();
  (void)made; const POINT at = [] { POINT p; GetCursorPos(&p); return p; }(); const HMONITOR mon = !isResults || !main ? MonitorFromPoint(at, MONITOR_DEFAULTTOPRIMARY) : MonitorFromWindow(main->hwnd, MONITOR_DEFAULTTONEAREST); MONITORINFO mi{}; mi.cbSize = sizeof mi; GetMonitorInfoW(mon, &mi); const RECT a = mi.rcWork;
  v->hwnd = CreateWindowExW(0, cls, name, WS_OVERLAPPEDWINDOW, a.left, a.top, 100, 100, nullptr, nullptr, inst, nullptr); (isResults ? results : main) = v;
  const UINT dpi = GetDpiForWindow(v->hwnd); RECT r{0, 0, MulDiv(w, int(dpi), 96), MulDiv(h, int(dpi), 96)}; AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
  const int ww = std::min<int>(r.right - r.left, a.right - a.left), hh = std::min<int>(r.bottom - r.top, a.bottom - a.top); SetWindowPos(v->hwnd, nullptr, a.left + (a.right - a.left - ww) / 2, a.top + (a.bottom - a.top - hh) / 2, ww, hh, SWP_NOZORDER | SWP_NOACTIVATE);
  const BOOL dark = TRUE; const COLORREF text = RGB(0xe9, 0xec, 0xf5); DwmSetWindowAttribute(v->hwnd, 20, &dark, sizeof dark); DwmSetWindowAttribute(v->hwnd, 35, &kBackground, sizeof kBackground); DwmSetWindowAttribute(v->hwnd, 36, &text, sizeof text);      // dunkle Titelleiste; die Farben kennt erst Windows 11
  if (SUCCEEDED(dcomp->CreateTargetForHwnd(v->hwnd, TRUE, &v->target)) && SUCCEEDED(dcomp->CreateVisual(&v->root)) && SUCCEEDED(dcomp->CreateVisual(&v->page))) {
    if (!isResults) { dcomp->CreateVisual(&v->stage); v->root->AddVisual(v->stage.Get(), FALSE, nullptr); }
    v->root->AddVisual(v->page.Get(), TRUE, v->stage.Get()); v->target->SetRoot(v->root.Get());
  }
  layout(*v); return v;
}

void App::attachStage() { if (main && main->stage) { auto s = stage.swapchain(); main->stage->SetContent(s.Get()); main->stage->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR); dcomp->Commit(); } }

/// Die Anzeige hat immer gleich viele Bildpunkte, egal ob Fenster, Vollbild oder 5K-Monitor. Auf Fenstergröße gebracht wird sie erst beim Zusammensetzen.
void App::layout(View &v) {
  const SIZE s = v.size(); if (s.cx <= 0 || s.cy <= 0) return;
  if (v.stage) { const SIZE d = Stage::displaySize(s.cx, s.cy); stage.resize(s.cx, s.cy); v.stage->SetTransform(D2D1::Matrix3x2F::Scale(float(s.cx) / float(d.cx), float(s.cy) / float(d.cy))); }
  if (v.control) v.control->put_Bounds({0, 0, s.cx, s.cy});
  dcomp->Commit();
}

void App::setVisible(View &v, bool on) {
  if (v.control) v.control->put_IsVisible(on); if (v.results || stage.visible == on) return;
  stage.visible = on; v.emit("visibility", {{"visible", on}});
}

/// Randloses Vollbild
void App::setFull(bool on) {
  if (on == full) return; full = on; const HWND h = main->hwnd; const LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
  if (on) {
    before.length = sizeof before; GetWindowPlacement(h, &before); MONITORINFO mi{}; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi); const RECT r = mi.rcMonitor;
    SetWindowLongPtrW(h, GWL_STYLE, style & ~LONG_PTR(WS_OVERLAPPEDWINDOW)); SetWindowPos(h, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
  } else { SetWindowLongPtrW(h, GWL_STYLE, style | WS_OVERLAPPEDWINDOW); SetWindowPlacement(h, &before); SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER); }
}
/// Schaltet für Tests auf Vollbild und danach zurück. War das Fenster vorher schon im Vollbild, bleibt es dabei.
void App::fullscreen(bool on, std::function<void()> done) {
  if (on) { if (IsIconic(main->hwnd)) ShowWindow(main->hwnd, SW_RESTORE); SetForegroundWindow(main->hwnd); if (full) return done(); fullByUs = true; }
  else { const bool ours = fullByUs; fullByUs = false; if (!ours || !full) return done(); }
  setFull(on); after(500, std::move(done));      // Umschalten und neu Zeichnen sollen nicht mitgemessen werden
}

bool App::shortcut(UINT key, bool ctrl) {
  if (key == VK_F11) { if (!runner.running()) { fullByUs = false; setFull(!full); } return true; }
  if (ctrl && key == 'U') { main->post({{"update", "check"}, {"data", {{"manual", true}}}}); return true; }
  if (ctrl && key == 'E') { openResults(nullptr); return true; }
  return false;
}

/// Im Composition-Modus bekommt die Web-Oberfläche Mauseingaben nur über das Fenster
bool App::mouse(View &v, UINT m, WPARAM w, LPARAM l) {
  if (!v.input) return false; if (m == WM_MOUSELEAVE) { v.tracking = false; v.input->SendMouseInput(COREWEBVIEW2_MOUSE_EVENT_KIND_LEAVE, COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_NONE, 0, {0, 0}); return true; }
  POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; const bool wheel = m == WM_MOUSEWHEEL || m == WM_MOUSEHWHEEL, x = m == WM_XBUTTONDOWN || m == WM_XBUTTONUP || m == WM_XBUTTONDBLCLK; if (wheel) ScreenToClient(v.hwnd, &p);
  if (!v.tracking) { TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, v.hwnd, 0}; v.tracking = TrackMouseEvent(&t); }
  const DWORD data = wheel ? DWORD(GET_WHEEL_DELTA_WPARAM(w)) : x ? GET_XBUTTON_WPARAM(w) : 0;
  if (m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN || m == WM_MBUTTONDOWN || m == WM_XBUTTONDOWN) { if (GetCapture() != v.hwnd) SetCapture(v.hwnd); }
  else if ((m == WM_LBUTTONUP || m == WM_RBUTTONUP || m == WM_MBUTTONUP || m == WM_XBUTTONUP) && GetCapture() == v.hwnd && !(GET_KEYSTATE_WPARAM(w) & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON | MK_XBUTTON1 | MK_XBUTTON2))) ReleaseCapture();
  v.input->SendMouseInput(COREWEBVIEW2_MOUSE_EVENT_KIND(m), COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS(GET_KEYSTATE_WPARAM(w)), data, p); return true;      // Nummern der Ereignisse entsprechen den Windows-Nachrichten
}

LRESULT CALLBACK App::proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  App &a = *gApp; const ViewPtr v = a.of(h); if (!v) return DefWindowProcW(h, m, w, l);
  if (((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_MOUSELEAVE) && a.mouse(*v, m, w, l)) return 0;
  switch (m) {
    case WM_SIZE: if (w == SIZE_MINIMIZED) a.setVisible(*v, false); else { a.setVisible(*v, true); a.layout(*v); } return 0;
    case WM_MOVE: case WM_MOVING: if (v->control) v->control->NotifyParentWindowPositionChanged(); break;
    case WM_SETFOCUS: if (v->control) v->control->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT && v->cursor) { SetCursor(v->cursor); return TRUE; } break;
    case WM_GETMINMAXINFO: { const UINT dpi = GetDpiForWindow(h); auto *i = reinterpret_cast<MINMAXINFO *>(l); i->ptMinTrackSize = {MulDiv(v->minW, int(dpi), 96), MulDiv(v->minH, int(dpi), 96)}; return 0; }
    case WM_DPICHANGED: { const RECT *r = reinterpret_cast<RECT *>(l); SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_KEYDOWN: if (a.shortcut(UINT(w), GetKeyState(VK_CONTROL) < 0)) return 0; break;
    case WM_GETOBJECT: if (DWORD(l) == DWORD(UiaRootObjectId) && v->input) {      // Bildschirmleser
      ComPtr<ICoreWebView2CompositionController2> c; ComPtr<IUnknown> u; ComPtr<IRawElementProviderSimple> p; if (SUCCEEDED(v->input.As(&c)) && SUCCEEDED(c->get_AutomationProvider(&u)) && u && SUCCEEDED(u.As(&p))) return UiaReturnRawElementProvider(h, w, l, p.Get());
    } break;
    case WM_CLOSE: if (v->results) { if (v->control) v->control->Close(); a.results = nullptr; DestroyWindow(h); } else a.shutdown(); return 0;
    case WM_ENDSESSION: if (w) { a.runner.cancel(); for (int i = 0; i < 40 && a.runner.running(); i++) Sleep(50); a.runner.cleanup(); } return 0;      // Abmelden: Testdatei nicht liegen lassen
  }
  return DefWindowProcW(h, m, w, l);
}

// ───────── Web-Oberfläche ─────────
json App::bootInfo() {
  return {{"settings", storage.settings()}, {"machine", SystemMonitor::machine(stage.gpuName())}, {"portable", storage.portable}, {"translocated", false}, {"prototype", prototype}, {"build", std::string(resource(2))}, {"dataDir", utf8(storage.dir)}, {"homeDrive", Drives::describe(driveHome)}, {"gpuError", stage.setupError()}};
}

bool App::makeWeb(const ViewPtr &v) {
  ComPtr<ICoreWebView2Environment10> e; ComPtr<ICoreWebView2ControllerOptions> o; if (FAILED(env.As(&e)) || FAILED(e->CreateCoreWebView2ControllerOptions(&o))) return false;
  o->put_IsInPrivateModeEnabled(TRUE);      // keine Spuren auf fremden Rechnern; Einstellungen liegen in Benchly-Daten
  return SUCCEEDED(e->CreateCoreWebView2CompositionControllerWithOptions(v->hwnd, o.Get(), Callback<ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler>([this, v, boot = bootInfo()](HRESULT hr, ICoreWebView2CompositionController *c) {
    if (closing || !IsWindow(v->hwnd)) return S_OK; if (FAILED(hr) || !c) { fail(L"Die Oberfläche konnte nicht gestartet werden.\n\n" + wide(errorText(DWORD(hr)))); if (!v->results) shutdown(); return S_OK; }
    v->input = c; v->input.As(&v->control); v->control->get_CoreWebView2(&v->web); prepare(v, boot); return S_OK;
  }).Get()));
}

void App::prepare(const ViewPtr &v, const json &boot) {
  std::weak_ptr<View> weak = v; EventRegistrationToken t; v->input->put_RootVisualTarget(v->page.Get());
  ComPtr<ICoreWebView2Controller2> c2; if (SUCCEEDED(v->control.As(&c2))) c2->put_DefaultBackgroundColor({0, 0, 0, 0}); ComPtr<ICoreWebView2Controller4> c4; if (SUCCEEDED(v->control.As(&c4))) c4->put_AllowExternalDrop(FALSE);
  ComPtr<ICoreWebView2Settings> s; v->web->get_Settings(&s); s->put_AreDefaultContextMenusEnabled(prototype); s->put_AreDevToolsEnabled(prototype); s->put_IsStatusBarEnabled(FALSE); s->put_IsZoomControlEnabled(FALSE); s->put_AreDefaultScriptDialogsEnabled(FALSE); s->put_IsBuiltInErrorPageEnabled(FALSE); s->put_AreHostObjectsAllowed(FALSE);
  ComPtr<ICoreWebView2Settings8> s8; if (SUCCEEDED(s.As(&s8))) { s8->put_AreBrowserAcceleratorKeysEnabled(prototype); s8->put_IsGeneralAutofillEnabled(FALSE); s8->put_IsPasswordAutosaveEnabled(FALSE); s8->put_IsPinchZoomEnabled(FALSE); s8->put_IsSwipeNavigationEnabled(FALSE); s8->put_IsReputationCheckingRequired(FALSE); }

  v->input->add_CursorChanged(Callback<ICoreWebView2CursorChangedEventHandler>([weak](ICoreWebView2CompositionController *c, IUnknown *) { if (auto v = weak.lock()) { HCURSOR x = nullptr; if (SUCCEEDED(c->get_Cursor(&x))) v->cursor = x; POINT p; GetCursorPos(&p); if (WindowFromPoint(p) == v->hwnd && ScreenToClient(v->hwnd, &p)) { const SIZE z = v->size(); if (p.x >= 0 && p.y >= 0 && p.x < z.cx && p.y < z.cy) SetCursor(x); } } return S_OK; }).Get(), &t);
  v->control->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>([this](ICoreWebView2Controller *, ICoreWebView2AcceleratorKeyPressedEventArgs *e) {
    COREWEBVIEW2_KEY_EVENT_KIND k; UINT key = 0; e->get_KeyEventKind(&k); e->get_VirtualKey(&key); if (k == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && (key == VK_F11 || ((key == 'U' || key == 'E') && GetKeyState(VK_CONTROL) < 0))) { e->put_Handled(TRUE); const bool ctrl = key != VK_F11; onMain([this, key, ctrl] { shortcut(key, ctrl); }); } return S_OK;
  }).Get(), &t);
  // Die Seite kommt vollständig aus der exe, alles andere wird abgelehnt
  v->web->AddWebResourceRequestedFilter((std::wstring(kHost) + L"*").c_str(), COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
  v->web->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>([this](ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *e) {
    ComPtr<ICoreWebView2WebResourceRequest> q; ComPtr<ICoreWebView2WebResourceResponse> r; wchar_t *u = nullptr; e->get_Request(&q); q->get_Uri(&u); std::string path = utf8(std::wstring(u).substr(wcslen(kHost))); CoTaskMemFree(u); path = path.substr(0, path.find_first_of("?#")); const auto d = asset("app/" + path);
    if (d.empty()) { const bool icon = path == "favicon.ico"; env->CreateWebResourceResponse(nullptr, icon ? 204 : 404, icon ? L"No Content" : L"Not Found", L"", &r); }      // nach einem Seitensymbol fragt WebView2 von selbst
    else { ComPtr<IStream> st; st.Attach(SHCreateMemStream(reinterpret_cast<const BYTE *>(d.data()), UINT(d.size()))); env->CreateWebResourceResponse(st.Get(), 200, L"OK", (L"Content-Type: " + mime(path) + L"\r\nCache-Control: no-store").c_str(), &r); }
    e->put_Response(r.Get()); return S_OK;
  }).Get(), &t);
  v->web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>([](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *e) { wchar_t *u = nullptr; e->get_Uri(&u); if (!startsWith(u, kHost)) e->put_Cancel(TRUE); CoTaskMemFree(u); return S_OK; }).Get(), &t);
  v->web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>([](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *e) { return e->put_Handled(TRUE); }).Get(), &t);
  v->web->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>([](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *e) { return e->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY); }).Get(), &t);
  v->web->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>([this, weak](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *e) {
    COREWEBVIEW2_PROCESS_FAILED_KIND k; e->get_ProcessFailedKind(&k); if (closing) return S_OK;
    if (k == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED) onMain([this, weak] { runner.cancel(); if (auto v = weak.lock()) v->web->Reload(); });
    else if (k == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED) onMain([this] { if (closing) return; runner.cancel(); fail(L"Die Oberfläche wurde unerwartet beendet. Bitte starte Benchly neu."); shutdown(); });
    return S_OK;
  }).Get(), &t);
  // Erst nach dem Ereignis bearbeiten: Dateidialoge innerhalb davon würden die Oberfläche blockieren
  v->web->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>([this, weak](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *e) {
    wchar_t *u = nullptr, *j = nullptr; e->get_Source(&u); if (startsWith(u, kHost) && SUCCEEDED(e->get_WebMessageAsJson(&j))) { json m = json::parse(utf8(j), nullptr, false); onMain([this, weak, m] { if (auto v = weak.lock(); v && m.is_object()) message(v, m); }); }
    CoTaskMemFree(u); CoTaskMemFree(j); return S_OK;
  }).Get(), &t);

  std::string js = "window.__UF_NATIVE__ = true; window.__UF_VERSION__ = " + dump(BENCHLY_VERSION) + "; window.__BENCHLY__ = " + dump(boot) + ";"; if (v->results) js += "window.__BENCHLY_WINDOW__ = 'results'; window.__BENCHLY_FILTER__ = " + dump(filter) + ";";
  layout(*v); UINT32 pid = 0; if (!browser && SUCCEEDED(v->web->get_BrowserProcessId(&pid))) browser = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
  v->web->AddScriptToExecuteOnDocumentCreated(wide(js + kBridge).c_str(), Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>([weak](HRESULT, const wchar_t *) { if (auto v = weak.lock()) { v->web->Navigate((std::wstring(kHost) + L"index.html").c_str()); if (GetFocus() == v->hwnd) v->control->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); } return S_OK; }).Get());
}

// ───────── Eigenes Fenster „Alle Ergebnisse“, öffnet sich nur über „Mehr anzeigen“ oder Strg+E ─────────
void App::openResults(const json *f) {
  json clean = json::object(); if (f && f->is_object()) for (auto &[k, x] : f->items()) if (x.is_string()) clean[k] = x;
  if (results) { if (f) results->emit("resultsFilter", clean); if (IsIconic(results->hwnd)) ShowWindow(results->hwnd, SW_RESTORE); SetForegroundWindow(results->hwnd); return; }
  filter = clean; const ViewPtr v = makeWindow(L"Alle Ergebnisse", true, 1440, 880, 900, 560); ShowWindow(v->hwnd, SW_SHOWNORMAL); if (!makeWeb(v)) fail(L"Das Ergebnisfenster konnte nicht geöffnet werden.");
}
/// Dem jeweils anderen Fenster mitteilen, dass sich Ergebnisse geändert haben
void App::resultsChanged(const ViewPtr &except) { for (auto &v : {main, results}) if (v && v != except) v->emit("resultsChanged", json::object()); }

// ───────── Befehle aus der Oberfläche ─────────
void App::message(const ViewPtr &v, const json &m) {
  if (!ready && !v->results) { ready = true; after(1200, [this] { updater.launchChecks(); }); }      // erst wenn die Seite läuft, sonst ginge die Erfolgsmeldung nach einem Update verloren
  const std::string name = str(m, "name"); const json body = m.contains("body") ? m["body"] : json(); if (name != "benchly") { if (!v->results) updater.handle(name, body); return; }
  const int id = int(num(m, "id")); std::weak_ptr<View> weak = v; auto answer = [weak, id](const char *key, json x) { onMain([=] { if (auto v = weak.lock()) v->post({{"id", id}, {key, x}}); }); };
  try { command(v, str(body, "cmd"), body.contains("args") ? body["args"] : json::object(), [answer](json x) { answer("value", std::move(x)); }); } catch (const std::exception &e) { answer("error", e.what()); }
}

void App::command(const ViewPtr &v, const std::string &cmd, const json &a, Reply reply) {
  const HWND h = v->hwnd;
  if (cmd == "startTest") { if (closing) reply({{"ok", false}, {"cancelled", true}}); else runner.start(a, reply); }
  else if (cmd == "cancelTest") { runner.cancel(); reply(true); }
  else if (cmd == "session") { const bool on = flag(a, "on"); runner.session(on); if (!on) runner.cleanup(); fullscreen(on, [reply] { reply(true); }); }      // antwortet erst nach dem Umschalten, damit es nicht mitgemessen wird
  else if (cmd == "openApps") processQueue.run([reply] { reply(AppCloser::list()); });
  else if (cmd == "closeApps") AppCloser::close(a.contains("apps") ? a["apps"] : json::array(), [reply](json r) { reply({{"remaining", r}}); });
  else if (cmd == "track") { tracking = flag(a, "on"); reply(true); }
  else if (cmd == "saveText") {
    ComPtr<IFileSaveDialog> d; ComPtr<IShellItem> item; wchar_t *p = nullptr; const COMDLG_FILTERSPEC types[] = {{L"Tabelle (CSV)", L"*.csv"}}; if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) throw std::runtime_error("Der Dialog zum Speichern lässt sich nicht öffnen.");
    d->SetFileTypes(1, types); d->SetDefaultExtension(L"csv"); d->SetFileName(wide(str(a, "name")).c_str());
    if (FAILED(d->Show(h)) || FAILED(d->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) return reply({{"cancelled", true}});
    const fs::path to = p; CoTaskMemFree(p); try { writeFile(to, str(a, "text")); reply({{"ok", true}, {"path", utf8(to)}}); } catch (const std::exception &e) { reply({{"ok", false}, {"message", e.what()}}); }
  }
  else if (cmd == "volumes") monitorQueue.run([reply] { reply(Drives::all()); });
  else if (cmd == "facts") monitorQueue.run([reply] { reply(SystemMonitor::facts()); });
  else if (cmd == "processes") processQueue.run([this, reply] { reply(processes.sample()); });
  else if (cmd == "icon") iconQueue.run([reply, p = str(a, "path")] { reply(ProcessMonitor::icon(p)); });
  else if (cmd == "terminate") background([reply, pid = DWORD(num(a, "pid")), start = num(a, "start"), force = flag(a, "force")] { reply(ProcessMonitor::terminate(pid, start, force)); });
  else if (cmd == "reveal") { std::error_code e; const fs::path p = wide(str(a, "path")); PIDLIST_ABSOLUTE id = nullptr; const bool ok = p.is_absolute() && fs::exists(p, e) && SUCCEEDED(SHParseDisplayName(p.c_str(), nullptr, &id, 0, nullptr)) && SUCCEEDED(SHOpenFolderAndSelectItems(id, 0, nullptr, 0)); CoTaskMemFree(id); reply(ok); }
  else if (cmd == "openSettings") { static const std::map<std::string, const wchar_t *> pages = {{"login", L"ms-settings:startupapps"}, {"storage", L"ms-settings:storagesense"}, {"battery", L"ms-settings:powersleep"}}; auto i = pages.find(str(a, "pane")); if (i != pages.end()) open(h, i->second); reply(i != pages.end()); }
  else if (cmd == "openActivityMonitor") { open(h, L"taskmgr.exe"); reply(true); }
  else if (cmd == "installToDrive") background([reply, vol = str(a, "volume")] { reply(PortableInstaller::install(vol)); });
  else if (cmd == "openData") { open(h, storage.dir); reply(true); }
  else if (cmd == "saveSettings") { if (a.contains("data") && a["data"].is_object()) storage.saveSettings(a["data"]); reply(true); }
  else if (cmd == "saveResult") { storage.saveResult(str(a, "id"), a.contains("data") ? a["data"] : json::object()); resultsChanged(v); reply(true); }
  else if (cmd == "listResults") reply(storage.listResults());
  else if (cmd == "importScan") background([reply, own = storage.results()] { reply(ResultImporter::scan(own)); });
  else if (cmd == "importChoose") ResultImporter::choose(h, storage.results(), reply);
  else if (cmd == "deleteResult") { storage.deleteResult(str(a, "id")); resultsChanged(v); reply(true); }
  else if (cmd == "openResults") { const json f = a.contains("filter") ? a["filter"] : json::object(); openResults(&f); reply(true); }
  else throw std::runtime_error("Unbekannter Befehl: " + cmd);
}

void App::metrics() {
  background([this] {
    unsigned tick = 0; for (monitor.sample();;) {
      Sleep(500); if (!stage.visible && !tracking) continue; json d = monitor.sample(); if (tracking && ++tick % 2 == 0) d["sensors"] = sensors.sample();
      if (storage.portable && driveStart) if (auto n = Drives::counters(driveHome)) d["stick"] = {{"read", n->read - driveStart->read}, {"written", n->written - driveStart->written}, {"own", storage.ownBytesWritten.load()}};
      onMain([this, d] { if (!closing) main->emit("metrics", d); });
    }
  });
}

// ───────── Start und Ende ─────────
int App::run() {
  gApp = this; wchar_t *found = nullptr; const HRESULT have = GetAvailableCoreWebView2BrowserVersionString(nullptr, &found); CoTaskMemFree(found);
  if (FAILED(have)) {
    if (MessageBoxW(nullptr, L"Benchly braucht für die Oberfläche die kostenlose „WebView2-Laufzeit“ von Microsoft. Auf diesem Rechner fehlt sie.\n\nJetzt von Microsoft herunterladen? Starte Benchly danach erneut.", title(), MB_ICONINFORMATION | MB_YESNO) == IDYES) open(nullptr, wide(kRuntime)); return 1;
  }
  if (FAILED(DCompositionCreateDevice2(nullptr, IID_PPV_ARGS(&dcomp)))) { fail(L"Windows kann das Fenster nicht darstellen (DirectComposition fehlt)."); return 1; }
  if (storage.portable) driveStart = Drives::counters(driveHome);
  makeWindow(title(), false, 1220, 800, 960, 640); attachStage(); stage.onSwapchain = [this] { onMain([this] { attachStage(); }); }; ShowWindow(main->hwnd, SW_SHOWNORMAL); SetForegroundWindow(main->hwnd);
  runner.onLive = [this](json d) { onMain([this, d = std::move(d)] { if (!closing) main->emit("live", d); }); };
  updater.window = main->hwnd; updater.quit = [this] { onMain([this] { shutdown(); }); }; updater.send = [this](const char *fn, json d) { onMain([this, fn, d = std::move(d)] { main->post({{"update", fn}, {"data", d}}); }); };

  // Browserdaten: am eigenen Rechner im Programmordner, vom Stick nur vorübergehend und danach gelöscht
  std::error_code e; webData = storage.portable ? fs::temp_directory_path(e) / (L"Benchly-WebView-" + std::to_wstring(GetCurrentProcessId())) : storage.dir / L"WebView2"; auto o = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>(); o->put_TargetCompatibleBrowserVersion(L"110.0.1587.40");
  const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, webData.c_str(), o.Get(), Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([this](HRESULT hr, ICoreWebView2Environment *x) {
    env = x; if (FAILED(hr) || !x || !makeWeb(main)) { fail(L"Die Oberfläche konnte nicht gestartet werden. Eine Aktualisierung von Microsoft Edge oder der WebView2-Laufzeit könnte helfen.\n\n" + wide(errorText(DWORD(hr)))); shutdown(); } return S_OK;
  }).Get());
  if (FAILED(hr)) { fail(L"Die Oberfläche konnte nicht gestartet werden.\n\n" + wide(errorText(DWORD(hr)))); return 1; }
  metrics();
  background([own = webData] {      // Browserdaten, die nach einem Absturz liegen geblieben sind
    std::error_code e; const std::wstring name = L"Benchly-WebView-"; std::vector<fs::path> old; for (fs::directory_iterator i(fs::temp_directory_path(e), e), end; !e && i != end; i.increment(e)) if (startsWith(i->path().filename().wstring(), name) && i->path() != own) old.push_back(i->path());
    for (auto &p : old) if (const DWORD pid = wcstoul(p.filename().wstring().c_str() + name.size(), nullptr, 10); pid && !Handle(OpenProcess(SYNCHRONIZE, FALSE, pid))) { std::error_code x; fs::remove_all(p, x); }
  });
  MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } return 0;
}

/// Laufenden Test beenden (damit die Testdatei sicher gelöscht wird), Einstellungen sichern lassen, dann schließen
void App::shutdown() {
  if (closing) return; closing = true; runner.cancel(); if (main) main->post({{"quit", true}});
  background([this] { Sleep(250); for (int i = 0; i < 80 && runner.running(); i++) Sleep(50); onMain([this] { finish(); }); });
}
void App::finish() {
  runner.session(false); runner.cleanup(); for (auto *v : {&results, &main}) if (*v) { const HWND h = (*v)->hwnd; if ((*v)->control) (*v)->control->Close(); *v = nullptr; DestroyWindow(h); } env.Reset();
  if (gSingle) { CloseHandle(gSingle); gSingle = nullptr; }      // ab hier darf Benchly neu gestartet werden, der Rest betrifft nur eigene Browserdaten
  if (storage.portable) {      // Der Browser-Prozess gehört nur zu dieser Kopie. Trödelt er beim Beenden, wird er beendet, seine Daten werden ohnehin gelöscht.
    if (browser && WaitForSingleObject(browser, 4000) == WAIT_TIMEOUT) { TerminateProcess(browser, 0); WaitForSingleObject(browser, 2000); }
    std::error_code e; for (int i = 0; i < 50 && (fs::remove_all(webData, e), fs::exists(webData)); i++) Sleep(100);
  }
  PostQuitMessage(0);
}

void print(const json &j) { const std::string s = dump(j, 2) + "\n"; DWORD n; if (!GetStdHandle(STD_OUTPUT_HANDLE)) AttachConsole(ATTACH_PARENT_PROCESS); WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s.data(), DWORD(s.size()), &n, nullptr); }
/// Prüfwerkzeuge ohne Fenster:  --scene gpu_shards [--seconds 10] [--snapshot bild.png]   und   --info machine|metrics|sensors|facts|volumes|processes|apps|import
int tool(const std::map<std::wstring, std::wstring> &o) {
  auto get = [&](const wchar_t *k, const wchar_t *d) { auto i = o.find(k); return i == o.end() ? std::wstring(d) : i->second; };
  if (o.count(L"--scene")) {
    Stage s; if (!s.setupError().empty()) { print({{"ok", false}, {"gpu", s.gpuName()}, {"error", s.setupError()}}); return 1; } const std::wstring shot = get(L"--snapshot", L"");
    const GpuResult r = s.run(utf8(get(L"--scene", L"")), std::max(.5, _wtof(get(L"--seconds", L"10").c_str())), shot.empty() ? fs::path() : fs::absolute(shot));
    print({{"ok", r.error.empty()}, {"gpu", s.gpuName()}, {"fps", r.fps}, {"low1", r.low1}, {"min", r.minFps}, {"max", r.maxFps}, {"frames", r.frames}, {"elapsed", r.elapsed}, {"error", r.error}}); return r.error.empty() ? 0 : 1;
  }
  const std::wstring w = get(L"--info", L"");
  if (w == L"machine") { Stage s; print(SystemMonitor::machine(s.gpuName())); } else if (w == L"facts") print(SystemMonitor::facts()); else if (w == L"volumes") print(Drives::all()); else if (w == L"apps") print(AppCloser::list()); else if (w == L"import") print(ResultImporter::scan({}));
  else if (w == L"metrics") { SystemMonitor m; m.sample(); Sleep(1000); print(m.sample()); } else if (w == L"sensors") { Sensors s; s.sample(); Sleep(1000); print(s.sample()); } else if (w == L"processes") { ProcessMonitor p; p.sample(); Sleep(1000); print(p.sample()); } else return 2;
  return 0;
}
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, wchar_t *, int) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE); initMain(); int n = 0; wchar_t **v = CommandLineToArgvW(GetCommandLineW(), &n); std::map<std::wstring, std::wstring> o; for (int i = 1; i < n; i++) if (startsWith(v[i], L"--")) o[v[i]] = i + 1 < n ? v[i + 1] : L""; LocalFree(v);
  int code = 0; const bool prototype = resource(1) == "prototype";
  if (o.count(L"--scene") || o.count(L"--info")) code = tool(o);
  else {
    SetCurrentProcessExplicitAppUserModelID(prototype ? L"cookiegeschmack.Benchly.Prototyp" : L"cookiegeschmack.Benchly");
    if (auto i = o.find(L"--nach-update"); i != o.end()) if (Handle old{OpenProcess(SYNCHRONIZE, FALSE, wcstoul(i->second.c_str(), nullptr, 10))}) WaitForSingleObject(old.h, 20000);
    // Zwei Kopien mit demselben Datenordner würden sich beim Messen und Speichern stören: vorhandenes Fenster nach vorn holen
    const std::wstring key = L"Benchly-" + wide(sha256(utf8(lower(Storage().dir))).substr(0, 16)) + (prototype ? L"-P" : L""); gSingle = CreateMutexW(nullptr, FALSE, key.c_str());
    if (GetLastError() == ERROR_ALREADY_EXISTS) { if (HWND w = FindWindowW(L"BenchlyFenster", prototype ? L"Benchly Prototyp" : L"Benchly")) { if (IsIconic(w)) ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); } }
    else code = (new App(prototype))->run();
  }
  TerminateProcess(GetCurrentProcess(), UINT(code)); return code;      // Hintergrund-Threads nicht mehr abwarten, alles Wichtige ist gesichert
}
