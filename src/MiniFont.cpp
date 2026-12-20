#include "MiniFont.h"
#include "Gfx.h"
#include <Arduino_GFX_Library.h>

// Draw `text` with its top left corner at (x, y). Latin letters, digits
// and signs come from the screen's built-in font; Cyrillic letters and
// the degree sign come from the small table in MiniFont.h (always
// capitals). Nothing is drawn behind the letters.
void miniUaText(const char* text, int x, int y, int scale, uint16_t color) {
  auto* screen=gfxDev();
  while (*text) {
    const uint16_t cp=uspmini::capitalGlyph(uspmini::nextGlyph(text));
    if (cp>32 && cp<127) {
      screen->setTextSize(scale);
      screen->drawChar(x,y,static_cast<uint8_t>(cp),color,color);
    } else if (cp!=' ') {
      uspmini::Glyph glyph;
      if (uspmini::findGlyph(cp,glyph)) {
        for (unsigned r=0;r<7;++r) {
          const uint8_t bits=glyph.rows[r];
          // Draw contiguous set pixels as one horizontal rectangle.
          for (unsigned c=0;c<5;) {
            if (!(bits&(16u>>c))) { ++c; continue; }
            const unsigned start=c++;
            while (c<5 && (bits&(16u>>c))) ++c;
            screen->fillRect(x+int(start)*scale,y+int(r)*scale,
                             int(c-start)*scale,scale,color);
          }
        }
      }
    }
    x+=6*scale;
  }
}

// The same, centred across the screen; the size goes down until it fits.
void miniUaCentered(const char* text, int y, int scale, uint16_t color) {
  while (scale>1 && uspmini::centeredWidth(text,scale)>236) --scale;
  miniUaText(text,(240-uspmini::centeredWidth(text,scale))/2,y,scale,color);
}
