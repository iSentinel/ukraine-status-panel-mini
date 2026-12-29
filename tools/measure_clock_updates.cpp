// Host experiment only. Compare redrawing :SS with a changed-cell update.
// Compile with g++ -std=c++17 -O2 -Isrc tools/measure_clock_updates.cpp -o /tmp/clock
#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
#include "MiniClockDigits.h"
#include "MiniSmoothColor.h"
#include "MiniSmoothFit.h"
#include "MiniSmoothRows.h"

namespace {
struct Counts {
  unsigned windows = 0, writes = 0, pixels = 0;
};

using Frame = std::array<std::vector<uint16_t>, 3>;

void paint(const SmoothFont& font, char digit, uint16_t colour,
           std::vector<uint16_t>& cell, Counts& totals) {
  const auto* g = uspmini::smoothGlyphAtCode(font, digit);
  if (!g || !g->advance) throw std::runtime_error("Missing character");
  uint16_t palette[16];
  for (unsigned i = 0; i < 16; ++i) palette[i] = uspmini::smoothMix(colour, 0, i);
  cell.clear();
  ++totals.windows;
  uspmini::smoothRows(font, *g, palette, [&](uint16_t* data, int n) {
    ++totals.writes;
    totals.pixels += n;
    cell.insert(cell.end(), data, data + n);
    std::fill_n(data, n, 0);  // Drivers may modify the buffer.
  });
  if (cell.size() != unsigned(g->advance * (font.inkBottom - font.inkTop)))
    throw std::runtime_error("Incomplete cell");
}

struct Trial {
  Frame full, changed;
  Counts before, after;
  char previous[4] = {};

  void tick(int second, bool repaint, uint16_t ink = 0xffff) {
    tm now{};
    now.tm_sec = second;
    char hm[6], ss[4];
    uspmini::writeClockParts(hm, ss, now);
    for (int i = 0; i < 3; ++i) {
      const auto colour = uint16_t(i ? ink : 0x7bef);
      paint(font, ss[i], colour, full[i], before);
      if (repaint || previous[i] != ss[i])
        paint(font, ss[i], colour, changed[i], after);
    }
    if (full != changed) throw std::runtime_error("Different pixels");
    std::memcpy(previous, ss, sizeof(ss));
  }

  const SmoothFont& font;
  explicit Trial(const SmoothFont& f) : font(f) {
    const auto* first = uspmini::smoothGlyphAtCode(font, '0');
    for (char digit = '0'; digit <= '9'; ++digit) {
      const auto* g = uspmini::smoothGlyphAtCode(font, digit);
      if (!first || !g || first->advance != g->advance)
        throw std::runtime_error("Digits must have equal widths");
    }
  }
};

void measure(const SmoothFont& font, const char* name) {
  Trial run(font);
  for (int second = 0; second < 60; ++second) run.tick(second, second == 0);
  std::cout << name << " windows " << run.before.windows << " -> " << run.after.windows
            << ", writes " << run.before.writes << " -> " << run.after.writes
            << ", RGB565 bytes " << run.before.pixels * 2 << " -> "
            << run.after.pixels * 2 << '\n';
  // Additional correctness checks outside the measured interval.
  run.tick(0, true);
  for (int second : {5, 9, 14, 41, 21, 21, 1, 59}) run.tick(second, false);
  run.tick(59, true, 0x07e0);
}
}  // namespace

int main() {
  try {
    measure(kSmoothBig, "38 px");
    measure(kSmoothMid, "24 px");
    std::cout << "PASS equal seconds pixels\n";
  } catch (const std::exception& error) {
    std::cerr << "FAIL " << error.what() << '\n';
    return 1;
  }
}
