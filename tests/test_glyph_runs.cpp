#include <cassert>
#include "MiniFont.h"

int main() {
  for (unsigned bits=0;bits<32;++bits) {
    unsigned covered=0, calls=0, expected=0;
    for (unsigned c=0;c<5;++c)
      if ((bits&(16u>>c)) && (!c || !(bits&(32u>>c)))) ++expected;
    uspmini::glyphRowRuns(bits,[&](unsigned start,unsigned width) {
      assert(width && start+width<=5);
      for (unsigned c=start;c<start+width;++c) {
        unsigned bit=16u>>c;
        assert(!(covered&bit));
        covered|=bit;
      }
      ++calls;
    });
    assert(covered==bits);
    assert(calls==expected);
  }
}
