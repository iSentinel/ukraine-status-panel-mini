// Checks the colour themes (src/MiniTheme.h) on a computer: every text of a
// theme, and the colours that stay the same in all themes, can be read on
// the background and on the cards. The usual theme has not changed.
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_theme.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <initializer_list>
#include "MiniClockLook.h"   // contrastX100()
#include "MiniTheme.h"

using namespace uspmini;

namespace {

int failed = 0;

/** Prints one check and counts it when it failed. */
void check(const char* name, bool ok) {
  std::printf("%-50s %s\n", name, ok ? "PASS" : "FAIL");
  if (!ok) ++failed;
}

/** True when `color` is easy to read on the background and the cards. */
bool readableOn(uint8_t theme, uint16_t color, uint32_t least) {
  bool ok = true;
  for (ThemeColor under : {ThemeColor::Base, ThemeColor::Tile}) {
    const uint32_t contrast = contrastX100(color, themeColor(theme, under));
    if (contrast >= least) continue;
    std::printf("theme %u: colour 0x%04X has a contrast of %u only\n", theme, color, unsigned(contrast));
    ok = false;
  }
  return ok;
}

}  // namespace

int main() {
  check("the usual theme is as before",
        themeColor(0, ThemeColor::Ink) == 0xEF7D && themeColor(0, ThemeColor::Base) == 0x0842 &&
            themeColor(0, ThemeColor::Tile) == 0x1925 && themeColor(0, ThemeColor::Accent) == 0x4DFF &&
            themeColor(0, ThemeColor::Muted) == 0x9D36);
  check("an unknown theme gives the usual one",
        themeColor(kThemeCount, ThemeColor::Ink) == 0xEF7D && themeColor(255, ThemeColor::Base) == 0x0842);
  check("only known numbers are taken", validTheme(0) && validTheme(kThemeCount - 1) &&
                                            !validTheme(-1) && !validTheme(kThemeCount));
  bool texts = true, states = true, alerts = true;
  for (uint8_t t = 0; t < kThemeCount; ++t) {
    for (ThemeColor c : {ThemeColor::Ink, ThemeColor::Accent, ThemeColor::Muted})
      texts &= readableOn(t, themeColor(t, c), kSmallTextContrast);
    // Green, yellow, gold and orange texts, and red ones, which are large.
    for (uint16_t c : {0x07E0, 0xFFE0, 0xFE40, 0xFC60}) states &= readableOn(t, c, kSmallTextContrast);
    states &= readableOn(t, 0xF800, kLargeTextContrast);
    // The backgrounds of the alerts: yellow, red and purple level.
    for (uint16_t c : {0x6280, 0x7801, 0x38AC}) alerts &= themeColor(t, ThemeColor::Base) != c;
  }
  check("texts of every theme are readable", texts);
  check("state colours are readable in every theme", states);
  check("no theme has the background of an alert", alerts);
  std::printf("%d failed\n", failed);
  return failed ? 1 : 0;
}
