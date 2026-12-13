// Use actual generated glyph advances and production layout/price formatter.
#include "MiniCoinCatalog.h"
#include "MiniCryptoRates.h"
#include "MiniCryptoLayout.h"
#include "MiniSmoothFont.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace uspmini;

static int width(const SmoothFont& font,const char* s) {
  int n=0;
  for(;*s;++s){
    bool found=false;
    for(unsigned i=0;i<font.count;++i)
      if(font.glyphs[i].cp==uint8_t(*s)){
        n+=font.glyphs[i].advance;found=true;break;
      }
    assert(found);
  }
  return n;
}

int main(){
  constexpr int left=12,right=228;
  unsigned cases=0,small=0;int minimum=240;
  for(uint8_t i=0;i<kCoinCount;++i){
    const auto coin=coinAt(i);
    const int code=width(kSmoothText,coin.code);
    for(const char* price:{"9999999.99","0.99999999","0.00000001",
                          "47732.40","0.00000362","1.00","0.04782410"}){
      CryptoRates rates;
      assert(parseCoinUsd(price,rates.units[0],rates.decimals[0]));
      char formatted[12];formatCoinUsd(rates,0,formatted);
      const bool large=cryptoLargeFont(code,width(kSmoothCity,formatted),left,right);
      const int gap=right-width(large?kSmoothCity:kSmoothText,formatted)-left-code;
      assert(gap>=kCryptoGap);
      if(gap<minimum)minimum=gap;
      ++cases;small+=!large;
    }
  }
  // In these digit fonts, all digits have equal advances. These maximum
  // width examples therefore cover any legal 10-character numeric quote.
  for(const auto* font:{&kSmoothCity,&kSmoothText})
    for(char c='0';c<='9';++c){
      char digit[2]={c,0};assert(width(*font,digit)==width(*font,"0"));
    }
  assert(!cryptoLargeFont(width(kSmoothText,"ATOM"),width(kSmoothCity,"9999999.99"),left,right));
  assert(92+2*30+kSmoothCity.inkBottom<=183);
  std::printf("PASS: %u geometry cases; %u small font; minimum gap %d px\n",cases,small,minimum);
}
