#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

// The game's item names as text (pure: no game memory, so tests/test_itemtext.cpp
// runs it against the dump). The game stores text shifted: ASCII less 0x24, 0 a
// space, a few punctuation marks of its own, 0xEA a glyph of a second set (the
// S.T.A.R.S. letters, dots included), 0xF7 the end of a name.
namespace re3cc::itemtext {

constexpr size_t kMaxRaw = 64;  // a name longer than this is not a name

// Decodes the name starting at raw[0]; `avail` is how many bytes can be read.
// False for anything that is not a name: no end in time, a byte no name holds,
// or nothing before the end.
inline bool decode(const uint8_t* raw, size_t avail, char* out, size_t n) {
  if (!out || n < 2) return false;
  out[0] = '\0';
  static const char* const kGlyphs[] = {"S.", "T.", "A.", "R.", "&"};
  size_t o = 0;
  for (size_t i = 0; i < avail && i < kMaxRaw; ++i) {
    const uint8_t b = raw[i];
    if (b == 0xF7) {
      out[o] = '\0';
      return o > 0;
    }
    char one[2] = {};
    const char* piece = one;
    if (b == 0xEA) {
      if (++i >= avail || raw[i] < 0x24 || raw[i] > 0x28) return false;
      piece = kGlyphs[raw[i] - 0x24];
    } else {
      switch (b) {
        case 0x00: one[0] = ' '; break;
        case 0x01: one[0] = '.'; break;
        case 0x18: one[0] = ','; break;
        case 0x1A: one[0] = '!'; break;
        case 0x3A: one[0] = '\''; break;
        case 0x3B: one[0] = '-'; break;
        case 0x09:
        case 0x0A: one[0] = '"'; break;
        default:
          if (b + 0x24 > 0x7E) return false;
          one[0] = static_cast<char>(b + 0x24);
      }
    }
    for (; *piece; ++piece) {
      if (o + 1 >= n) return false;
      out[o++] = *piece;
    }
  }
  return false;
}

// A name the game gives its placeholder and end records, which nobody picks.
inline bool placeholder(const char* s) {
  return !s[0] || std::strcmp(s, "BOTU") == 0 || std::strcmp(s, "no item") == 0;
}

// items.h's name is the game's, with a bracketed name added where the game
// gives two items one name: "Crank (Square Crank)" is still the game's "Crank".
inline bool same_item(const char* ours, const char* game) {
  const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
  const size_t n = std::strlen(game);
  for (size_t i = 0; i < n; ++i)
    if (!ours[i] || lower(ours[i]) != lower(game[i])) return false;
  return ours[n] == '\0' || std::strncmp(ours + n, " (", 2) == 0;
}

}  // namespace re3cc::itemtext
