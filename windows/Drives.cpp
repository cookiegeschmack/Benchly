// Laufwerke: Liste, Anschlussart (USB/intern) und die echten Lese-/Schreibzähler des Geräts.
// Alle Abfragen kommen ohne Administratorrechte aus.
#include "Benchly.h"
#include <initguid.h>
#include <winioctl.h>
#include <cfgmgr32.h>
#include <devpkey.h>
#include <usbiodef.h>
#include <usbioctl.h>
#include <algorithm>

namespace {
Handle open(const std::wstring &path, DWORD access = 0) { return Handle(CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)); }
std::wstring device(const fs::path &root) { return L"\\\\.\\" + root.wstring().substr(0, 2); }       // „C:\“ → „\\.\C:“
template <class T> bool ask(const Handle &h, DWORD code, T &out) { DWORD n = 0; return h && DeviceIoControl(h.h, code, nullptr, 0, &out, sizeof out, &n, nullptr); }
std::optional<DWORD> number(const Handle &h) { STORAGE_DEVICE_NUMBER n{}; return ask(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, n) && n.DeviceType == FILE_DEVICE_DISK ? std::optional<DWORD>(n.DeviceNumber) : std::nullopt; }

struct Hardware { STORAGE_BUS_TYPE bus = BusTypeUnknown; std::string model; };
Hardware hardware(const fs::path &root) {
  Hardware r; Handle h = open(device(root)); if (!h) return r;
  STORAGE_PROPERTY_QUERY q{StorageDeviceProperty, PropertyStandardQuery, {}}; std::vector<char> b(4096); DWORD n = 0;
  if (DeviceIoControl(h.h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b.data(), DWORD(b.size()), &n, nullptr) && n >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
    auto *d = reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR *>(b.data()); r.bus = d->BusType;
    auto text = [&](DWORD off) { std::string s = off && off < n ? std::string(b.data() + off, strnlen(b.data() + off, n - off)) : ""; auto i = s.find_first_not_of(' '), j = s.find_last_not_of(' '); return i == std::string::npos ? std::string() : s.substr(i, j - i + 1); };
    const std::string v = text(d->VendorIdOffset), p = text(d->ProductIdOffset); r.model = v.empty() || v == "NVMe" || v == "ATA" ? p : v + " " + p;
  }
  return r;
}
const char *busName(STORAGE_BUS_TYPE b) {
  switch (b) { case BusTypeUsb: return "USB"; case BusTypeNvme: return "NVMe"; case BusTypeSata: case BusTypeAta: return "SATA"; case BusTypeSd: case BusTypeMmc: return "SD-Karte"; case BusTypeRAID: return "RAID"; case BusTypeSas: case BusTypeScsi: return "SCSI"; case BusTypeVirtual: case BusTypeFileBackedVirtual: return "Virtuell"; default: return ""; }
}
bool pluggable(const fs::path &root, STORAGE_BUS_TYPE b) { return root != Drives::systemRoot() && (b == BusTypeUsb || b == BusTypeSd || b == BusTypeMmc || b == BusType1394 || GetDriveTypeW(root.c_str()) == DRIVE_REMOVABLE); }
std::wstring deviceId(DEVINST d) { wchar_t b[MAX_DEVICE_ID_LEN] = L""; CM_Get_Device_IDW(d, b, MAX_DEVICE_ID_LEN, 0); return b; }
std::vector<std::wstring> interfaces(const GUID &g, const wchar_t *id = nullptr) {
  std::vector<std::wstring> r; ULONG n = 0; const ULONG present = CM_GET_DEVICE_INTERFACE_LIST_PRESENT;
  if (CM_Get_Device_Interface_List_SizeW(&n, const_cast<GUID *>(&g), const_cast<wchar_t *>(id), present) != CR_SUCCESS || n < 2) return r;
  std::wstring b(n, 0); if (CM_Get_Device_Interface_ListW(const_cast<GUID *>(&g), const_cast<wchar_t *>(id), b.data(), n, present) != CR_SUCCESS) return r;
  for (const wchar_t *p = b.c_str(); *p; p += wcslen(p) + 1) r.push_back(p);
  return r;
}
/// Geschwindigkeit eines USB-Geräts laut dem Anschluss, an dem es steckt
int speedOf(DEVINST d) {
  for (std::wstring id = deviceId(d); !startsWith(id, L"USB\\VID_") || id.find(L"&MI_") != std::wstring::npos; id = deviceId(d)) if (CM_Get_Parent(&d, d, 0) != CR_SUCCESS) return -1;
  DEVPROPTYPE t = 0; ULONG port = 0, n = sizeof port; if (CM_Get_DevNode_PropertyW(d, &DEVPKEY_Device_Address, &t, reinterpret_cast<PBYTE>(&port), &n, 0) != CR_SUCCESS) return -1;
  DEVINST hub = 0; if (CM_Get_Parent(&hub, d, 0) != CR_SUCCESS) return -1;
  for (auto &path : interfaces(GUID_DEVINTERFACE_USB_HUB, deviceId(hub).c_str())) {
    Handle h = open(path, GENERIC_WRITE); if (!h) continue; DWORD got = 0;
    USB_NODE_CONNECTION_INFORMATION_EX_V2 v{}; v.ConnectionIndex = port; v.Length = sizeof v; v.SupportedUsbProtocols.Usb300 = 1;
    if (DeviceIoControl(h.h, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX_V2, &v, sizeof v, &v, sizeof v, &got, nullptr)) {
      if (v.Flags.DeviceIsOperatingAtSuperSpeedPlusOrHigher) return 4;
      if (v.Flags.DeviceIsOperatingAtSuperSpeedOrHigher) return 3;
    }
    std::vector<char> b(sizeof(USB_NODE_CONNECTION_INFORMATION_EX) + 30 * sizeof(USB_PIPE_INFO)); auto *i = reinterpret_cast<USB_NODE_CONNECTION_INFORMATION_EX *>(b.data()); i->ConnectionIndex = port;
    if (DeviceIoControl(h.h, IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX, i, DWORD(b.size()), i, DWORD(b.size()), &got, nullptr)) return i->Speed;
  }
  return -1;
}
} // namespace

fs::path Drives::systemRoot() { static const fs::path r = [] { wchar_t b[MAX_PATH]; GetSystemWindowsDirectoryW(b, MAX_PATH); return rootOf(b); }(); return r; }
fs::path Drives::rootOf(const fs::path &p) { wchar_t b[MAX_PATH] = L""; std::wstring s = GetVolumePathNameW(p.c_str(), b, MAX_PATH) ? std::wstring(b) : p.root_path().wstring(); if (s.size() > 1 && s[1] == L':') CharUpperBuffW(s.data(), 1); return s; }
fs::path Drives::resolve(const std::string &v) { return v.empty() || v == "/" ? systemRoot() : rootOf(wide(v)); }

std::optional<DriveCounters> Drives::counters(const fs::path &root) {
  auto n = number(open(device(root))); if (!n) return std::nullopt;
  DISK_PERFORMANCE p{}; if (!ask(open(L"\\\\.\\PhysicalDrive" + std::to_wstring(*n)), IOCTL_DISK_PERFORMANCE, p)) return std::nullopt;
  return DriveCounters{uint64_t(p.BytesRead.QuadPart), uint64_t(p.BytesWritten.QuadPart), uint64_t(p.IdleTime.QuadPart), uint64_t(p.QueryTime.QuadPart)};
}
int Drives::usbSpeed(const fs::path &root) {
  auto n = number(open(device(root))); if (!n) return -1;
  for (auto &path : interfaces(GUID_DEVINTERFACE_DISK)) {
    if (number(open(path)) != n) continue;
    wchar_t id[MAX_DEVICE_ID_LEN] = L""; DEVPROPTYPE t = 0; ULONG size = sizeof id; DEVINST d = 0;
    if (CM_Get_Device_Interface_PropertyW(path.c_str(), &DEVPKEY_Device_InstanceId, &t, reinterpret_cast<PBYTE>(id), &size, 0) == CR_SUCCESS && CM_Locate_DevNodeW(&d, id, CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS) return speedOf(d);
  }
  return -1;
}
bool Drives::external(const fs::path &root) { return pluggable(root, hardware(root).bus); }

json Drives::describe(const fs::path &root) {
  json d = {{"path", utf8(root)}}; wchar_t label[MAX_PATH] = L"", format[MAX_PATH] = L""; DWORD flags = 0; const std::string letter = utf8(root.wstring().substr(0, 2));
  if (!GetVolumeInformationW(root.c_str(), label, MAX_PATH, nullptr, nullptr, &flags, format, MAX_PATH)) return d;
  ULARGE_INTEGER free{}, total{}; GetDiskFreeSpaceExW(root.c_str(), &free, &total, nullptr); const Hardware h = hardware(root); const bool system = root == systemRoot(), usb = h.bus == BusTypeUsb;
  d.update({{"name", *label ? utf8(label) + " (" + letter + ")" : "Laufwerk " + letter}, {"total", total.QuadPart}, {"free", free.QuadPart}, {"format", utf8(format)}, {"readOnly", (flags & FILE_READ_ONLY_VOLUME) != 0},
            {"isSystem", system}, {"isUSB", usb}, {"external", pluggable(root, h.bus)}, {"bus", busName(h.bus)}});
  if (!h.model.empty()) d["model"] = h.model;
  if (usb) { const int s = usbSpeed(root); if (s >= 0) d["usbSpeed"] = s; }
  return d;
}
json Drives::all() {
  json out = json::array(); DWORD mode = 0; SetThreadErrorMode(SEM_FAILCRITICALERRORS, &mode);      // leere Kartenleser sollen keine Meldung auslösen
  const DWORD mask = GetLogicalDrives();
  for (int i = 0; i < 26; i++) {
    if (!(mask >> i & 1)) continue; const std::wstring root = std::wstring(1, wchar_t(L'A' + i)) + L":\\"; const UINT t = GetDriveTypeW(root.c_str()); if (t != DRIVE_FIXED && t != DRIVE_REMOVABLE) continue;
    json d = describe(root); if (d.contains("total")) out.push_back(std::move(d));
  }
  SetThreadErrorMode(mode, nullptr); return out;
}
