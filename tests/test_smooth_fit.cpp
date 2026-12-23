#include <cassert>
#include <cstring>
#include <initializer_list>
#include "MiniSmoothFit.h"

using namespace uspmini;

// Reference the previous remove-last-character strategy on complete input.
static int measure(const SmoothFont& font, const char* p) {
  int width = 0;
  while (*p) width += smoothAdvance(font, nextGlyph(p));
  return width;
}

static void compare(const SmoothFont& font, const char* input) {
  for (int limit = -1; limit <= 240; ++limit) {
    char expected[128], out[128], inplace[128];
    strcpy(expected, input);
    strcpy(inplace, input);
    size_t n = strlen(input);
    while (n && measure(font, expected) > limit) {
      do { --n; } while (n && (uint8_t(expected[n]) & 0xc0) == 0x80);
      expected[n] = 0;
    }
    const int width = smoothFit(font, input, out, sizeof(out), limit);
    assert(width == measure(font, expected));
    assert(strcmp(out, expected) == 0);
    assert(smoothFit(font, inplace, inplace, sizeof(inplace), limit) == width);
    assert(strcmp(inplace, expected) == 0);
  }
}

// Use a sorted walk independent of the binary search, including missing glyphs.
static void checkLookup(const SmoothFont& font) {
  int space = 0;
  for (unsigned i = 0; i < font.count; ++i)
    if (font.codes[i] == ' ') space = font.glyphs[i].advance;
  unsigned next = 0;
  for (unsigned cp = 0; cp <= 0xffff; ++cp) {
    const bool present = next < font.count && font.codes[next] == cp;
    SmoothGlyph actual{};
    assert(findSmooth(font, cp, actual) == present);
    assert(smoothAdvance(font, cp) == (present ? font.glyphs[next].advance : space));
    if (present) {
      assert(smoothGlyphAtCode(font, cp) == font.glyphs + next);
      const auto& expected = font.glyphs[next++];
      assert(actual.offset == expected.offset);
      assert(actual.w == expected.w && actual.h == expected.h);
      assert(actual.dx == expected.dx && actual.dy == expected.dy);
      assert(actual.advance == expected.advance);
    }
  }
  assert(next == font.count);
}

static void checkSparseClock() {
  const SmoothGlyph glyphs[] = {{63, 62, -8, 3, 20, 0}, {4, 7, 7, 1, 5, 10}};
  const uint16_t codes[] = {'0', ':'};
  const SmoothFont sparse = {glyphs, codes, nullptr, 2, 64, 0, 64, 0, 0};
  assert(glyphs[0].dx == -8 && glyphs[1].dx == 7);
  assert(glyphs[0].w == 63 && glyphs[0].h == 62);
  checkLookup(sparse);
}

int main() {
  checkSparseClock();
  for (const auto* font : {&kSmoothHuge, &kSmoothClock, &kSmoothBig, &kSmoothMid,
                           &kSmoothCity, &kSmoothText, &kSmoothSmall})
    checkLookup(*font);
  for (const SmoothFont* font : {&kSmoothSmall, &kSmoothText, &kSmoothCity}) {
    compare(*font, "Кам’янець-Подільський");
    compare(*font, "Мировое время");
    compare(*font, "Practice 1 / UTC+02:00");
    compare(*font, "A🌍B");
    compare(*font, "");
  }
  char out[8];
  smoothFit(kSmoothText, "AЇ", out, 3, 240);
  assert(!strcmp(out, "A"));
  smoothFit(kSmoothText, "A’", out, 3, 240);
  assert(!strcmp(out, "A"));
  smoothFit(kSmoothText, "A🌍", out, 5, 240);
  assert(!strcmp(out, "A"));
  smoothFit(kSmoothText, "A🌍", out, 6, 240);
  assert(!strcmp(out, "A🌍"));
  assert(smoothFit(kSmoothText, nullptr, out, sizeof(out), 240) == 0 && !*out);
}
