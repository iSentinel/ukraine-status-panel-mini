#pragma once
// NEPTUN list of tracked targets (/api/v1/threats): which kinds of targets
// are inside the chosen region right now. It is read only during a regional
// alert, so the panel can say "БПЛА" or "РАКЕТИ" instead of a plain
// "ТРИВОГА" (the alert list of NEPTUN has no cause).
//
// The list is read as a stream and nothing of it is kept. For every target
// only its "type" and "region" are read, and the kinds found in the chosen
// region are added up as ThreatBits. So a list of any length needs the same
// small amount of memory (the scanner object, about 250 bytes).
#include "MiniRegionalEvidence.h"
#include "MiniThreat.h"

// Build switch: 1 reads the target list during regional alerts. It is on in
// the firmware without Shelly, where memory was freed, and in the full
// build with Shelly (platformio.ini).
#ifndef USP_MINI_TARGETS
#define USP_MINI_TARGETS 0
#endif

namespace uspmini {
// Longest target list that is read. A longer one (a very large attack) is
// not read at all: the panel then just says "ТРИВОГА".
constexpr uint32_t kTargetsMaxBytes=98304;

struct RegionalTargets {
  uint8_t bits=0;        // ThreatBits of the targets inside the region
  uint16_t total=0;      // targets in the whole list
  uint16_t matched=0;    // targets inside the region
};

// Kind of one target, from its "type" in the list. The site of NEPTUN knows
// uav, fpv, recon, missile (cruise), ballistic, kab, mig31k and unknown. A
// kind the panel does not know counts as "other": it is never shown as a
// smaller danger, and it is not named.
inline uint8_t targetBits(const char* type) {
  static const char* const kDrones[]={"uav","fpv","recon"};
  for(const char* t:kDrones)if(!strcmp(type,t))return Drone;
  if(!strcmp(type,"missile"))return Missile;
  if(!strcmp(type,"ballistic"))return Ballistic;
  if(!strcmp(type,"kab"))return Bomb;
  if(!strcmp(type,"mig31k"))return Mig;
  return Other;
}

// Reads the list. It reuses the text helpers of RegionalParser but, unlike
// it, skips every field it does not need, so new fields in the list do not
// break it. Only a broken list (bad JSON, cut off, too long) fails.
template<class Reader> class TargetScanner : public RegionalParser<Reader> {
  using Base=RegionalParser<Reader>;
 public:
  explicit TargetScanner(Reader& input):Base(input,kTargetsMaxBytes){}
  // Same call as RegionalParser::parse, so the download code can use both.
  bool parse(uint16_t region,RegionalTargets& out) {
    out=RegionalTargets{};
    bool listSeen=false;
    if(!validRegion(region) || !this->take('{'))return false;
    do {
      if(!text(key_,sizeof(key_)) || !this->take(':'))return false;
      const bool list=!strcmp(key_,"threats");
      if(list && (listSeen || !targets(region,out)))return false;
      if(!list && !skipValue())return false;
      listSeen|=list;
    } while(this->take(','));
    if(!listSeen || !this->take('}'))return false;
    this->whitespace();
    return this->c_==-1 && !this->overflow_;
  }

 private:
  char key_[16]={}, type_[16]={}, region_[64]={};

  // The array of targets.
  bool targets(uint16_t region,RegionalTargets& out) {
    if(!this->take('['))return false;
    if(this->take(']'))return true;
    do { if(!target(region,out))return false; } while(this->take(','));
    return this->take(']');
  }
  // One target: only "type" and "region" are kept, the rest is skipped.
  bool target(uint16_t region,RegionalTargets& out) {
    type_[0]=region_[0]=0;
    if(!this->take('{'))return false;
    if(!this->take('}')) {
      do {
        if(!text(key_,sizeof(key_)) || !this->take(':'))return false;
        char* keep=!strcmp(key_,"type")?type_:!strcmp(key_,"region")?region_:nullptr;
        const size_t size=keep==type_?sizeof(type_):sizeof(region_);
        this->whitespace();
        const bool ok=keep && this->c_=='"'?text(keep,size):skipValue();
        if(!ok)return false;
      } while(this->take(','));
      if(!this->take('}'))return false;
    }
    if(out.total<0xFFFF)++out.total;
    if(region_[0] && regionId(region_)==region) {
      if(out.matched<0xFFFF)++out.matched;
      out.bits|=targetBits(type_);
    }
    return true;
  }
  // A JSON string. With `out` it is kept (as UTF-8); a text longer than
  // `size` is kept as "" (no known name is that long). Without `out` it is
  // only skipped.
  bool text(char* out,size_t size) {
    if(!this->take('"'))return false;
    size_t n=0;
    bool fits=out!=nullptr;
    while(this->c_!='"') {
      if(this->c_<32 || this->c_>255)return false;   // also the end of input
      char part[5];
      size_t count=0;
      if(this->c_=='\\') {
        this->advance();
        if(this->c_=='u') {
          this->advance();
          if(!this->unicode(part,sizeof(part),count))return false;
        } else if(this->c_<32 || this->c_>126) return false;
        else { part[count++]=char(this->c_); this->advance(); }
      } else { part[count++]=char(this->c_); this->advance(); }
      fits=fits && n+count<size;
      if(fits) { memcpy(out+n,part,count); n+=count; }
    }
    this->advance();
    if(out)out[fits?n:0]=0;
    return true;
  }
  // Any JSON value: text, number, true/false/null, object or array.
  bool skipValue() {
    this->whitespace();
    if(this->c_=='"')return text(nullptr,0);
    if(this->c_=='{' || this->c_=='[')return skipNested();
    bool any=false;
    while(this->c_=='-' || this->c_=='+' || this->c_=='.' ||
          (this->c_>='0' && this->c_<='9') || (this->c_>='a' && this->c_<='z') ||
          (this->c_>='A' && this->c_<='Z')) { this->advance(); any=true; }
    return any;
  }
  // An object or an array, with everything inside, without recursion.
  bool skipNested() {
    unsigned depth=0;
    do {
      if(this->c_=='"') { if(!text(nullptr,0))return false; continue; }
      if(this->c_<0)return false;
      if(this->c_=='{' || this->c_=='[')++depth;
      else if(this->c_=='}' || this->c_==']')--depth;
      this->advance();
    } while(depth>0);
    return true;
  }
};
}  // namespace uspmini
