#include "MiniRound.h"
#if USP_ROUND_SCREEN
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "Gfx.h"
#include "MiniClockDigits.h"
#include "MiniLargeFont.h"
#include "MiniSmoothColor.h"
#include "MiniSmoothFit.h"
#include "MiniSmoothText.h"

namespace uspmini {
namespace {
constexpr int kMiddle = FrameCanvas::kWidth / 2;
constexpr int kEdge = 181;            // radius of the outer ring
constexpr int kMoreY = 279, kWordY = 298;   // the two lines about the alert
constexpr float kDegree = 3.14159265f / 180;

// Fonts of the texts, from the largest to the smallest.
const SmoothFont* const kFonts[] = {&kLargeTitle, &kLargeText, &kSmoothCity, &kSmoothText,
                                    &kSmoothSmall};
enum FontStep { Title, Large, City, Text, Small, kFontSteps };

/** Half the height of the letters of `font`. */
int halfLetter(const SmoothFont& font) { return font.lineHeight * 3 / 10; }

/** Points free for a line of `font` at row `y` in a circle of `radius`. */
int roomAt(const SmoothFont& font, int y, int radius) {
  const float far = fabsf(float(y - kMiddle)) + halfLetter(font);
  const float square = radius * radius - far * far;
  return square > 0 ? 2 * int(sqrtf(square)) : 0;
}

/** Point at `radius` from the middle in the direction `angle`. */
struct Spot {
  float x, y;
};
Spot spotAt(float angle, float radius) {
  return {kMiddle - 0.5f + radius * sinf(angle * kDegree),
          kMiddle - 0.5f - radius * cosf(angle * kDegree)};
}
/** A line that points to the middle, between two distances from it. */
void ray(FrameCanvas& c, float angle, float from, float to, float width, uint16_t color) {
  const Spot a = spotAt(angle, from), b = spotAt(angle, to);
  c.line(a.x, a.y, b.x, b.y, width, color);
}

void centredText(FrameCanvas& c, const SmoothFont& font, const char* text, int x, int y,
                 uint16_t color) {
  c.text(font, text, x - smoothWidth(font, text) / 2, y, color);
}

/** Centred text in the largest font, from `step` on, that has room for it
 *  in a circle of `radius`. A text too long for the smallest one is cut
 *  and ends with "...". */
void fitted(FrameCanvas& c, const char* text, int y, int step, int radius, uint16_t color) {
  while (step < Small && smoothWidth(*kFonts[step], text) > roomAt(*kFonts[step], y, radius)) ++step;
  const SmoothFont& font = *kFonts[step];
  char shown[96];
  const int room = roomAt(font, y, radius);
  if (smoothWidth(font, text) > room) {
    smoothFit(font, text, shown, sizeof(shown) - 3, room - smoothWidth(font, "..."));
    strcat(shown, "...");
  } else smoothFit(font, text, shown, sizeof(shown), room);
  centredText(c, font, shown, kMiddle, y, color);
}

/** Small dots at the top: Wi-Fi, alerts, weather, power, Shelly. */
void drawDots(FrameCanvas& c, const RoundLook& look, int y) {
  constexpr int kStep = 14;
  int x = kMiddle - (look.dotCount - 1) * kStep / 2;
  for (int i = 0; i < look.dotCount; ++i, x += kStep) c.disc(x, y, 3, look.dots[i]);
}

/** The ring at the edge, wider in an alert. */
void drawRing(FrameCanvas& c, const RoundLook& look) {
  c.ring(kEdge, look.wide ? 14 : 8, 0, 360, look.ring);
}

void sunPicture(FrameCanvas& c, float x, float y, float size, uint16_t color) {
  c.disc(x, y, size * 0.25f, color);
  for (int i = 0; i < 8; ++i) {
    const float dx = sinf(i * 45 * kDegree) * size, dy = cosf(i * 45 * kDegree) * size;
    c.line(x + dx * 0.36f, y + dy * 0.36f, x + dx * 0.47f, y + dy * 0.47f, size * 0.06f, color);
  }
}

void snowPicture(FrameCanvas& c, float x, float y, float size, uint16_t color) {
  const float width = size * 0.06f < 2 ? 2 : size * 0.06f;
  for (int i = 0; i < 6; ++i) {
    const float angle = i * 60 * kDegree;
    const float dx = sinf(angle) * size, dy = cosf(angle) * size;
    c.line(x, y, x + dx * 0.46f, y + dy * 0.46f, width, color);
    for (const float turn : {-60 * kDegree, 60 * kDegree})   // the two twigs of an arm
      c.line(x + dx * 0.28f, y + dy * 0.28f, x + dx * 0.28f + sinf(angle + turn) * size * 0.14f,
             y + dy * 0.28f + cosf(angle + turn) * size * 0.14f, width, color);
  }
}

/** What falls from the cloud, or lies under it. */
void underCloud(FrameCanvas& c, const RoundLook& look, float x, float y, float size,
                Condition weather) {
  const uint16_t sun = gfxTint(0xFE25);
  if (weather == Condition::Storm) {
    c.line(x + size * 0.04f, y + size * 0.16f, x - size * 0.08f, y + size * 0.32f, size * 0.07f, sun);
    c.line(x - size * 0.08f, y + size * 0.32f, x + size * 0.08f, y + size * 0.32f, size * 0.07f, sun);
    c.line(x + size * 0.08f, y + size * 0.32f, x - size * 0.04f, y + size * 0.48f, size * 0.07f, sun);
  } else if (weather == Condition::Fog) {
    for (const float row : {0.30f, 0.43f})
      c.line(x - size * 0.35f, y + size * row, x + size * 0.35f, y + size * row, size * 0.06f, look.muted);
  } else if (weather == Condition::Rain || weather == Condition::Drizzle) {
    for (const float drop : {-0.24f, 0.0f, 0.24f})
      c.line(x + size * (drop + 0.04f), y + size * 0.27f, x + size * (drop - 0.04f),
             y + size * 0.45f, size * 0.06f, look.accent);
  }
}

/** The weather in a picture of `size` points around (x, y). */
void weatherPicture(FrameCanvas& c, const RoundLook& look, float x, float y, float size,
                    Condition weather) {
  const uint16_t cloud = gfxTint(0xBDDF);
  if (weather == Condition::Unknown) return;
  if (weather == Condition::Clear) return sunPicture(c, x, y, size, gfxTint(0xFE25));
  if (weather == Condition::Snow) return snowPicture(c, x, y, size, cloud);
  c.disc(x - size * 0.2f, y - size * 0.06f, size * 0.19f, cloud);
  c.disc(x + size * 0.06f, y - size * 0.16f, size * 0.25f, cloud);
  c.disc(x + size * 0.27f, y - size * 0.02f, size * 0.17f, cloud);
  c.line(x - size * 0.28f, y + size * 0.05f, x + size * 0.31f, y + size * 0.05f, size * 0.2f, cloud);
  underCloud(c, look, x, y, size, weather);
}

/** The two lines about the alert at the bottom. */
void drawState(FrameCanvas& c, const RoundLook& look, int moreY, int wordY, int radius) {
  fitted(c, look.more, moreY, Small, radius, look.muted);
  fitted(c, look.word, wordY, Text, radius, look.state);
}

/** "14:26" with the colon in its own colour. */
void drawTime(FrameCanvas& c, const RoundClock& clock, int y) {
  char one[2] = "";
  int x = kMiddle - smoothWidth(kLargeClock, clock.time) / 2;
  for (const char* p = clock.time; *p; ++p) {
    one[0] = *p;
    x = c.text(kLargeClock, one, x, y, *p == ':' ? clock.colon : clock.digits);
  }
}

/** A small weather picture and the temperature, together in the middle. */
void drawClockWeather(FrameCanvas& c, const RoundLook& look, const RoundClock& clock, int y) {
  if (!clock.degrees[0]) return;
  constexpr int kPicture = 28, kGap = 8;
  const bool picture = clock.icon != Condition::Unknown;
  const int before = picture ? kPicture + kGap : 0;
  const int left = kMiddle - (before + smoothWidth(kSmoothCity, clock.degrees)) / 2;
  if (picture) weatherPicture(c, look, left + kPicture / 2, y, kPicture, clock.icon);
  c.text(kSmoothCity, clock.degrees, left + before, y, look.accent);
}

void drawHourMarks(FrameCanvas& c, uint16_t color) {
  for (int hour = 0; hour < 12; ++hour) {
    const bool quarter = hour % 3 == 0;
    ray(c, hour * 30, quarter ? 130 : 138, 156, quarter ? 7 : 4, color);
  }
}

/** Sun path at the upper edge: from the sunrise on the left to the sunset
 *  on the right, the part that is over in yellow. */
void drawSunPath(FrameCanvas& c, const RoundLook& look, const RoundWeather& weather) {
  if (weather.sunrise < 0 || weather.sunset <= weather.sunrise) return;
  constexpr int kSide = 70, kPath = 169;
  const uint16_t sun = gfxTint(0xFE25);
  c.ring(172, 6, -kSide, kSide, look.tile);
  if (weather.now >= weather.sunrise) {
    const int past = weather.now < weather.sunset ? weather.now : weather.sunset;
    const float at = -kSide + 2.0f * kSide * (past - weather.sunrise) /
                                  (weather.sunset - weather.sunrise);
    c.ring(172, 6, -kSide, at, sun);
    if (weather.now < weather.sunset) {
      const Spot spot = spotAt(at, kPath);
      c.disc(spot.x, spot.y, 9, sun);
    }
  }
  constexpr int kTimeX = 30, kTimeY = 140;
  char time[6] = "";
  writePowerTime(time, weather.sunrise);
  c.text(kSmoothSmall, time, kTimeX, kTimeY, look.muted);
  writePowerTime(time, weather.sunset);
  c.text(kSmoothSmall, time, FrameCanvas::kWidth - kTimeX - smoothWidth(kSmoothSmall, time),
         kTimeY, look.muted);
}

/** Two details on one line, with a space between them. */
void drawDetailPair(FrameCanvas& c, const RoundDetail* pair, int count, int y) {
  constexpr int kGap = 14;
  int width = (count - 1) * kGap;
  for (int i = 0; i < count; ++i) width += smoothWidth(kSmoothSmall, pair[i].text);
  int x = kMiddle - width / 2;
  for (int i = 0; i < count; ++i)
    x = c.text(kSmoothSmall, pair[i].text, x, y, pair[i].color) + kGap;
}

/** The details: small pairs above the days, or large lines without them. */
void drawDetails(FrameCanvas& c, const RoundWeather& weather) {
  if (weather.dayCount) {
    for (int i = 0; i < weather.detailCount; i += 2)
      drawDetailPair(c, weather.details + i, weather.detailCount - i > 1 ? 2 : 1, 167 + i * 8);
    return;
  }
  constexpr int kStep = 25, kRowsMiddle = 219;
  int y = kRowsMiddle - (weather.detailCount - 1) * kStep / 2;
  for (int i = 0; i < weather.detailCount; ++i, y += kStep)
    fitted(c, weather.details[i].text, y, Text, 160, weather.details[i].color);
}

void drawDays(FrameCanvas& c, const RoundLook& look, const RoundWeather& weather) {
  constexpr int kStep = 80, kCardWidth = 74, kTop = 194, kCardHeight = 74;
  int x = kMiddle - (weather.dayCount - 1) * kStep / 2;
  for (int i = 0; i < weather.dayCount; ++i, x += kStep) {
    const auto& day = weather.days[i];
    c.card(x - kCardWidth / 2, kTop, kCardWidth, kCardHeight, 10, look.tile);
    centredText(c, kSmoothSmall, day.date, x, kTop + 14, look.muted);
    centredText(c, kSmoothCity, day.high, x, kTop + 36, look.ink);
    centredText(c, kSmoothText, day.low, x, kTop + 59, look.accent);
  }
}

/** The ring of 24 hours with the plan of today. */
void drawDial(FrameCanvas& c, const RoundLook& look, const RoundPower& power) {
  constexpr float kMinutes = 1440 / 360.0f, kGap = 0.5f, kInner = 147;
  // An alert takes the outer edge.
  const float outer = look.wide ? 170 : kEdge, width = outer - kInner;
  if (look.wide) c.ring(kEdge, 9, 0, 360, look.ring);
  c.ring(outer, width, 0, 360, power.colors[int(PowerSlot::Unknown)]);
  for (int i = 0; power.plan && i < power.plan->count; ++i) {
    const auto& slot = power.plan->slots[i];
    c.ring(outer, width, slot.start / kMinutes + kGap, slot.end / kMinutes - kGap,
           power.colors[int(slot.kind)]);
  }
  for (int hour = 0; hour < 24; hour += 3) {
    char text[3] = "";
    writeClockPair(text, hour);
    const Spot spot = spotAt(hour * 15, 130);
    centredText(c, kSmoothText, text, int(spot.x + 0.5f), int(spot.y + 0.5f), look.muted);
  }
  if (power.now < 0) return;
  ray(c, power.now / kMinutes, 143, outer - 5, 10, look.back);   // a dark edge of the mark
  ray(c, power.now / kMinutes, 143, outer - 5, 6, look.ink);
}
}  // namespace

void sentenceCase(char* text) {
  bool first = true, degrees = false;
  while (*text) {
    const char* next = text;
    const uint16_t code = nextGlyph(next);
    const int bytes = int(next - text);
    if (!first && !degrees) {
      if (code >= 'A' && code <= 'Z') *text = char(code + 32);
      // The letters whose small form is the next one in this list.
      static const char pairs[][2][3] = {{"Ё", "ё"}, {"Є", "є"}, {"І", "і"}, {"Ї", "ї"}, {"Ґ", "ґ"}};
      for (const auto& pair : pairs)
        if (bytes == 2 && !memcmp(text, pair[0], 2)) memcpy(text, pair[1], 2);
      if (code >= 0x410 && code <= 0x42F) {
        const uint16_t small = code + 0x20;
        text[0] = char(0xC0 | small >> 6);
        text[1] = char(0x80 | (small & 0x3F));
      }
    }
    degrees = code == 0xB0;
    first = false;
    text += bytes;
  }
}

void drawRoundClock(FrameCanvas& c, const RoundLook& look, const RoundClock& clock) {
  constexpr int kInside = 150;   // radius free for the texts
  c.clear(look.back);
  drawRing(c, look);
  for (int i = 0; i < 60; ++i) ray(c, i * 6, 154, 162, 3, i <= clock.second ? clock.seconds : look.tile);
  drawDots(c, look, 36);
  fitted(c, clock.address, 50, Small, kInside, look.muted);
  fitted(c, clock.secondClock[0] ? clock.secondClock : clock.update, 68, Text, kInside, clock.secondInk);
  fitted(c, clock.city, 96, City, kInside, clock.cityInk);
  drawTime(c, clock, 158);
  fitted(c, clock.date, 218, City, kInside, clock.dateInk);
  drawClockWeather(c, look, clock, 250);
  drawState(c, look, kMoreY, kWordY, kInside);
}

void drawRoundHands(FrameCanvas& c, const RoundLook& look, const RoundClock& clock) {
  constexpr int kInside = 128;
  c.clear(look.back);
  drawRing(c, look);
  drawHourMarks(c, clock.digits);
  drawDots(c, look, 66);
  fitted(c, clock.date, 88, Text, kInside, clock.dateInk);
  drawClockWeather(c, look, clock, 116);
  fitted(c, clock.secondClock, 142, Small, kInside, clock.secondInk);
  fitted(c, clock.city, 222, Text, kInside, clock.cityInk);
  drawState(c, look, 246, 265, kInside);
  if (clock.hour < 0) return;   // no time: no hands
  const float minute = clock.minute * 6 + (clock.second > 0 ? clock.second * 0.1f : 0);
  const uint16_t hand = gfxTint(0xFC60);
  ray(c, (clock.hour % 12) * 30 + clock.minute * 0.5f, -14, 82, 10, clock.digits);
  ray(c, minute, -18, 128, 6, clock.digits);
  if (clock.second >= 0) ray(c, clock.second * 6, -26, 138, 3, hand);
  c.disc(kMiddle - 0.5f, kMiddle - 0.5f, 8, hand);
}

void drawRoundAlert(FrameCanvas& c, const RoundAlert& alert) {
  constexpr int kInside = 164, kBandTop = 88, kBandHeight = 148;
  c.clear(alert.back);
  c.ring(kEdge, 14, 0, 360, alert.card);
  // The band fills the whole width up to the ring.
  for (int y = kBandTop; y < kBandTop + kBandHeight; ++y) {
    const int half = int(sqrtf(float(kInside + 6) * (kInside + 6) - (y - kMiddle) * (y - kMiddle)));
    c.card(kMiddle - half, y, 2 * half, 1, 0, alert.card);
  }
  fitted(c, alert.time, 58, Large, kInside, alert.light);
  // Rows of the title and of the texts under it, by the number of texts.
  static const uint8_t rows[5][5] = {
      {162}, {135, 190}, {120, 170, 213}, {112, 151, 185, 217}, {108, 142, 168, 194, 219}};
  const uint8_t* y = rows[alert.rowCount];
  fitted(c, alert.title, y[0], Title, kEdge - 5, alert.ink);   // the ring has the same colour
  for (int i = 0; i < alert.rowCount; ++i) {
    const bool place = i + 1 == alert.rowCount;
    const int step = place ? (i ? Text : City) : alert.rowCount > 3 ? City : alert.rowCount > 2 ? Large : Title;
    fitted(c, alert.rows[i], y[i + 1], step, kEdge - 5, alert.ink);
  }
  fitted(c, alert.duration, 262, Large, kInside, alert.light);
  fitted(c, alert.call, 292, City, kInside, alert.light);
  fitted(c, alert.stale, 316, Small, kInside, alert.warning);
}

void drawRoundWeather(FrameCanvas& c, const RoundLook& look, const RoundWeather& weather) {
  constexpr int kInside = 160;
  c.clear(look.back);
  // Without an alert the ring gives way to the path of the sun.
  c.ring(kEdge, 8, look.wide ? 0 : 130, look.wide ? 360 : 230, look.ring);
  drawSunPath(c, look, weather);
  drawDots(c, look, 28);
  fitted(c, weather.city, 48, City, kInside, look.muted);
  if (weather.degrees[0]) {
    weatherPicture(c, look, 100, 104, 62, weather.icon);
    centredText(c, kLargeDegrees, weather.degrees, 212, 102, weather.degreesInk);
  }
  fitted(c, weather.word, weather.degrees[0] ? 148 : 180, Text, kInside, weather.wordInk);
  drawDetails(c, weather);
  drawDays(c, look, weather);
  drawState(c, look, kMoreY, kWordY, kInside);
}

void drawRoundPower(FrameCanvas& c, const RoundLook& look, const RoundPower& power) {
  constexpr int kInside = 116;   // inside the hours of the dial
  c.clear(look.back);
  drawDial(c, look, power);
  drawDots(c, look, 76);
  fitted(c, power.title, 98, Text, kInside, look.muted);
  fitted(c, power.word, 132, Text, kInside, power.wordInk);
  centredText(c, kSmoothClock, power.left, kMiddle, 176, look.ink);
  fitted(c, power.until, 218, City, kInside, look.ink);
  fitted(c, power.time, 244, Text, kInside, look.muted);
  fitted(c, look.word, 265, Small, kInside, look.state);
}

}  // namespace uspmini
#endif  // USP_ROUND_SCREEN
