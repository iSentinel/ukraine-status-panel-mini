#include "MiniFont.h"
#include "Gfx.h"
#include <Arduino_GFX_Library.h>

// Draw `text` with its top left corner at (x, y). Latin letters, digits
// and signs come from the screen's built-in font; Cyrillic letters and
// the degree sign come from the small table in MiniFont.h (always
// capitals). Nothing is drawn behind the letters.
void miniUaText(const char* text, int x, int y, int scale, uint16_t color) {
  auto* screen=gfxDev();
  bool latinSizeSet=false;
  while (*text) {
    const uint16_t cp=uspmini::capitalGlyph(uspmini::nextGlyph(text));
    if (cp>32 && cp<127) {
      if (!latinSizeSet) {
        screen->setTextSize(scale);
        latinSizeSet=true;
      }
      screen->drawChar(x,y,static_cast<uint8_t>(cp),color,color);
    } else if (cp!=' ') {
      uspmini::Glyph glyph;
      if (uspmini::findGlyph(cp,glyph)) {
        for (unsigned r=0;r<7;++r) {
          const uint8_t bits=glyph.rows[r];
          uspmini::glyphRowRuns(bits,[&](unsigned start,unsigned width) {
            screen->fillRect(x+int(start)*scale,y+int(r)*scale,
                             int(width)*scale,scale,color);
          });
        }
      }
    }
    x+=6*scale;
  }
}

// The same, centred across the screen; the size goes down until it fits.
void miniUaCentered(const char* text, int y, int scale, uint16_t color) {
  const int width=uspmini::centeredWidth(text,1);
  while (scale>1 && width*scale>236) --scale;
  miniUaText(text,(240-width*scale)/2,y,scale,color);
}
