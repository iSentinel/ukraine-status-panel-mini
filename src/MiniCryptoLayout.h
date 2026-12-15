#pragma once
namespace uspmini {
// Reserve at least eight pixels between the symbol and its price. The
// caller supplies actual font metrics, rather than an assumed 3-letter code.
constexpr int kCryptoGap=8;
constexpr bool cryptoLargeFont(int codeWidth,int priceWidth,int left,int right) {
  return codeWidth>=0&&priceWidth>=0&&
         priceWidth<=right-left-codeWidth-kCryptoGap;
}
}
