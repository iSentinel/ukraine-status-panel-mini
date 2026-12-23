#include <cassert>
#include <cstring>
#include "MiniFont.h"

int main() {
  for (unsigned cp=0;cp<=0xffff;++cp) {
    uspmini::Glyph expected{}, actual{};
    bool found=false;
    for (unsigned i=0;i<uspmini::kGlyphCount;++i) {
      assert(uspmini::readGlyph(i,expected));
      if (expected.cp==cp) { found=true; break; }
    }
    assert(uspmini::findGlyph(cp,actual)==found);
    if (found) {
      assert(actual.cp==expected.cp);
      assert(std::memcmp(actual.rows,expected.rows,7)==0);
    }
  }
}
