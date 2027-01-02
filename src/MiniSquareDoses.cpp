#include "MiniSquareDoses.h"
#if USP_SQUARE_SCREEN
#include "Gfx.h"
#include "MiniSquare.h"

namespace uspmini {
namespace {
/** A box for a finger, with a tick when the dose is taken. */
void checkBox(FrameCanvas& c, const RoundLook& look, int x, int y, bool ticked, uint16_t back) {
  constexpr int kSide = 52, kBorder = 4;
  const uint16_t good = squareInks().good;
  c.card(x, y, kSide, kSide, 14, ticked ? good : look.muted);
  if (!ticked) {
    c.card(x + kBorder, y + kBorder, kSide - 2 * kBorder, kSide - 2 * kBorder, 10, back);
    return;
  }
  c.line(x + 13, y + 27, x + 23, y + 37, 6, readableOn(good));
  c.line(x + 23, y + 37, x + 40, y + 16, 6, readableOn(good));
}

void drawDose(FrameCanvas& c, const RoundLook& look, const SquareDoses::Row& row, const Area& a) {
  constexpr int kTextX = 102, kRight = 446, kTimeRoom = 76;
  const uint16_t good = squareInks().good;
  const uint16_t back = row.taken ? squareMix(good, look.back, 3) : look.tile;
  const int middle = a.y + a.h / 2, gap = a.h / 6;   // the two lines stand around the middle
  c.card(a.x, a.y, a.w, a.h, 22, back);
  checkBox(c, look, a.x + 16, middle - 26, row.taken, back);
  const int nameY = row.note[0] ? middle - gap : middle;
  squareText(c, kTextX, nameY, {row.name, 25, look.ink, Side::Left,
                                kRight - kTextX - (row.answered ? 0 : kTimeRoom)});
  squareText(c, kTextX, middle + gap + 3, {row.note, 17, row.failed ? uint16_t(C_RED) : row.taken ? good : look.muted,
                                       Side::Left, kRight - kTextX});
  if (!row.answered) squareText(c, kRight, nameY, {row.at, 20, look.muted, Side::Right});
}

void button(FrameCanvas& c, const Area& a, const char* text, uint16_t back, uint16_t ink) {
  c.card(a.x, a.y, a.w, a.h, 24, back);
  squareText(c, a.x + a.w / 2, a.y + a.h / 2, {text, 21, ink, Side::Middle, a.w - 20});
}
}  // namespace

void drawSquareDoses(FrameCanvas& c, const RoundLook& look, const SquareDoses& page) {
  c.clear(look.back);
  squareText(c, 36, 36, {page.title, 25, look.ink, Side::Left, 280});
  squareText(c, 444, 36, {page.time, 25, look.ink, Side::Right, 120});
  bool open = false;
  for (int i = 0; i < page.count; ++i) {
    drawDose(c, look, page.rows[i], doseArea(i, page.count));
    open = open || !page.rows[i].answered;
  }
  if (open) {   // the buttons are for the doses without an answer
    button(c, kLaterArea, page.later, squareInks().cold, readableOn(squareInks().cold));
    button(c, kSkipArea, page.skip, look.tile, look.ink);
  }
  squareState(c, look);
}
}  // namespace uspmini
#endif  // USP_SQUARE_SCREEN
