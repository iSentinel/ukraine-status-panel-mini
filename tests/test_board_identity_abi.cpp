#include "BoardImageIdentity.h"
#include <cassert>
#include <cstring>
int main() {
  uspmini::BoardImageIdentity identity={
    {'U','S','P','M','E','T','A','1'}, 1, 1, 0,
    0x800000, 0x220000, "pro", "pro-noshelly", {}
  };
  const auto* p=reinterpret_cast<const unsigned char*>(&identity);
  assert(std::memcmp(p,"USPMETA1",8)==0);
  assert(p[8]==1 && p[9]==1 && p[10]==0 && p[11]==0);
  assert(p[12]==0 && p[13]==0 && p[14]==0x80 && p[15]==0);
  assert(p[16]==0 && p[17]==0 && p[18]==0x22 && p[19]==0);
  assert(std::memcmp(p+20,"pro",4)==0);
  assert(std::memcmp(p+32,"pro-noshelly",13)==0);
  for (int i=56;i<64;++i) assert(p[i]==0);
}
