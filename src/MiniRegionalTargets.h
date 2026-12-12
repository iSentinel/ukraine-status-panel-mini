#pragma once
// NEPTUN list of tracked targets (/api/v1/threats): which kinds of targets
// are inside the chosen region right now. It is read only during a regional
// alert, so the panel can say "БПЛА" or "РАКЕТИ" instead of a plain
// "ТРИВОГА" (the alert list of NEPTUN has no cause).
//
// The list is read as a stream and nothing of it is kept. For every target
// only its "type", "region" and "id" are read, and the kinds found in the
// chosen region are added up as ThreatBits. So a list of any length needs the same
// small amount of memory (the scanner object, about 250 bytes).
#include "MiniRegionalEvidence.h"
#include "MiniThreat.h"

// Build switch: 1 reads the target list during regional alerts. It is on in
// every release build since 0.4.3 (platformio.ini).
#ifndef USP_MINI_TARGETS
#define USP_MINI_TARGETS 0
#endif

namespace uspmini {
// Longest target list that is read. A longer one (a very large attack) is
// not read at all: the panel then just says "ТРИВОГА".
constexpr uint32_t kTargetsMaxBytes=98304;
// How many missiles without a region are told apart by their "id".
constexpr uint8_t kUnplacedIdsMax=8;

struct RegionalTargets {
  uint8_t bits=0;        // ThreatBits of the targets inside the region
  uint16_t total=0;      // targets in the whole list
  uint16_t matched=0;    // targets inside the region
  // Missiles (cruise or ballistic) that NEPTUN has not placed in any region
  // yet: their kinds and how many. Any of them may be heading for us.
  uint8_t unplaced=0;
  uint16_t unplacedCount=0;
  // Short fingerprints (idPrint) of the "id" of the first of them, so a new
  // missile can be told apart from one that was already in the list.
  uint32_t unplacedIds[kUnplacedIdsMax]={};
};

// Short fingerprint of a target "id" (FNV-1a hash of its text).
inline uint32_t idPrint(const char* id) {
  uint32_t hash=2166136261u;
  for(;*id;++id)hash=(hash^uint8_t(*id))*16777619u;
  return hash;
}

// True when `now` has a missile without a region that `before` did not
// have: there are more of them, or one has an "id" not seen before. So a
// missile that got its region meanwhile does not hide a new one.
inline bool newUnplaced(const RegionalTargets& now,const RegionalTargets& before) {
  if(now.unplacedCount>before.unplacedCount)return true;
  const uint16_t fresh=now.unplacedCount<kUnplacedIdsMax?now.unplacedCount:kUnplacedIdsMax;
  const uint16_t seen=before.unplacedCount<kUnplacedIdsMax?before.unplacedCount:kUnplacedIdsMax;
  for(uint16_t i=0;i<fresh;++i) {
    bool known=false;
    for(uint16_t j=0;j<seen && !known;++j)known=now.unplacedIds[i]==before.unplacedIds[j];
    if(!known)return true;
  }
  return false;
}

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
  using Base::text;        // the shared JSON helpers of RegionalParser
  using Base::skipValue;
  using Base::scalar;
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
  char key_[16]={}, type_[16]={}, region_[64]={}, id_[48]={};
  uint8_t seen_=0;   // fields of the current target read so far: 1 type, 2 region, 4 id

  // The array of targets.
  bool targets(uint16_t region,RegionalTargets& out) {
    if(!this->take('['))return false;
    if(this->take(']'))return true;
    do { if(!target(region,out))return false; } while(this->take(','));
    return this->take(']');
  }
  // One "key": value pair of a target. "type", "region" and "id" are kept,
  // the rest is skipped. The id may be a text or a number.
  bool field() {
    if(!text(key_,sizeof(key_)) || !this->take(':'))return false;
    char* keep=!strcmp(key_,"type")?type_:!strcmp(key_,"region")?region_:
               !strcmp(key_,"id")?id_:nullptr;
    // A field the panel uses must not come twice in one target.
    const uint8_t bit=keep==type_?1:keep==region_?2:keep==id_?4:0;
    if(seen_&bit)return false;
    seen_|=bit;
    const size_t size=keep==type_?sizeof(type_):keep==id_?sizeof(id_):sizeof(region_);
    this->whitespace();
    // A numeric id is kept as its text; an id that is an object or a list
    // is not used, only skipped.
    if(keep==id_ && this->c_!='"')
      return this->c_=='{' || this->c_=='['?skipValue():scalar(id_,sizeof(id_));
    if(!keep || this->c_!='"')return skipValue();
    if(!text(keep,size))return false;
    // A region name too long to keep is still a region (not a known one):
    // the target must not count as "without a region".
    if(keep==region_ && this->textCut_)strcpy(region_,"?");
    return true;
  }
  // One target: its kind is added to the region or to the unplaced missiles.
  bool target(uint16_t region,RegionalTargets& out) {
    type_[0]=region_[0]=id_[0]=0;
    seen_=0;
    if(!this->take('{'))return false;
    if(!this->take('}')) {
      do { if(!field())return false; } while(this->take(','));
      if(!this->take('}'))return false;
    }
    if(out.total<0xFFFF)++out.total;
    const uint8_t kind=targetBits(type_);
    if(region_[0] && regionId(region_)==region) {
      if(out.matched<0xFFFF)++out.matched;
      out.bits|=kind;
    } else if(!region_[0] && (kind&(Missile|Ballistic))) {
      out.unplaced|=kind;
      if(out.unplacedCount<kUnplacedIdsMax)
        out.unplacedIds[out.unplacedCount]=idPrint(id_);
      if(out.unplacedCount<0xFFFF)++out.unplacedCount;
    }
    return true;
  }
};
}  // namespace uspmini
