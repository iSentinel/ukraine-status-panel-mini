#include "MiniFont.h"
#include "Gfx.h"
#include <Arduino_GFX_Library.h>

void miniUaCentered(const char* text, int y, int scale, uint16_t color) {
  auto* screen=gfxDev();
  while (scale>1 && uspmini::centeredWidth(text,scale)>236) --scale;
  int x=(240-uspmini::centeredWidth(text,scale))/2;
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
          for (unsigned c=0;c<5;++c)
            if (bits&(16u>>c))
              screen->fillRect(x+int(c)*scale,y+int(r)*scale,scale,scale,color);
        }
      }
    }
    x+=6*scale;
  }
}
