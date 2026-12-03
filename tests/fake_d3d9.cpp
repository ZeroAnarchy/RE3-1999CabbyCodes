// A stand-in for ReShade's d3d9.dll in the game's folder, for tests/test_adopt.cpp's "reshade" mode: GOG's
// wrapper's Direct3DCreate9 import binds to it, as to ReShade's. As 6.8.0's is, the one two players' crash at the
// start went through in RE6CabbyCodes (2026-12-03), whose adopt path this mod's is. Its Direct3DCreate9 marks that it
// was called (RE3CC_FAKE_D3D9, an environment variable the test reads) and does to the IDirect3D9 it hands out what
// ReShade's does (its source/d3d9/d3d9.cpp and source/hook_manager.cpp):
// - CreateDevice (slot 16) hooked in the object's vtable: the hook keeps the slot's address and what the slot held,
//   and its own function goes in the slot (reshade::hooks::install(name, vtable, 16, replacement), once per slot);
// - in the call the hook finds that again by the address of slot 16 in the vtable the object has at that moment
//   (reshade::hooks::call(IDirect3D9_CreateDevice, vtable_from_instance(pD3D) + 16)), and calls what it found on a
//   copy of the present parameters. ReShade calls address 0 when nothing matches (the crash); this one fails the
//   call instead (D3DERR_INVALIDCALL) - built with -DFAKE_D3D9_CALL_NULL it calls 0 as ReShade does, for the crash
//   itself.
// Under the hook, a made-up Direct3D 9 (no display needed): the IDirect3D9's vtable in this DLL's data, a device and
// its implicit swap chain, whose Presents count; no back buffer, so the mod draws no panel on their frames.
// ReShadeVersion is exported, as ReShade's is. What happened, for the test: RE3CC_FAKE_D3D9_CREATES (the hook's
// calls), _FOUND (those that found the original), _DEVICES (devices made), _PRESENTS (the device's Presents),
// _CHAIN_PRESENTS (the swap chain's). Build (into the test's folder, as d3d9.dll):
//
//   i686-w64-mingw32-g++ -std=c++20 -O2 -shared -static -Wl,--kill-at tests/fake_d3d9.cpp -o <dir>/d3d9.dll
#include <windows.h>
#include <d3d9.h>

#include <cstdio>

namespace {

void say(const char* name, LONG n) {
  char text[16];
  std::snprintf(text, sizeof(text), "%ld", n);
  SetEnvironmentVariableA(name, text);
}

// ---- The made-up Direct3D 9.

struct Object {
  void** vt;
  LONG refs;
};
struct Device;
struct Chain : Object {
  Device* device;
};
struct Device : Object {
  Chain chain;
};

// IDirect3D9 has 17 slots, IDirect3DDevice9 119, IDirect3DSwapChain9 10. Data, not constants: hooks write them.
void* g_d3d_vt[17] = {};
void* g_device_vt[119] = {};
void* g_chain_vt[10] = {};
LONG g_devices = 0, g_presents = 0, g_chain_presents = 0;

HRESULT __stdcall query(Object*, REFIID, void** out) {
  if (out) *out = nullptr;
  return E_NOINTERFACE;
}
ULONG __stdcall add_ref(Object* o) { return static_cast<ULONG>(InterlockedIncrement(&o->refs)); }
ULONG __stdcall release(Object* o) { return static_cast<ULONG>(InterlockedDecrement(&o->refs)); }  // never freed

HRESULT __stdcall d3d_create_device(Object*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS* pp, Device** out) {
  if (!pp || !out) return D3DERR_INVALIDCALL;
  auto* d = new Device{};
  d->vt = g_device_vt;
  d->refs = 1;
  d->chain.vt = g_chain_vt;
  d->chain.refs = 1;
  d->chain.device = d;
  *out = d;
  say("RE3CC_FAKE_D3D9_DEVICES", InterlockedIncrement(&g_devices));
  return D3D_OK;
}

HRESULT __stdcall device_get_swap(Device* d, UINT i, Chain** out) {
  if (i != 0 || !out) return D3DERR_INVALIDCALL;
  add_ref(&d->chain);
  *out = &d->chain;
  return D3D_OK;
}
HRESULT __stdcall device_present(Device*, const RECT*, const RECT*, HWND, const RGNDATA*) {
  say("RE3CC_FAKE_D3D9_PRESENTS", InterlockedIncrement(&g_presents));
  return D3D_OK;
}
// No surfaces here: the mod draws no panel on these frames.
HRESULT __stdcall device_back_buffer(Device*, UINT, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9** out) {
  if (out) *out = nullptr;
  return D3DERR_INVALIDCALL;
}

HRESULT __stdcall chain_present(Chain*, const RECT*, const RECT*, HWND, const RGNDATA*, DWORD) {
  say("RE3CC_FAKE_D3D9_CHAIN_PRESENTS", InterlockedIncrement(&g_chain_presents));
  return D3D_OK;
}
HRESULT __stdcall chain_back_buffer(Chain*, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9** out) {
  if (out) *out = nullptr;
  return D3DERR_INVALIDCALL;
}
HRESULT __stdcall chain_get_device(Chain* c, Device** out) {
  if (!out) return D3DERR_INVALIDCALL;
  add_ref(c->device);
  *out = c->device;
  return D3D_OK;
}

void set_up() {
  static bool done = false;
  if (done) return;
  done = true;
  void* const unknown[3] = {reinterpret_cast<void*>(&query), reinterpret_cast<void*>(&add_ref),
                            reinterpret_cast<void*>(&release)};
  for (int i = 0; i < 3; ++i) g_d3d_vt[i] = g_device_vt[i] = g_chain_vt[i] = unknown[i];
  g_d3d_vt[16] = reinterpret_cast<void*>(&d3d_create_device);
  g_device_vt[14] = reinterpret_cast<void*>(&device_get_swap);
  g_device_vt[17] = reinterpret_cast<void*>(&device_present);
  g_device_vt[18] = reinterpret_cast<void*>(&device_back_buffer);
  g_chain_vt[3] = reinterpret_cast<void*>(&chain_present);
  g_chain_vt[5] = reinterpret_cast<void*>(&chain_back_buffer);
  g_chain_vt[8] = reinterpret_cast<void*>(&chain_get_device);
}

// ---- What ReShade's d3d9.dll does to the IDirect3D9 (reshade::hooks).

struct Hook {
  void** target;     // the slot's address
  void* trampoline;  // what the slot held
  void* replacement;
};
Hook g_hooks[4];
int g_nhooks = 0;

// hooks::install(name, vtable, index, replacement): once per slot address.
void install(void** vtable, int index, void* replacement) {
  void** target = &vtable[index];
  for (int i = 0; i < g_nhooks; ++i)
    if (g_hooks[i].replacement == replacement && g_hooks[i].target == target) return;
  DWORD protection = PAGE_READWRITE;
  if (g_nhooks == 4 || !VirtualProtect(target, sizeof(void*), protection, &protection)) return;
  g_hooks[g_nhooks++] = Hook{target, *target, replacement};
  *target = replacement;
  VirtualProtect(target, sizeof(void*), protection, &protection);
}

// hooks::call(replacement, target): by the replacement and the slot's address, or nothing.
void* call(void* replacement, void** target) {
  for (int i = 0; i < g_nhooks; ++i)
    if (g_hooks[i].replacement == replacement && g_hooks[i].target == target) return g_hooks[i].trampoline;
  return nullptr;  // ReShade logs "Unable to resolve hook for ..." and hands back 0
}

using CreateDeviceFn = HRESULT(__stdcall*)(void*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, void**);
LONG g_creates = 0, g_found = 0;

// IDirect3D9_CreateDevice.
HRESULT __stdcall reshade_create_device(void* d3d, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                                        D3DPRESENT_PARAMETERS* pp, void** out) {
  const auto trampoline = reinterpret_cast<CreateDeviceFn>(
      call(reinterpret_cast<void*>(&reshade_create_device), *static_cast<void***>(d3d) + 16));
  say("RE3CC_FAKE_D3D9_CREATES", InterlockedIncrement(&g_creates));
  if (!pp) return D3DERR_INVALIDCALL;
  D3DPRESENT_PARAMETERS copy = *pp;  // dump_and_modify_present_parameters' own
#ifndef FAKE_D3D9_CALL_NULL
  if (!trampoline) return D3DERR_INVALIDCALL;
#endif
  if (trampoline) say("RE3CC_FAKE_D3D9_FOUND", InterlockedIncrement(&g_found));
  return trampoline(d3d, adapter, type, focus, flags, &copy, out);
}

}  // namespace

extern "C" {
__declspec(dllexport) const char* ReShadeVersion = "6.8.0 (a stand-in: tests/fake_d3d9.cpp)";
}

// The real Direct3DCreate9's object (made up here), then hooks::install("IDirect3D9::CreateDevice", ...).
extern "C" __declspec(dllexport) IDirect3D9* WINAPI Direct3DCreate9(UINT) {
  SetEnvironmentVariableA("RE3CC_FAKE_D3D9", "called");
  set_up();
  auto* d3d = new Object{g_d3d_vt, 1};
  install(d3d->vt, 16, reinterpret_cast<void*>(&reshade_create_device));
  return reinterpret_cast<IDirect3D9*>(d3d);
}

extern "C" __declspec(dllexport) DWORD WINAPI D3DPERF_GetStatus() { return 0; }
extern "C" __declspec(dllexport) void WINAPI D3DPERF_SetOptions(DWORD) {}
