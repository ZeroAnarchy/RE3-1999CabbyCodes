// adopt.cpp's AsGiven outside the game, under Wine (src/adopt.cpp built in, over made-up objects): an adopted object
// put back on the vtable it came with while a hook calls on, for another tool's hook that finds its original by the
// object's vtable - ReShade's CreateDevice does, and from the mod's copy it found none and called address 0
// (RE6CabbyCodes, 2026-12-03: two players' crash at the start; this adopt path is the same). tests/test_adopt.cpp's
// "reshade" mode runs that call through the real DLL; this one the rest of AsGiven's ways:
//
//   i686-w64-mingw32-g++ -std=c++20 -O2 -Wall -Wextra -DWIN32_LEAN_AND_MEAN -static -Isrc tests/test_asgiven.cpp
//       -o tests/build/test_asgiven.exe
//   wine tests/build/test_asgiven.exe                                             # "PASSED"
//
// - with RE3CC_ADOPT set (the Windows path under Wine) adoption is on;
// - an adopted object in an AsGiven is on the vtable it came with, and on its copy after;
// - one not adopted, or moved off its copy by another tool before: left as it is;
// - one another tool moves in the call: left on that tool's vtable after it (logged), and adopted afresh by the next
//   take;
// - AsGivens nested: the inner leaves it, the outer puts the copy back;
// - take() in an AsGiven: the object is the mod's already - no second copy;
// - the table full (64 objects): the entry of an object lent for a call is not handed to another, which takes a
//   freed one - the lent object keeps its copy and its entry.
#include "../src/adopt.cpp"

#include <cstdarg>
#include <string>

namespace re3cc {
std::string g_log;
void logf(const char* fmt, ...) {
  char line[512];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  g_log += line;
  g_log += '\n';
}
}  // namespace re3cc

namespace {
namespace adopt = re3cc::adopt;

int g_failures = 0;
void check(bool ok, const char* what) {
  std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what);
  if (!ok) ++g_failures;
}

void __stdcall method() {}  // never called: the vtables' entries
void __stdcall hook() {}

// A class's vtable (a made-up interface of 4 slots) and another tool's.
void* g_class_vt[4];
void* g_tool_vt[4];

struct Object {
  void** vt;
};
}  // namespace

int main() {
  SetEnvironmentVariableA("RE3CC_ADOPT", "1");
  adopt::init();
  check(adopt::enabled(), "RE3CC_ADOPT set: the Windows path (adoption) is on");
  for (int i = 0; i < 4; ++i) g_class_vt[i] = g_tool_vt[i] = reinterpret_cast<void*>(&method);
  const adopt::Hook hooks[] = {{3, reinterpret_cast<void*>(&hook)}};

  Object a{g_class_vt};
  check(adopt::take(&a, 4, 4, hooks, 1) == 4 && a.vt != g_class_vt && a.vt[3] == reinterpret_cast<void*>(&hook),
        "an object adopted: on a copy of its vtable with the hook in it");
  void** const copy = a.vt;
  {
    adopt::AsGiven given(&a);
    check(given.back() && a.vt == g_class_vt && given.orig == g_class_vt && given.copy == copy,
          "in an AsGiven: back on the vtable it came with (a hook there may read it)");
  }
  check(a.vt == copy, "after it: on its copy again");

  Object b{g_class_vt};
  {
    adopt::AsGiven given(&b);
    check(!given.back() && b.vt == g_class_vt, "an object not adopted: left as it is");
  }
  check(b.vt == g_class_vt, "... and after");

  a.vt = g_tool_vt;  // another tool has given it a vtable of its own since
  {
    adopt::AsGiven given(&a);
    check(!given.back() && a.vt == g_tool_vt, "an adopted object another tool has moved since: left on that tool's vtable");
  }
  check(a.vt == g_tool_vt, "... and after");
  a.vt = copy;

  {
    adopt::AsGiven given(&a);
    a.vt = g_tool_vt;  // another tool moves it in the call
  }
  check(a.vt == g_tool_vt, "one another tool moves in the call: left on that tool's vtable after it");
  check(re3cc::g_log.find("was given another vtable") != std::string::npos, "... and that said in the log");
  check(adopt::take(&a, 4, 4, hooks, 1) == 4 && a.vt != g_tool_vt && a.vt != copy &&
            a.vt[3] == reinterpret_cast<void*>(&hook),
        "... and adopted afresh by the next take (a copy of the tool's vtable)");
  void** const second = a.vt;

  {
    adopt::AsGiven outer(&a);
    {
      adopt::AsGiven inner(&a);
      check(outer.back() && !inner.back() && a.vt == g_tool_vt, "AsGivens nested: the outer puts it back, the inner leaves it");
    }
    check(a.vt == g_tool_vt, "the inner's end leaves it on the vtable it came with");
  }
  check(a.vt == second, "the outer's end puts the copy back");

  {
    adopt::AsGiven given(&a);
    check(adopt::take(&a, 4, 4, hooks, 1) == 4 && a.vt == g_tool_vt, "take() in an AsGiven: the mod's already, no second copy");
  }
  check(a.vt == second, "... its copy back after");

  // The table (64 entries; `a` has one): 63 more fill it.
  static Object many[64];
  int adopted = 0;
  for (Object& o : many) {
    o.vt = g_class_vt;
    if (adopt::take(&o, 4, 4, hooks, 1)) ++adopted;
  }
  check(adopted == 63, "the table full: 63 more adopted, the 64th not (no entry free)");
  void** const first = many[0].vt;
  {
    adopt::AsGiven lent(&many[0]);
    for (int i = 1; i < 63; ++i) many[i].vt = g_class_vt;  // gone from their copies: their entries free
    check(lent.back() && adopt::take(&many[63], 4, 4, hooks, 1) == 4, "the table full: a new object takes a freed entry");
  }
  check(many[0].vt == first && adopt::take(&many[0], 4, 4, hooks, 1) == 4 && many[0].vt == first,
        "an entry lent for a call on is not handed to another: the object keeps its copy and its entry");

  std::printf(g_failures ? "FAILED (%d)\n" : "PASSED\n", g_failures);
  return g_failures ? 1 : 0;
}
