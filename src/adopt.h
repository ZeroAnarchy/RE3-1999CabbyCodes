#pragma once

#include <windows.h>

// Private vtables for the renderer objects the panel hooks (the D3D9 device
// GOG's wrapper makes for the game's window, and its swap chains), so that no
// function of the mod's sits in a vtable another hooker reads. Windows only:
// under Wine the class vtables are hooked as before. See adopt.cpp for why.
namespace re3cc::adopt {

// From DllMain: records the thread that loaded the mod (the game's primary
// thread, which makes its window) and the mod's image, and decides the way.
void init();

// True on Windows (or with RE3CC_ADOPT set in the environment, for the test).
bool enabled();

// A window of this process made by the thread that loaded the mod: the game's.
bool game_window(HWND w);

// "window 00100760 (class 'X', thread 1234)" for log lines.
void describe_window(HWND w, char* out, size_t n);

// Logs (the first few) objects made for a window that is not the game's.
void leave_alone(const char* what, const char* how, HWND w);

struct Hook {
  int slot;
  void* fn;
};

// Points `obj` at a private copy of its vtable with `hooks` in it: `want`
// slots when the read allows, never fewer than `least` (the interface's). An
// object that already has its copy is left as it is; a new one the game made
// at a freed one's address is adopted afresh. Returns the slots copied (0: not
// adopted, the object untouched).
int take(void* obj, int least, int want, const Hook* hooks, int nhooks);

// What the hook in `slot` of an adopted object calls on to (see adopt.cpp), or
// `fallback` for an object that was not adopted (the class hook's original).
void* original(const void* obj, int slot, void* fallback);

// A hook's call on to the object's own function is under way on this thread:
// a hook of another tool's that calls the object's vtable again has come back.
bool calling_on();

struct CallingOn {
  CallingOn();
  ~CallingOn();
  CallingOn(const CallingOn&) = delete;
  CallingOn& operator=(const CallingOn&) = delete;
};

// While one lives, an adopted object is back on the vtable it was adopted
// from; then it is on its copy again - unless something else moved it in the
// meantime. For a hook's call on into a function that reads the object's own
// vtable: ReShade's IDirect3D9::CreateDevice finds its original by the address
// of slot 16 in the vtable the object has at that moment, and from the copy it
// found none and called address 0 (adopt.cpp). Only for a call no other thread
// makes through the object meanwhile: one that did would miss the mod's hooks.
// An object that is not adopted, or not on its copy, is left as it is.
struct AsGiven {
  explicit AsGiven(void* obj);
  ~AsGiven();
  AsGiven(const AsGiven&) = delete;
  AsGiven& operator=(const AsGiven&) = delete;
  bool back() const { return copy != nullptr; }  // the object was put back on its own vtable
  void* obj;
  void** copy = nullptr;  // what it goes back on
  void** orig = nullptr;  // what it is on meanwhile
};

}  // namespace re3cc::adopt
