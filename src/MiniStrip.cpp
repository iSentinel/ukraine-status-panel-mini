#include "MiniStrip.h"
#if USP_STRIP_SCREEN
#include <math.h>
#include <string.h>
#include "Gfx.h"
#include "MiniClockDigits.h"
#include "MiniOutlineFont.h"
#include "MiniShrink.h"
#include "MiniSquareParts.h"

namespace uspmini {
namespace {
constexpr int kWidth = FrameCanvas::kWidth, kHeight = FrameCanvas::kHeight;
static_assert(kWidth == 640 && kHeight == 172, "made for 640 x 172 points");
constexpr int kTop = 14, kBottom = 158, kLeft = 20, kRight = 626;   // clear of the edge

/** A place on the glass. */
struct Box { int x, y, w, h; };

bool s_smallOn = false;      // a screen of 240 x 240 points is on the glass
bool s_besideNew = false;    // what stands beside it changed
bool s_besideOn = false;     // there is something to put beside it
RoundLook s_look;
RoundClock s_clock;

/** The background. The state of the alert is a line at the lower edge; while
 *  an alert is on, all the edges have its colour. */
void startScreen(FrameCanvas& c, const RoundLook& look) {
  constexpr int kEdge = 8, kLine = 4;
  c.clear(look.wide ? look.ring : look.back);
  if (look.wide) c.card(kEdge, kEdge, kWidth - 2 * kEdge, kHeight - 2 * kEdge, 12, look.back);
  else c.card(0, kHeight - kLine, kWidth, kLine, 0, look.ring);
}

/** "14:26" with the colon in its own colour, its middle at (x, y). */
void drawTime(FrameCanvas& c, const RoundClock& clock, int x, int y, float size) {
  const Picture picture{c.pixels(), kWidth, kHeight};
  float at = x - outlineWidth(kOutlineText, clock.time, size) / 2;
  char one[2] = "";
  for (const char* p = clock.time; *p; ++p) {
    one[0] = *p;
    at = outlineText(picture, kOutlineText, one, at, y, size, *p == ':' ? clock.colon : clock.digits);
  }
}

/** The state of the alert in two lines. */
void drawState(FrameCanvas& c, const RoundLook& look, const Box& at) {
  if (!look.word[0]) return;
  const uint16_t back = look.wide ? look.ring : squareMix(look.state, look.back, 2);
  const uint16_t ink = look.wide ? readableOn(back) : look.state;
  const int middle = at.y + at.h / 2, text = at.x + 40, room = at.w - 54;
  const int apart = look.more[0] ? 13 : 0;   // one line stands in the middle
  c.card(at.x, at.y, at.w, at.h, 16, back);
  c.disc(at.x + 22, middle - apart, 7, ink);
  squareText(c, text, middle - apart, {look.word, 22, ink, Side::Left, room});
  squareText(c, text, middle + apart, {look.more, 17, look.wide ? ink : look.muted, Side::Left, room});
}

/** The weather and the small texts of the clock. */
void drawNow(FrameCanvas& c, const RoundLook& look, const RoundClock& clock, const Box& at) {
  const int middle = at.y + at.h / 2, right = at.x + at.w - 14;
  int left = at.x + 14;
  c.card(at.x, at.y, at.w, at.h, 16, look.tile);
  if (clock.degrees[0]) {
    weatherPicture(c, look, at.x + 34, middle, 44, clock.icon);
    left = at.x + 72 + int(squareText(c, at.x + 62, middle, {clock.degrees, 34, look.ink, Side::Left, 90}));
  }
  const bool second = clock.secondClock[0];
  const char* note = second ? clock.secondClock : clock.update[0] ? clock.update : clock.address;
  const uint16_t noteInk = second ? clock.secondInk : clock.update[0] ? look.accent : look.muted;
  const int room = right - left;
  squareText(c, right, middle - 13, {clock.city, 20, clock.cityInk, Side::Right, room});
  squareText(c, right, middle + 14, {note, 15, noteInk, Side::Right, room});
}

/** Small dots for the services that need a look. */
void drawDots(FrameCanvas& c, const RoundLook& look, int x, int y) {
  for (int i = 0; i < look.dotCount; ++i) c.disc(x, y + i * 14, 4, look.dots[i]);
}

/** Icon, temperature and the words for it. */
void weatherNow(FrameCanvas& c, const RoundLook& look, const RoundWeather& w) {
  squareText(c, kLeft, 28, {w.city, 19, look.ink, Side::Left, 240});
  if (w.degrees[0]) {
    weatherPicture(c, look, 62, 88, 80, w.icon);
    squareText(c, 116, 88, {w.degrees, 72, w.degreesInk, Side::Left, 150});
  }
  squareText(c, kLeft, 145, {w.word, 20, w.wordInk, Side::Left, 240});
}

/** The plan of a day as a band of 24 hours; `now` is a minute or -1. */
void drawBand(FrameCanvas& c, const RoundPower& colors, const PowerDay* plan, const Box& at, int now,
              uint16_t mark) {
  constexpr int kDay = 1440;
  c.card(at.x, at.y, at.w, at.h, 4, colors.colors[int(PowerSlot::Unknown)]);
  for (int i = 0; plan && i < plan->count; ++i) {
    const PowerInterval& slot = plan->slots[i];
    const int from = at.x + at.w * slot.start / kDay, to = at.x + at.w * slot.end / kDay;
    c.card(from, at.y, to - from - 1, at.h, to - from > 12 ? 4 : 1, colors.colors[int(slot.kind)]);
  }
  if (now >= 0) c.card(at.x + at.w * now / kDay - 2, at.y - 5, 5, at.h + 10, 2, mark);
}

/** "ПРЯМУЙТЕ В УКРИТТЯ" in two lines, parted after the first word. */
void drawCall(FrameCanvas& c, const RoundAlert& a, int x, int room) {
  char first[sizeof(a.call)];
  strlcpy(first, a.call, sizeof(first));
  char* second = strchr(first, ' ');
  if (second) *second++ = 0;
  squareText(c, x, 70, {first, 24, a.light, Side::Middle, room});
  squareText(c, x, 95, {second ? second : "", 24, a.light, Side::Middle, room});
}

/** A screen of 240 x 240 points, smaller, and what stands beside it. Before
 *  the panel has any data there is nothing beside, and it is in the middle. */
void drawSmall(FrameCanvas& c, const uint16_t* small) {
  constexpr int kSmallX = 14, kX = 206;
  const int x = s_besideOn ? kSmallX : (kWidth - kShrunkSize) / 2;
  if (s_besideOn) startScreen(c, s_look);
  else c.clear(0);
  shrink(small, c.pixels() + x, kWidth);
  if (!s_besideOn) return;
  drawTime(c, s_clock, kX + 114, 52, 72);
  squareText(c, kRight, 36, {s_clock.degrees, 32, s_look.ink, Side::Right, 150});
  squareText(c, kRight, 68, {s_clock.date, 17, s_clock.dateInk, Side::Right, 180});
  drawState(c, s_look, {kX, 92, kRight - kX, kBottom - 92});
}
}  // namespace

FrameCanvas& stripCanvas() {
  static FrameCanvas canvas;
  return canvas;
}

void drawStripClock(FrameCanvas& c, const RoundLook& look, const RoundClock& clock) {
  constexpr int kMiddle = 168, kCards = 326;
  constexpr int kCardWidth = kRight - kCards, kCardHeight = 68;
  startScreen(c, look);
  drawDots(c, look, kLeft, 22);
  drawTime(c, clock, kMiddle, 66, 98);
  if (clock.second >= 0) {   // the seconds run along a thin line
    constexpr int kLine = 20;
    c.card(kLine, 120, 296, 3, 1, look.tile);
    c.card(kLine, 120, 296 * (clock.second + 1) / 60, 3, 1, clock.seconds);
  }
  squareText(c, kMiddle, 145, {clock.date, 20, clock.dateInk, Side::Middle, 300});
  drawNow(c, look, clock, {kCards, kTop, kCardWidth, kCardHeight});
  drawState(c, look, {kCards, kBottom - kCardHeight, kCardWidth, kCardHeight});
}

void drawStripWeather(FrameCanvas& c, const RoundLook& look, const RoundWeather& w, const char* time) {
  constexpr int kDetails = 278, kDays = 448, kDayWidth = 58;
  startScreen(c, look);
  weatherNow(c, look, w);
  for (int i = 0; i < w.detailCount; ++i)
    squareText(c, kDetails, 34 + 35 * i, {w.details[i].text, 17, w.details[i].color, Side::Left, 158});
  squareText(c, kRight, 28, {time, 24, look.ink, Side::Right});
  for (int i = 0; i < w.dayCount; ++i) {
    const auto& day = w.days[i];
    const int x = kDays + (kDayWidth + 2) * i, middle = x + kDayWidth / 2;
    c.card(x, 48, kDayWidth, kBottom - 48, 12, look.tile);
    squareText(c, middle, 68, {day.date, 16, look.muted, Side::Middle, kDayWidth - 6});
    squareText(c, middle, 101, {day.high, 24, look.ink, Side::Middle, kDayWidth - 6});
    squareText(c, middle, 134, {day.low, 19, look.muted, Side::Middle, kDayWidth - 6});
  }
}

void drawStripPower(FrameCanvas& c, const RoundLook& look, const StripPower& page) {
  constexpr int kBands = 278, kBandWidth = kRight - kBands, kBandHeight = 24;
  const RoundPower& p = page.power;
  const PowerDay* plans[] = {p.plan, page.tomorrow};
  startScreen(c, look);
  squareText(c, kLeft, 28, {p.title, 18, look.muted, Side::Left, 240});
  squareText(c, kLeft, 56, {p.word, 18, p.wordInk, Side::Left, 240});
  squareText(c, kLeft, 101, {p.left, 62, look.ink, Side::Left, 240});
  squareText(c, kLeft, 145, {p.until, 20, look.ink, Side::Left, 240});
  squareText(c, kRight, 25, {p.time, 22, look.ink, Side::Right});
  for (int i = 0; i < 2; ++i) {
    const int y = 25 + 60 * i;
    squareText(c, kBands, y, {page.names[i], 16, look.ink, Side::Left, 200});
    drawBand(c, p, plans[i], {kBands, y + 15, kBandWidth, kBandHeight}, i ? -1 : p.now, look.ink);
  }
  char hour[3] = "";
  for (int at = 0; at <= 24; at += 6) {
    writeClockPair(hour, unsigned(at));
    squareText(c, kBands + kBandWidth * at / 24, 145,
               {hour, 15, look.muted, at == 0 ? Side::Left : at == 24 ? Side::Right : Side::Middle});
  }
}

void drawStripAlert(FrameCanvas& c, const RoundAlert& a) {
  constexpr int kCard = 440, kCardWidth = kRight - kCard, kMiddle = kCard + kCardWidth / 2;
  constexpr int kRoom = kCard - kLeft - 16, kRows = 84;   // the place of the rows of text
  constexpr float kSizes[] = {40, 40, 30, 21, 17};        // by the number of rows
  c.clear(a.card);
  squareText(c, kLeft, 46, {a.title, 62, a.ink, Side::Left, kRoom});
  for (int i = 0; i < a.rowCount; ++i) {
    const int step = (kBottom - kRows) / a.rowCount;
    squareText(c, kLeft, kRows + step / 2 + step * i,
               {a.rows[i], kSizes[a.rowCount], a.ink, Side::Left, kRoom});
  }
  c.card(kCard, kTop, kCardWidth, kBottom - kTop, 16, a.back);
  squareText(c, kMiddle, 37, {a.time, 38, a.light, Side::Middle});
  drawCall(c, a, kMiddle, kCardWidth - 20);
  squareText(c, kMiddle, 116, {a.stale, 15, a.warning, Side::Middle, kCardWidth - 20});
  squareText(c, kMiddle, 140, {a.duration, 25, a.light, Side::Middle, kCardWidth - 20});
}

void stripBeside(const RoundLook& look, const RoundClock& clock) {
  s_look = look;
  s_clock = clock;
  s_besideOn = s_besideNew = true;
}

void stripShow() {
  s_smallOn = false;
  stripCanvas().show();
}
}  // namespace uspmini

// Put the small picture on the glass, when it or what stands beside it changed.
void gfxShow() {
  using namespace uspmini;
  FrameCanvas& canvas = stripCanvas();
  const uint16_t* small = gfxSmall();
  if (!small || !canvas.begin()) return;
  if (!gfxSmallChanged() && !(s_smallOn && s_besideNew)) return;
  drawSmall(canvas, small);
  s_besideNew = false;
  s_smallOn = true;
  canvas.show();
}
#endif  // USP_STRIP_SCREEN
