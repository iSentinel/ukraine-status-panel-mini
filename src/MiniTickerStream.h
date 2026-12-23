#pragma once

#include "MiniCryptoRates.h"
#include "MiniRegionalEvidence.h"
#include "MiniRegionalFraming.h"

namespace uspmini {

// Read only bytes reported as immediately available. The connection is never
// reused. A short TLS read is normal, even with a larger requested block.
template<class Client> class TickerReader {
 public:
  TickerReader(Client& client, void (*idle)()) : client_(client), idle_(idle) {}

  int next() {
    if (pos_ < end_) return block_[pos_++];
    while (!client_.expired()) {
      const int ready = client_.available();
      if (ready > 0) {
        const size_t want = size_t(ready) < sizeof(block_) ? size_t(ready) : sizeof(block_);
        const int count = client_.read(block_, want);
        if (count > 0 && size_t(count) <= want) {
          end_ = uint8_t(count);
          pos_ = 1;
          return block_[0];
        }
        if (count < 0 || count > int(want)) return -1;
      }
      if (!client_.connected()) return -1;
      idle_();
    }
    return -1;
  }

 private:
  Client& client_;
  void (*idle_)();
  uint8_t block_[128], pos_ = 0, end_ = 0;
};

// Reuse the bounded JSON primitives used by the other streaming readers.
template<class Frame> class TickerParser : private RegionalParser<Frame> {
  using Base = RegionalParser<Frame>;
  using Base::take;
  using Base::text;
  using Base::skipValue;
  using Base::token_;

  bool key() { return text(token_, sizeof(token_)) && take(':'); }

  bool trade(uint32_t& units,uint8_t& decimals) {
    if (!take('[') || !text(token_, sizeof(token_)) || !parseCoinUsd(token_, units, decimals))
      return false;
    while (take(',')) if (!skipValue()) return false;
    return take(']');
  }

  bool pair(uint32_t& units,uint8_t& decimals) {
    if (!take('{')) return false;
    bool found = false;
    do {
      if (!key()) return false;
      if (!strcmp(token_, "c")) {
        if (found || !trade(units,decimals)) return false;
        found = true;
      } else if (!skipValue()) return false;
    } while (take(','));
    return found && take('}');
  }

  bool prices(CryptoRates& rates) {
    if (!take('{')) return false;
    uint32_t seen = 0;
    do {
      if (!key()) return false;
      // The mask is validated before parsing. Count selected entries only.
      uint8_t i=0,slot=0;
      for(;i<kCoinCount;++i){
        if(!(rates.mask&(1UL<<i)))continue;
#ifdef ARDUINO
        if(!strcmp_P(token_,&kCoinCatalog[i].key[0]))break;
#else
        if(!strcmp(token_,kCoinCatalog[i].key))break;
#endif
        ++slot;
      }
      if (i == kCoinCount) {
        if (!skipValue()) return false;
      } else {
        if((seen&(1UL<<i))||!pair(rates.units[slot],rates.decimals[slot]))return false;
        seen|=1UL<<i;
      }
    } while (take(','));
    return seen == rates.mask && take('}');
  }

 public:
  explicit TickerParser(Frame& input) : Base(input, 2048) {}

  // Scratch may be partially written on failure; never pass published rates.
  bool parseScratch(CryptoRates& candidate) {
    if (!take('{')) return false;
    if(!validCoinMask(candidate.mask))return false;
    bool errorSeen = false, resultSeen = false;
    do {
      if (!key()) return false;
      if (!strcmp(token_, "error")) {
        if (errorSeen || !take('[') || !take(']')) return false;
        errorSeen = true;
      } else if (!strcmp(token_, "result")) {
        if (resultSeen || !prices(candidate)) return false;
        resultSeen = true;
      } else if (!skipValue()) return false;
    } while (take(','));
    if (!errorSeen || !resultSeen || !take('}')) return false;
    this->whitespace();
    if (this->overflow_ || this->c_ != -1 || !this->input_.complete()) return false;
    return true;
  }

  bool parse(CryptoRates& output) {
    CryptoRates candidate;candidate.mask=output.mask;
    if(!parseScratch(candidate))return false;
    output=candidate;
    return true;
  }
};

// One bounded allocation, including parser state and the TLS read window.
template<class Client> class TickerStream {
  using Frame = FramedReader<TickerReader<Client>>;
  TickerReader<Client> raw_;
  Frame frame_;
  TickerParser<Frame> parser_;
 public:
  TickerStream(Client& client, int length, bool chunked, void (*idle)())
      : raw_(client, idle), frame_(raw_, length, chunked, 2048), parser_(frame_) {}
  bool read(CryptoRates& prices) { return parser_.parse(prices); }
  bool readScratch(CryptoRates& scratch) { return parser_.parseScratch(scratch); }
  uint32_t bytes() const { return frame_.bytes(); }
};

}  // namespace uspmini
