#pragma once
// The windows that a finger opens above the screens of the square glass
// (build flag USP_SQUARE_SCREEN): the curtain and all the screens as tiles.
// The battery window is in MiniSquare.h.
//
// Here is only how they look. The places of the parts are in
// MiniGlassMenu.h; MiniGlassMenuView.h fills in the data and the words.
#include <stdint.h>
#include "FrameCanvas.h"
#include "MiniGlassMenu.h"
#include "MiniLargeParts.h"
#include "MiniRotation.h"
#include "MiniSquareParts.h"

namespace uspmini {
struct SquareCurtain {
  char time[6] = "--:--", date[24] = "";
  BatteryLook battery;
  uint8_t light = 0;   // percent
  /** Night mode, hold the screen, timer. */
  struct Tile { char name[24], state[32]; bool on; } tiles[kCurtainTiles] = {};
  /** Wi-Fi, the data, the battery. */
  struct Row { char name[48], state[48]; uint16_t color; } rows[3] = {};
};

/** Draw the curtain; only its lowest `height` points have come out yet. */
void drawSquareCurtain(FrameCanvas& canvas, const RoundLook& look, const SquareCurtain& curtain,
                       int height);

struct SquareScreens {
  char title[24] = "", part[8] = "";   // "1/2" when they need more than one part
  struct Tile { Page page; char name[24]; } tiles[kScreenTiles] = {};
  uint8_t count = 0;
  Page shown = Page::Time;             // the screen below: it has a frame
};

/** Draw the tiles of the screens. */
void drawSquareScreens(FrameCanvas& canvas, const RoundLook& look, const SquareScreens& screens);
}  // namespace uspmini
