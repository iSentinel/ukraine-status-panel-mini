#include "MiniSquare.h"
#if USP_SQUARE_SCREEN
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include "Gfx.h"
#include "MiniClockDigits.h"
#include "MiniGlassMenu.h"
#include "MiniOutlineFont.h"

namespace uspmini {
namespace {
constexpr int kMiddle = kSquare / 2;
constexpr int kHeadY = 36, kHeadLeft = 36, kHeadRight = 444;   // the line at the top
constexpr int kStateTop = 416, kStateHeight = 46;

/** The background, with a coloured edge while an alert is on. */
void startScreen(FrameCanvas& c, const RoundLook& look) {
  constexpr int kEdge = 10;
  if (!look.wide) return c.clear(look.back);
  c.clear(look.ring);
  c.card(kEdge, kEdge, kSquare - 2 * kEdge, kSquare - 2 * kEdge, kSquareCorner - kEdge, look.back);
}

/** The title on the left and the time on the right. */
void drawHead(FrameCanvas& c, const RoundLook& look, const char* title, const char* time) {
  squareText(c, kHeadLeft, kHeadY, {title, 25, look.ink, Side::Left, 300});
  squareText(c, kHeadRight, kHeadY, {time, 25, look.ink, Side::Right});
}

/** Small dots for what needs a look, from x to the left. */
void drawDots(FrameCanvas& c, const RoundLook& look, int x, int y) {
  for (int i = 0; i < look.dotCount; ++i) c.disc(x - i * 16, y, 4.5f, look.dots[i]);
}

/** "14:26" with the colon in its own colour. */
void drawTime(FrameCanvas& c, const RoundClock& clock, int middle) {
  constexpr float kSize = 138;
  const Picture picture{c.pixels(), kSquare, kSquare};
  float x = kMiddle - outlineWidth(kOutlineText, clock.time, kSize) / 2;
  char one[2] = "";
  for (const char* p = clock.time; *p; ++p) {
    one[0] = *p;
    x = outlineText(picture, kOutlineText, one, x, middle, kSize, *p == ':' ? clock.colon : clock.digits);
  }
}

/** A part of a band: a coloured edge around a dark middle. The band stands at
 *  one place all day, and the middle of its points would never rest. */
void bandPart(FrameCanvas& c, int x, int y, int w, int h, uint16_t color) {
  constexpr int kEdge = 2, kInside = 4;   // the middle has 4 of 15 parts of the colour
  const int radius = w > 10 ? 5 : 1;
  c.card(x, y, w, h, radius, color);
  if (w > 4 * kEdge)
    c.card(x + kEdge, y + kEdge, w - 2 * kEdge, h - 2 * kEdge, radius > kEdge ? radius - kEdge : 0,
           squareMix(color, 0, kInside));
}

/** A plan of 24 hours as a band; `now` is a minute or -1. */
void drawBand(FrameCanvas& c, const RoundPower& colors, const PowerDay* plan, int x, int y, int w,
              int h, int now, uint16_t mark) {
  constexpr int kGap = 1, kDay = 1440;
  const uint16_t unknown = colors.colors[int(PowerSlot::Unknown)];
  bandPart(c, x + kGap, y, w - 2 * kGap, h, unknown);
  // The worst comes last: a cut stays seen where short parts share one point.
  for (const PowerSlot kind : {PowerSlot::NotPlanned, PowerSlot::Possible, PowerSlot::Off}) {
    for (int i = 0; plan && i < plan->count; ++i) {
      const PowerInterval& slot = plan->slots[i];
      if (slot.kind != kind) continue;
      // At least one point of the band, and no gaps beside a narrow part.
      const int from = x + std::min(w * slot.start / kDay, w - 1);
      const int width = std::max(x + w * slot.end / kDay - from, 1);
      const int gap = width > 2 * kGap ? kGap : 0;
      c.card(from, y, width, h, 0, 0);   // nothing of the line around the unknown day
      bandPart(c, from + gap, y, width - 2 * gap, h, colors.colors[int(kind)]);
    }
  }
  if (now >= 0) c.card(x + w * now / kDay - 3, y - 7, 6, h + 14, 3, mark);
}

void homeWeather(FrameCanvas& c, const RoundLook& look, const SquareHome& home) {
  constexpr Area at = kHomeWeatherArea;
  constexpr int kCentre = at.x + at.w / 2;
  const RoundWeather& w = home.weather;
  c.card(at.x, at.y, at.w, at.h, 22, look.tile);
  squareText(c, 34, 244, {w.city, 17, look.muted, Side::Left, 184});
  if (w.degrees[0]) {
    weatherPicture(c, look, 66, 298, 56, w.icon);
    squareText(c, 218, 298, {w.degrees, 58, w.degreesInk, Side::Right, 118});
  }
  squareText(c, kCentre, 348, {w.word, 20, w.wordInk, Side::Middle, 192});
  squareText(c, kCentre, 378, {home.range, 15, squareInks().cold, Side::Middle, 192});
}

void homePower(FrameCanvas& c, const RoundLook& look, const SquareHome& home) {
  constexpr Area at = kHomePowerArea;
  constexpr int kCentre = at.x + at.w / 2;
  const RoundPower& p = home.power;
  c.card(at.x, at.y, at.w, at.h, 22, look.tile);
  squareText(c, 262, 244, {p.title, 17, look.muted, Side::Left, 156});
  squareSign(c, Sign::Bolt, 440, 244, 24, p.off ? squareInks().cut : squareInks().good);
  squareText(c, kCentre, 292, {p.left, 50, look.ink, Side::Middle});
  // Without a known change there is the reason: "Графік недоступний".
  const bool known = home.change[0];
  squareText(c, kCentre, 336, {known ? home.change : p.word, 17,
                               known ? (p.off ? squareInks().cut : look.muted) : p.wordInk,
                               Side::Middle, 196});
  drawBand(c, p, p.plan, 262, 366, 184, 18, p.now, look.ink);
}

/** The row under the time: the second clock or a newer firmware. */
void homeNote(FrameCanvas& c, const RoundLook& look, const RoundClock& clock) {
  const bool second = clock.secondClock[0];
  squareText(c, kMiddle, 200, {second ? clock.secondClock : clock.update, 17,
                               second ? clock.secondInk : look.accent, Side::Middle, 420});
}

/** A small mark runs along a faint line: a bar that fills would light its
 *  first points nearly all the time. */
void homeSeconds(FrameCanvas& c, const RoundLook& look, const RoundClock& clock) {
  constexpr int kLeft = 40, kWidth = 400, kY = 186, kMark = 10, kLast = 59;
  if (clock.second < 0) return;
  c.card(kLeft, kY, kWidth, 1, 0, look.tile);
  const int second = clock.second < kLast ? clock.second : kLast;   // 60: a leap second
  c.card(kLeft + (kWidth - kMark) * second / kLast, kY - 2, kMark, 5, 2, clock.seconds);
}

/** Icon, temperature, and what it feels like. */
void weatherNow(FrameCanvas& c, const RoundLook& look, const RoundWeather& w) {
  if (!w.degrees[0]) {
    squareText(c, kMiddle, 124, {w.word, 30, w.wordInk, Side::Middle, 420});
    return;
  }
  weatherPicture(c, look, 86, 124, 104, w.icon);
  const float width = squareText(c, 156, 124, {w.degrees, 96, w.degreesInk, Side::Left, 190});
  const int room = 456 - 156 - int(width) - 12;
  squareText(c, 456, 102, {w.word, 24, w.wordInk, Side::Right, room});
  if (w.detailCount)
    squareText(c, 456, 136, {w.details[0].text, 20, w.details[0].color, Side::Right, room});
}

/** The other details: two in a row above the path of the sun. */
void weatherDetails(FrameCanvas& c, const RoundWeather& w) {
  int left = w.detailCount - 1;
  for (int i = 1, y = left > 2 ? 186 : 208; i < w.detailCount; i += 2, y += 25) {
    squareText(c, 24, y, {w.details[i].text, 18, w.details[i].color, Side::Left, 210});
    if (i + 1 < w.detailCount)
      squareText(c, 456, y, {w.details[i + 1].text, 18, w.details[i + 1].color, Side::Right, 210});
  }
}

/** The sun on its way from sunrise to sunset. */
void weatherSun(FrameCanvas& c, const RoundLook& look, const RoundWeather& w) {
  constexpr int kLeft = 86, kWidth = 308, kY = 242;
  if (w.sunrise < 0 || w.sunset <= w.sunrise) return;
  char time[6];
  writePowerTime(time, unsigned(w.sunrise));
  squareText(c, 24, kY, {time, 16, look.muted});
  writePowerTime(time, unsigned(w.sunset));
  squareText(c, 456, kY, {time, 16, look.muted, Side::Right});
  c.line(kLeft, kY, kLeft + kWidth, kY, 5, look.tile);
  if (w.now < w.sunrise || w.now > w.sunset) return;
  const float x = kLeft + float(kWidth) * (w.now - w.sunrise) / (w.sunset - w.sunrise);
  c.line(kLeft, kY, x, kY, 5, squareInks().sun);
  c.disc(x, kY, 10, squareInks().sun);
}

void weatherDays(FrameCanvas& c, const RoundLook& look, const SquareWeather& page) {
  constexpr int kStep = 152, kTop = 270, kWidth = 144, kHeight = 134;
  for (int i = 0; i < page.weather.dayCount; ++i) {
    const auto& day = page.weather.days[i];
    const int x = 16 + kStep * i;
    c.card(x, kTop, kWidth, kHeight, 22, look.tile);
    squareText(c, x + kWidth / 2, 291, {day.date, 17, look.muted, Side::Middle, 124});
    weatherPicture(c, look, x + 38, 346, 48, page.days[i]);
    squareText(c, x + 132, 332, {day.high, 30, look.ink, Side::Right, 74});
    squareText(c, x + 132, 372, {day.low, 24, squareInks().cold, Side::Right, 74});
  }
}

/** All the rows of an alert but the last, which is the place, in one. */
void joinRows(const RoundAlert& a, char (&out)[160]) {
  out[0] = 0;
  for (int i = 0; i + 1 < a.rowCount; ++i) {
    if (i) strlcat(out, " · ", sizeof(out));
    strlcat(out, a.rows[i], sizeof(out));
  }
}
const char* alertPlace(const RoundAlert& a) { return a.rowCount ? a.rows[a.rowCount - 1] : ""; }

/** The first minute: the whole glass in the colour of the threat. */
void alertFirst(FrameCanvas& c, const RoundAlert& a) {
  c.clear(a.card);
  squareText(c, 40, 42, {a.time, 30, a.ink});
  squareText(c, 440, 42, {alertPlace(a), 26, a.ink, Side::Right, 270});
  squareText(c, kMiddle, 142, {a.title, 78, a.ink, Side::Middle, 440});
  const int rows = a.rowCount > 1 ? a.rowCount - 1 : 0;
  const float size = rows > 2 ? 30 : rows > 1 ? 44 : 62;
  const int step = int(size * 1.15f);
  for (int i = 0, y = 236 - (rows - 1) * step / 2; i < rows; ++i, y += step)
    squareText(c, kMiddle, y, {a.rows[i], size, a.ink, Side::Middle, 440});
  if (a.call[0]) {
    c.card(16, 300, 448, 100, 26, a.back);
    squareText(c, kMiddle, a.stale[0] ? 334 : 350, {a.call, 48, a.light, Side::Middle, 420});
    squareText(c, kMiddle, 378, {a.stale, 20, a.warning, Side::Middle, 420});
  }
  squareText(c, kMiddle, 438, {a.duration, 38, a.ink, Side::Middle});
}

/** Later: black with a coloured edge, so the points of the glass rest. */
void alertLater(FrameCanvas& c, const SquareAlert& page) {
  const RoundAlert& a = page.alert;
  constexpr int kMapWidth = 300;
  // A thin line stands away from the edge, or the pixel shift would hide it.
  constexpr int kLine = 8;
  const int edge = page.rests ? kLine + 3 : 14;
  const uint16_t ink = page.rests ? a.light : a.ink;
  const uint16_t pale = squareMix(a.card, 0xFFFF, 8);
  char rows[160];
  joinRows(a, rows);
  if (rows[0]) strlcat(rows, " · ", sizeof(rows));
  strlcat(rows, alertPlace(a), sizeof(rows));
  c.clear(page.rests ? 0 : a.card);
  if (page.rests) c.card(kLine, kLine, kSquare - 2 * kLine, kSquare - 2 * kLine, kSquareCorner - kLine, a.card);
  c.card(edge, edge, kSquare - 2 * edge, kSquare - 2 * edge, kSquareCorner - edge, 0);
  if (!page.rests) c.card(30, 30, 420, 92, 42, a.card);
  squareText(c, kMiddle, 60, {a.title, 34, page.rests ? pale : ink, Side::Middle, 380});
  squareText(c, kMiddle, 97, {rows, 22, ink, Side::Middle, 384});
  if (!page.map || !drawSquareMap(c, *page.map, 90, 134, kMapWidth))
    squareSign(c, Sign::Drone, kMiddle, 232, 120, squareMix(a.card, 0, 8));
  squareText(c, 36, 378, {a.time, 50, a.light});
  squareText(c, 444, a.stale[0] ? 366 : 378, {a.duration, 32, pale, Side::Right});
  squareText(c, 444, 398, {a.stale, 16, a.warning, Side::Right, 220});
  squareText(c, kMiddle, 436, {a.call, 23, a.light, Side::Middle, 390});
}

/** The charge of the last 24 hours, as an area. */
void batteryChart(FrameCanvas& c, const RoundLook& look, const BatteryDay& day) {
  constexpr int kLeft = 28, kWidth = 424, kBottom = 382, kHeight = 74;
  const uint16_t line = squareInks().good, area = squareMix(line, look.back, 3);
  const int skipped = BatteryDay::kPoints - day.count();   // not measured yet
  float beforeX = -1, beforeY = 0;
  for (int i = 0; i < day.count(); ++i) {
    const uint8_t value = day.at(uint8_t(i));
    if (value == BatteryDay::kUnknown) { beforeX = -1; continue; }
    const float x = kLeft + float(kWidth) * (skipped + i) / (BatteryDay::kPoints - 1);
    const float y = kBottom - float(kHeight) * value / 100;
    for (float at = beforeX < 0 ? x : beforeX; at <= x; ++at) {
      const float part = beforeX < 0 ? 1 : (at - beforeX) / (x - beforeX);
      const int top = int(beforeX < 0 ? y : beforeY + (y - beforeY) * part);
      c.card(int(at), top, 1, kBottom - top, 0, area);
    }
    if (beforeX >= 0) c.line(beforeX, beforeY, x, y, 4, line);
    beforeX = x;
    beforeY = y;
  }
  c.line(kLeft, kBottom, kLeft + kWidth, kBottom, 2, look.muted);
}
}  // namespace

SquareInks squareInks() { return {gfxTint(0x2DE7), gfxTint(0xFC60), gfxTint(0x4DBF), gfxTint(0xFE25)}; }

void squareState(FrameCanvas& c, const RoundLook& look) {
  constexpr int kLeft = 22, kWidth = 436, kY = kStateTop + kStateHeight / 2, kGap = 18;
  constexpr float kWord = 21, kMore = 18;
  if (!look.word[0]) return;
  const uint16_t back = look.wide ? look.ring : look.quiet ? look.back : squareMix(look.state, look.back, 2);
  const uint16_t ink = look.wide ? readableOn(back) : look.quiet ? squareMix(look.state, look.back, 7) : look.state;
  const uint16_t muted = look.quiet ? squareMix(look.muted, look.back, 7) : look.muted;
  c.card(kLeft, kStateTop, kWidth, kStateHeight, kStateHeight / 2, back);
  c.disc(52, kY, 7, ink);
  if (look.quiet) c.disc(52, kY, 5.5f, back);   // only a thin circle
  constexpr int kRoom = 432 - 70;
  const float word = outlineWidth(kOutlineText, look.word, kWord);
  const float more = look.more[0] ? kGap + outlineWidth(kOutlineText, look.more, kMore) : 0;
  const float part = fminf(1, fmaxf(.76f, kRoom / (word + more)));   // both get smaller together
  const int used = int(squareText(c, 70, kY, {look.word, kWord * part, ink, Side::Left, kRoom}));
  if (kRoom - used - kGap > 40)
    squareText(c, 432, kY, {look.more, kMore * part, look.wide ? ink : muted, Side::Right,
                            kRoom - used - kGap});
}

void drawSquareHome(FrameCanvas& c, const RoundLook& look, const SquareHome& home) {
  startScreen(c, look);
  const int right = home.battery.shown ? 404 : 454;
  squareText(c, kHeadLeft, kHeadY, {home.clock.date, 21, home.clock.dateInk, Side::Left,
                                    right - 60 - 16 * look.dotCount - kHeadLeft});
  drawDots(c, look, right - 64, kHeadY);
  squareWifi(c, right - 32, kHeadY - 2, home.wifi ? look.muted : C_RED);
  squareBattery(c, 404, kHeadY, home.battery, look.muted, look.back);
  drawTime(c, home.clock, 120);
  homeSeconds(c, look, home.clock);
  homeNote(c, look, home.clock);
  homeWeather(c, look, home);
  homePower(c, look, home);
  squareState(c, look);
}

void drawSquarePower(FrameCanvas& c, const RoundLook& look, const SquarePower& page) {
  const RoundPower& p = page.power;
  startScreen(c, look);
  drawHead(c, look, p.title, p.time);
  c.card(16, 58, 448, 122, 22, look.tile);
  squareText(c, 36, 84, {p.word, 19, p.wordInk, Side::Left, 408});
  squareText(c, 36, 137, {p.left, 62, look.ink});
  squareText(c, 444, 118, {page.change, 18, look.muted, Side::Right, 200});
  squareText(c, 444, 148, {page.at, 27, p.off ? squareInks().good : squareInks().cut, Side::Right, 200});
  const PowerDay* plans[] = {p.plan, page.tomorrow};
  for (int i = 0; i < 2; ++i) {
    const int y = 204 + 104 * i;
    squareText(c, 24, y + 8, {page.names[i], 19, look.ink});
    squareText(c, 456, y + 8, {page.totals[i], 17, look.muted, Side::Right, 300});
    drawBand(c, p, plans[i], 24, y + 28, 432, 34, i ? -1 : p.now, look.ink);
    char hour[3] = "";
    for (int at = 0; at <= 24; at += 4) {
      writeClockPair(hour, unsigned(at));
      squareText(c, 24 + 18 * at, y + 78, {hour, 15, look.muted,
                                           at == 0 ? Side::Left : at == 24 ? Side::Right : Side::Middle});
    }
  }
  squareState(c, look);
}

void drawSquareWeather(FrameCanvas& c, const RoundLook& look, const SquareWeather& page) {
  startScreen(c, look);
  drawHead(c, look, page.weather.city, page.time);
  weatherNow(c, look, page.weather);
  weatherDetails(c, page.weather);
  weatherSun(c, look, page.weather);
  weatherDays(c, look, page);
  squareState(c, look);
}

void drawSquareAlert(FrameCanvas& c, const SquareAlert& page) {
  if (page.first) alertFirst(c, page.alert);
  else alertLater(c, page);
}

void drawSquareMapPage(FrameCanvas& c, const RoundLook& look, const SquareMapPage& page) {
  startScreen(c, look);
  drawHead(c, look, page.title, page.time);
  drawSquareMap(c, page.map, 14, 60, kSquareMapWidth);
  const float width = squareText(c, 24, 296, {page.count, 44, look.ink});
  for (int i = 0; i < 2 && page.count[0]; ++i)
    squareText(c, 32 + int(width), 288 + 20 * i, {page.areas[i], 15, look.muted, Side::Left, 110});
  squareText(c, 24, 340, {page.age, 14, page.old ? C_YELLOW : look.muted, Side::Left, 190});
  float x = 24;
  for (int i = 0; i < page.legendCount; ++i) {
    squareThreat(c, page.legend[i].kind, x + 13, 386, 26);
    x += 32 + squareText(c, int(x) + 32, 386, {page.legend[i].word, 16, look.ink}) + 14;
  }
  squareState(c, look);
}

void drawSquareBattery(FrameCanvas& c, const RoundLook& look, const SquareBatteryPage& page) {
  const BatteryLook& b = page.battery;
  const uint16_t charge = b.external ? squareInks().good : b.percent <= 15 ? C_RED : squareInks().cut;
  startScreen(c, look);
  drawHead(c, look, page.title, page.time);
  c.card(24, 74, 176, 92, 18, look.muted);
  c.card(28, 78, 168, 84, 14, look.back);
  c.card(202, 102, 10, 36, 4, look.muted);
  const int width = 156 * b.percent / 100;
  if (width > 1) c.card(34, 84, width, 72, width > 24 ? 11 : width / 2, charge);
  char percent[8];
  snprintf(percent, sizeof(percent), "%u%%", unsigned(b.percent));
  squareText(c, 456, 104, {percent, 66, look.ink, Side::Right, 230});
  squareText(c, 456, 156, {page.state, 17, charge, Side::Right, 236});
  for (int i = 0; i < 2; ++i) {
    const int x = 16 + 228 * i;
    c.card(x, 186, 220, 76, 22, look.tile);
    squareText(c, x + 110, 212, {page.facts[i].value, 24, look.ink, Side::Middle, 196});
    squareText(c, x + 110, 241, {page.facts[i].label, 15, look.muted, Side::Middle, 196});
  }
  squareText(c, 24, 284, {page.chart, 17, look.muted});
  if (page.day) batteryChart(c, look, *page.day);
  squareText(c, 28, 399, {page.from, 14, look.muted});
  squareText(c, 452, 399, {page.now, 14, look.muted, Side::Right});
  squareState(c, look);
}

void drawSquareNight(FrameCanvas& c, const RoundLook& look, const RoundClock& clock, NightPlace at) {
  constexpr uint16_t kTime = 0x5B2E, kDegrees = 0x3A09;   // dim greys
  c.clear(0);
  squareText(c, at.x, at.y, {clock.time, 96, gfxTint(kTime), Side::Middle});
  squareText(c, at.x, at.y + 68, {clock.degrees, 28, gfxTint(kDegrees), Side::Middle});
  if (look.word[0]) c.disc(at.x, at.y + 104, 6, squareMix(look.state, 0, 6));
}
}  // namespace uspmini
#endif  // USP_SQUARE_SCREEN
