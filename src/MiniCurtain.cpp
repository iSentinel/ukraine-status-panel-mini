#include "MiniCurtain.h"
#if USP_SQUARE_SCREEN
#include <math.h>
#include <stdio.h>
#include "Gfx.h"
#include "MiniSquare.h"

namespace uspmini {
namespace {
constexpr int kMiddle = kSquare / 2;

/** Points with round corners: the background of a tile. */
void area(FrameCanvas& c, const Area& a, int up, int radius, uint16_t color) {
  c.card(a.x, a.y + up, a.w, a.h, radius, color);
}

/** Make the screen below the curtain dark. */
void darken(FrameCanvas& c, int from) {
  uint16_t* point = c.pixels() + from * kSquare;
  for (uint16_t* end = c.pixels() + kSquare * kSquare; point < end; ++point)
    *point = *point >> 2 & 0x39E7;   // a quarter of each colour
}

void moonSign(FrameCanvas& c, int x, int y, uint16_t ink, uint16_t back) {
  c.disc(x, y, 14, ink);
  c.disc(x + 7, y - 5, 12, back);
}

void sunSign(FrameCanvas& c, int x, int y, uint16_t ink) {
  constexpr int kRays = 8;
  c.disc(x, y, 7, ink);
  for (int i = 0; i < kRays; ++i) {
    const float a = 6.2832f * i / kRays, dx = sinf(a), dy = cosf(a);
    c.line(x + 11 * dx, y + 11 * dy, x + 15 * dx, y + 15 * dy, 3, ink);
  }
}

void curtainHead(FrameCanvas& c, const RoundLook& look, const SquareCurtain& s, int y) {
  squareText(c, 36, y, {s.time, 28, look.ink});
  squareText(c, kMiddle, y, {s.date, 19, look.muted, Side::Middle, 180});
  if (!s.battery.shown) return;
  char charge[8];
  snprintf(charge, sizeof(charge), "%u%%", unsigned(s.battery.percent));
  squareBattery(c, 404, y, s.battery, look.muted, look.back);
  squareText(c, 392, y, {charge, 19, look.ink, Side::Right});
}

void curtainLight(FrameCanvas& c, const RoundLook& look, uint8_t light, int up) {
  constexpr Area a = kLightArea;
  constexpr int kSignWidth = 60;   // the sun has its place also at low light
  const int middle = a.y + a.h / 2 + up, filled = a.w * light / 100;
  char text[8];
  snprintf(text, sizeof(text), "%u%%", unsigned(light));
  area(c, a, up, 26, look.tile);
  c.card(a.x, a.y + up, filled < kSignWidth ? kSignWidth : filled, a.h, 26, look.ink);
  sunSign(c, a.x + 30, middle, look.back);
  squareText(c, 440, middle, {text, 20, light > 88 ? look.back : look.ink, Side::Right});
}

void curtainTiles(FrameCanvas& c, const RoundLook& look, const SquareCurtain& s, int up) {
  for (int i = 0; i < kCurtainTiles; ++i) {
    const auto& tile = s.tiles[i];
    const Area a = curtainTile(i);
    const uint16_t back = tile.on ? squareInks().cold : look.tile;
    const uint16_t ink = tile.on ? readableOn(back) : look.ink;
    const int x = a.x + a.w / 2, y = a.y + 28 + up;
    area(c, a, up, 24, back);
    if (i == 0) moonSign(c, x, y, ink, back);
    if (i == 1) {   // two lines: the screens stand still
      c.card(x - 11, y - 12, 8, 24, 3, ink);
      c.card(x + 3, y - 12, 8, 24, 3, ink);
    }
    if (i == 2) squareClockSign(c, x, y, 15, ink, back);
    squareText(c, x, a.y + 61 + up, {tile.name, 18, ink, Side::Middle, a.w - 16});
    squareText(c, x, a.y + 83 + up, {tile.state, 16, tile.on ? ink : look.muted, Side::Middle, a.w - 16});
  }
}

void curtainRows(FrameCanvas& c, const RoundLook& look, const SquareCurtain& s, int up) {
  constexpr int kTop = 240, kStep = 47, kLeft = 80, kRight = 444;
  const int count = s.battery.shown ? 3 : 2;
  c.card(16, kTop + up, 448, kStep * count + 1, 24, look.tile);
  for (int i = 0; i < count; ++i) {
    const int y = kTop + 24 + kStep * i + up;
    if (i) c.line(36, y - kStep / 2, kRight, y - kStep / 2, 1, look.muted);
    if (i == 0) squareWifi(c, 48, y - 2, s.rows[i].color);
    if (i == 1) c.disc(48, y, 7, s.rows[i].color);
    if (i == 2) squareBattery(c, 28, y, s.battery, look.muted, look.tile);
    const int used = int(squareText(c, kLeft, y, {s.rows[i].name, 18, look.ink, Side::Left, 220}));
    squareText(c, kRight, y, {s.rows[i].state, 18, look.muted, Side::Right, kRight - kLeft - used - 14});
  }
}

void fuelSign(FrameCanvas& c, int x, int y, uint16_t ink, uint16_t back) {
  c.card(x - 18, y - 21, 26, 42, 5, ink);
  c.card(x - 13, y - 15, 16, 12, 2, back);
  c.line(x + 8, y + 14, x + 16, y + 14, 3.5f, ink);
  c.line(x + 16, y + 14, x + 16, y - 9, 3.5f, ink);
  c.line(x + 16, y - 9, x + 10, y - 16, 3.5f, ink);
}

void computerSign(FrameCanvas& c, int x, int y, uint16_t ink, uint16_t back) {
  c.card(x - 26, y - 20, 52, 34, 5, ink);
  c.card(x - 21, y - 15, 42, 24, 2, back);
  c.card(x - 13, y + 18, 26, 4, 2, ink);
}

void cupSign(FrameCanvas& c, int x, int y, uint16_t ink) {
  c.card(x - 13, y - 21, 26, 26, 9, ink);
  c.card(x - 3, y, 6, 15, 1, ink);
  c.card(x - 13, y + 14, 26, 6, 2, ink);
}

void houseSign(FrameCanvas& c, int x, int y, uint16_t ink, uint16_t back) {
  c.line(x - 21, y - 2, x, y - 19, 5, ink);
  c.line(x, y - 19, x + 21, y - 2, 5, ink);
  c.card(x - 15, y - 4, 30, 24, 3, ink);
  c.card(x - 4, y + 7, 9, 13, 1, back);
}

void globeSign(FrameCanvas& c, int x, int y, uint16_t ink, uint16_t back) {
  c.disc(x, y, 21, ink);
  c.disc(x, y, 17, back);
  c.line(x - 18, y, x + 18, y, 3, ink);
  c.line(x, y - 18, x, y + 18, 3, ink);
}

/** A coloured circle with a letter. */
void letterSign(FrameCanvas& c, int x, int y, const char* letter, uint16_t color) {
  c.disc(x, y, 21, color);
  squareText(c, x, y, {letter, 28, readableOn(color), Side::Middle});
}

/** The picture of a screen on its tile. */
void screenSign(FrameCanvas& c, const RoundLook& look, Page page, int x, int y) {
  const SquareInks inks = squareInks();
  switch (page) {
    case Page::Time: return squareClockSign(c, x, y, 21, inks.cold, look.tile);
    case Page::Weather: return weatherPicture(c, look, x, y, 50, Condition::Clear);
    case Page::Weather2: return weatherPicture(c, look, x, y, 50, Condition::Cloud);
    case Page::Power: return squareSign(c, Sign::Bolt, x, y, 44, inks.cut);
    case Page::Svitlobot: return squareSign(c, Sign::Bolt, x, y, 44, inks.good);
    case Page::AlertMap: return squareThreat(c, Drone, x, y, 46);
    case Page::Currency: squareText(c, x, y, {"$ €", 34, inks.good, Side::Middle}); return;
    case Page::Voltage: squareText(c, x, y, {"V", 40, inks.sun, Side::Middle}); return;
    case Page::Crypto: return letterSign(c, x, y, "B", inks.cut);
    case Page::Diag: return letterSign(c, x, y, "i", inks.cold);
    case Page::Fuel: return fuelSign(c, x, y, C_RED, look.tile);
    case Page::Sports: return cupSign(c, x, y, inks.sun);
    case Page::World: return globeSign(c, x, y, inks.cold, look.tile);
    case Page::Widgets: return houseSign(c, x, y, look.ink, look.tile);
    case Page::Own1: return letterSign(c, x, y, "1", look.ink);
    case Page::Own2: return letterSign(c, x, y, "2", look.ink);
    default: return computerSign(c, x, y, inks.cold, look.tile);
  }
}
}  // namespace

void drawSquareCurtain(FrameCanvas& c, const RoundLook& look, const SquareCurtain& curtain, int height) {
  constexpr int kOver = 40;   // the round corners of its upper edge stay outside
  const int up = height - kCurtainHeight;
  darken(c, height);
  c.card(0, up - kOver, kSquare, kCurtainHeight + kOver, 34, squareMix(look.tile, look.back, 7));
  curtainHead(c, look, curtain, 36 + up);
  curtainLight(c, look, curtain.light, up);
  curtainTiles(c, look, curtain, up);
  curtainRows(c, look, curtain, up);
  c.card(kMiddle - 30, 396 + up, 60, 7, 3, look.muted);   // the handle
  squareState(c, look);
}

void drawSquareScreens(FrameCanvas& c, const RoundLook& look, const SquareScreens& screens) {
  c.clear(look.back);
  squareText(c, kMiddle, 34, {screens.title, 23, look.ink, Side::Middle});
  squareText(c, 444, 34, {screens.part, 19, look.muted, Side::Right});
  for (int i = 0; i < screens.count; ++i) {
    const Area a = screenTile(i);
    const bool shown = screens.tiles[i].page == screens.shown;
    constexpr int kFrame = 3;
    if (shown) area(c, a, 0, 22, squareInks().cold);
    const Area in = shown ? Area{a.x + kFrame, a.y + kFrame, a.w - 2 * kFrame, a.h - 2 * kFrame} : a;
    area(c, in, 0, shown ? 22 - kFrame : 22, look.tile);
    screenSign(c, look, screens.tiles[i].page, a.x + a.w / 2, a.y + 42);
    squareText(c, a.x + a.w / 2, a.y + 86, {screens.tiles[i].name, 17, shown ? look.ink : look.muted,
                                            Side::Middle, a.w - 16});
  }
  squareState(c, look);
}
}  // namespace uspmini
#endif  // USP_SQUARE_SCREEN
