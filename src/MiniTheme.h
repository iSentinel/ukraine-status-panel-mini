#pragma once
// Colour themes of the panel's screens (setting "miniTheme").
//
// A theme is five colours: texts, background, cards, titles and notes. The
// colours that mean something are the same in every theme: green, yellow
// and red states, the outage plan, the alert map and the weather pictures.
// A screen coloured by an alert always has the usual theme, so an alert
// looks the same for everybody.
//
// To add a theme: a name in Theme, a row in kThemeColors, an option of the
// list "miniTheme" in src/webui.html. tests/test_theme.cpp then checks that
// its texts can be read.
//
// In every build unless it sets -D USP_MINI_THEMES=0; such a build has only
// the usual theme and ignores the saved setting.
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

#ifndef USP_MINI_THEMES
#define USP_MINI_THEMES 1
#endif

namespace uspmini {

/** The themes. The numbers are stored in the settings: never change them. */
enum class Theme : uint8_t {
  Usual = 0,       // dark blue, as before the themes
  Contrast = 1,    // white on black
  BlueYellow = 2,  // deep blue with yellow titles
  Forest = 3,      // dark green
  Warm = 4,        // dark brown with amber titles: little blue light
};
constexpr uint8_t kThemeCount = 5;
constexpr bool validTheme(int value) { return value >= 0 && value < kThemeCount; }

/** What a colour of a theme is for. */
enum class ThemeColor : uint8_t {
  Ink,     // main texts and numbers
  Base,    // background of the screen
  Tile,    // cards on it
  Accent,  // titles and marks
  Muted,   // notes and less important texts
};
constexpr uint8_t kThemeColorCount = 5;

/** The colours of the themes, 5-6-5 bits, in the order of ThemeColor. */
inline constexpr uint16_t kThemeColors[USP_MINI_THEMES ? kThemeCount : 1][kThemeColorCount] USP_FLASH = {
    {0xEF7D, 0x0842, 0x1925, 0x4DFF, 0x9D36},
#if USP_MINI_THEMES
    {0xFFFF, 0x0000, 0x18E3, 0x5EBF, 0xCE59},
    {0xF7BF, 0x0085, 0x092A, 0xFEA7, 0x9DBB},
    {0xE7BD, 0x00A1, 0x0963, 0x6731, 0x9614},
    {0xFF38, 0x1060, 0x28E1, 0xFD87, 0xCD2F},
#endif
};

/** One colour of a theme; of the usual one when `theme` is not known. */
inline uint16_t themeColor(uint8_t theme, ThemeColor color) {
  if (!USP_MINI_THEMES || !validTheme(theme)) theme = 0;
  uint16_t value;
#ifdef ARDUINO
  memcpy_P(&value, &kThemeColors[theme][uint8_t(color)], sizeof(value));
#else
  value = kThemeColors[theme][uint8_t(color)];
#endif
  return value;
}

}  // namespace uspmini
