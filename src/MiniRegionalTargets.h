#pragma once
// NEPTUN list of tracked targets (/api/v1/threats): which kinds of targets
// are inside the chosen region right now. It is read only during a regional
// alert, so the panel can say "БПЛА" or "РАКЕТИ" instead of a plain
// "ТРИВОГА" (the alert list of NEPTUN has no cause).
//
// The list is read as a stream and nothing of it is kept. For every target
// only its "type", "region", "id" and "status" are read, and the kinds found
// in the chosen region are added up as ThreatBits. So a list of any length
// needs the same small amount of memory (the scanner object, about 280 bytes).
//
// A target that NEPTUN marks as "stale" (not confirmed for a while) or
// "resolved" (closed) is not counted: only what is tracked now is shown.
//
// With USP_MINI_NEAREST the place of every target ("lat", "lon", "heading",
// "areaOnly") is read too, and the target closest to the owner's place is
// kept (MiniNearest.h).
#include "MiniFlashText.h"   // USP_TEXT_IS()
#include "MiniNearest.h"
#include "MiniOblastOutline.h"   // oblastPoint()
#include "MiniRegionalEvidence.h"
#include "MiniThreat.h"

// Build switch: 1 reads the target list during regional alerts. It is on in
// every release build since 0.4.3 (platformio.ini).
#ifndef USP_MINI_TARGETS
#define USP_MINI_TARGETS 0
#endif
// Build switch: 1 also finds the nearest target while the list is read. It
// is on wherever the list is read; "-D USP_MINI_NEAREST=0" leaves it out of
// a build that is short of memory.
#ifndef USP_MINI_NEAREST
#define USP_MINI_NEAREST USP_MINI_TARGETS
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
#if USP_MINI_NEAREST
  // The target closest to the owner's place, in any region; its kind is 0
  // when there is none within kNearestMaxKm or the place is not set.
  NearestTarget nearest;
#endif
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
  // The owner's place, for the nearest target (without it, or with a place
  // that is not set, no nearest target is looked for), and where the alert
  // map wants the kinds of all regions.
  void setChoice(const RegionalChoice& choice) {
#if USP_MINI_NEAREST
    home_.lat=choice.lat;
    home_.lon=choice.lon;
#endif
#if USP_MINI_ALERT_MAP
    kinds_=choice.kinds;
#endif
    (void)choice;
  }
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
  // The fields of a target that the panel reads: one bit of seen_ each.
  enum Field : uint16_t {
    kType=1, kRegion=2, kId=4, kStatus=8, kAreaOnly=16, kLat=32, kLon=64, kHeading=128
  };
  char key_[16]={}, type_[16]={}, region_[64]={}, id_[48]={};
  uint16_t seen_=0;        // fields of the current target read so far
  bool gone_=false;        // NEPTUN no longer tracks the current target
#if USP_MINI_ALERT_MAP
  AreaKinds* kinds_=nullptr;   // see RegionalChoice::kinds
#endif
#if USP_MINI_NEAREST
  MapPoint home_;          // the owner's place, see setChoice()
  MapPoint point_;         // where the current target is
  float course_=0;         // where it flies, degrees clockwise from north
  bool hasCourse_=false;   // course_ is known
  bool areaOnly_=false;    // only its region is known: point_ is not a real place
  float bestKm_=0;         // distance of the nearest target found so far
#endif

  // The bit of a field the panel reads; 0 for any other field.
  static uint16_t fieldBit(const char* key) {
    if(!strcmp(key,"type"))return kType;
    if(!strcmp(key,"region"))return kRegion;
    if(!strcmp(key,"id"))return kId;
    if(USP_TEXT_IS(key,"status"))return kStatus;
#if USP_MINI_NEAREST
    if(USP_TEXT_IS(key,"areaOnly"))return kAreaOnly;
    if(USP_TEXT_IS(key,"lat"))return kLat;
    if(USP_TEXT_IS(key,"lon"))return kLon;
    if(USP_TEXT_IS(key,"heading"))return kHeading;
#endif
    return 0;
  }
  // The array of targets.
  bool targets(uint16_t region,RegionalTargets& out) {
    if(!this->take('['))return false;
    if(this->take(']'))return true;
    do { if(!target(region,out))return false; } while(this->take(','));
    return this->take(']');
  }
  // One "key": value pair of a target. The fields the panel reads are kept,
  // the rest is skipped. A value of a kind the panel does not expect (a
  // list, an object, null in place of a text) is skipped as well: the field
  // then counts as absent.
  bool field() {
    if(!text(key_,sizeof(key_)) || !this->take(':'))return false;
    const uint16_t bit=fieldBit(key_);
    // A field the panel uses must not come twice in one target.
    if(seen_&bit)return false;
    seen_|=bit;
    this->whitespace();
    const int c=this->c_;
    if(!bit || c=='{' || c=='[')return skipValue();
    return c=='"'?textValue(bit):plainValue(bit);
  }
  // A kept field whose value is a text.
  bool textValue(uint16_t bit) {
    if(bit==kType)return text(type_,sizeof(type_));
    if(bit==kId)return text(id_,sizeof(id_));
    if(bit==kRegion) {
      if(!text(region_,sizeof(region_)))return false;
      // A region name too long to keep is still a region (not a known one):
      // the target must not count as "without a region".
      if(this->textCut_)strcpy(region_,"?");
      return true;
    }
    if(bit!=kStatus)return skipValue();   // a number written as a text: not used
    // token_ is the spare text buffer of RegionalParser.
    if(!text(this->token_,sizeof(this->token_)))return false;
    // Any other word ("active", or one NEPTUN adds later) is a live target.
    gone_=USP_TEXT_IS(this->token_,"stale") || USP_TEXT_IS(this->token_,"resolved");
    return true;
  }
  // A kept field whose value is a number, true, false or null.
  bool plainValue(uint16_t bit) {
    if(bit==kId)return scalar(id_,sizeof(id_));   // a numeric id is kept as its text
#if USP_MINI_NEAREST
    if(bit&(kAreaOnly|kLat|kLon|kHeading)) {
      char* value=this->token_;
      if(!scalar(value,sizeof(this->token_)))return false;
      // A value that is not a number (null) leaves the field unknown.
      if(bit==kAreaOnly)areaOnly_=USP_TEXT_IS(value,"true");
      else if(bit==kLat)decimalNumber(value,point_.lat);
      else if(bit==kLon)decimalNumber(value,point_.lon);
      else hasCourse_=decimalNumber(value,course_);
      return true;
    }
#endif
    return skipValue();
  }
  // Read one target into the fields above. False for a broken list.
  bool readTarget() {
    type_[0]=region_[0]=id_[0]=0;
    seen_=0;
    gone_=false;
#if USP_MINI_NEAREST
    point_=MapPoint{};
    hasCourse_=areaOnly_=false;
#endif
    if(!this->take('{'))return false;
    if(this->take('}'))return true;
    do { if(!field())return false; } while(this->take(','));
    return this->take('}');
  }
  // One target: its kind is added to the region or to the unplaced missiles.
  bool target(uint16_t region,RegionalTargets& out) {
    if(!readTarget())return false;
    if(out.total<0xFFFF)++out.total;
    if(gone_)return true;   // no longer tracked: counted nowhere
    const uint8_t kind=targetBits(type_);
    const uint16_t place=region_[0]?regionId(region_):0;   // 0: none, or unknown
#if USP_MINI_ALERT_MAP
    if(kinds_)noteOnMap(place,kind);
#endif
    if(place==region) {
      if(out.matched<0xFFFF)++out.matched;
      out.bits|=kind;
    } else if(!region_[0] && (kind&(Missile|Ballistic))) {
      out.unplaced|=kind;
      if(out.unplacedCount<kUnplacedIdsMax)
        out.unplacedIds[out.unplacedCount]=idPrint(id_);
      if(out.unplacedCount<0xFFFF)++out.unplacedCount;
    }
#if USP_MINI_NEAREST
    nearest(kind,out);
#endif
    return true;
  }
#if USP_MINI_ALERT_MAP
  // Give the current target to the alert map. In the enlarged region it also
  // gets a mark at its place, unless only its region is known.
  void noteOnMap(uint16_t place,uint8_t kind) {
    kinds_->note(place,kind);
#if USP_MINI_NEAREST
    const uint8_t area=mapArea(place);
    uint8_t x,y;
    if(area && area==kinds_->enlarged() && !areaOnly_ &&
       oblastPoint(area,point_.lat,point_.lon,x,y))kinds_->marks.add(kind,x,y);
#endif
  }
#endif
#if USP_MINI_NEAREST
  // Keep the current target as the nearest one when it is closer than
  // those before it. A target of which only the region is known has no
  // real place (NEPTUN: it must not be shown with a distance).
  void nearest(uint8_t kind,RegionalTargets& out) {
    NearestTarget seen;
    float km;
    if(areaOnly_ || !describeTarget(home_,point_,kind,hasCourse_,course_,seen,km))return;
    if(out.nearest.kind && km>=bestKm_)return;
    bestKm_=km;
    out.nearest=seen;
  }
#endif
};
}  // namespace uspmini
