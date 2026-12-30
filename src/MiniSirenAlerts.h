#pragma once
// Reads the alerts of siren.pp.ua for a chosen region or district
// (docs/ALERT_SOURCES.md). NEPTUN is read by RegionalParser
// (MiniRegionalEvidence.h).
//
// The answer is about one place (sirenPlaceUrl()). It has one record for each
// place in it with an alert: a region ("State"), a district or a community,
// with the kinds of its alerts and their start. Only air alerts ("AIR") count
// here, as in the list of NEPTUN.
//
// Fails closed: a list that is cut off or not in the expected form gives
// nothing, and the panel then asks NEPTUN. An empty list is a good answer: the
// place has no alert. No network code here, so
// tests/test_siren_alerts.cpp builds this file on a computer.
#include <stdint.h>
#include <string.h>
#include "MiniFlashText.h"   // USP_TEXT_IS
#include "MiniPowerCalendar.h"   // parseStamp()
#include "MiniRegionalEvidence.h"
#include "MiniSirenPlaces.h"

namespace uspmini {
/** Short number of a district key, the same as in tools/make_siren_places.py. */
inline uint16_t sirenKeyHash(const char* key) {
  uint32_t value=2166136261u;
  while(*key)value=(value^uint8_t(*key++))*16777619u;
  return uint16_t(value>>16)^uint16_t(value);
}

/** Copy one item of a table that is kept in flash. */
template<class Item> Item sirenItem(const Item& stored) {
  Item item;
#ifdef ARDUINO
  memcpy_P(&item,&stored,sizeof(item));
#else
  memcpy(&item,&stored,sizeof(item));
#endif
  return item;
}

/**
 * Number of a district in the service.
 *
 * @param region region id of the district
 * @param key    its NEPTUN key, as the settings keep it
 * @return 0 when the service does not know the district (Crimea and four
 *         districts of Luhansk region)
 */
inline uint16_t sirenDistrict(uint16_t region,const char* key) {
  const uint16_t wanted=sirenKeyHash(key);
  uint16_t id=kFirstSirenDistrict;
  for(const auto& stored:kSirenDistricts) {
    const SirenDistrict item=sirenItem(stored);
    if(item.region==region&&item.key==wanted)return id;
    ++id;
  }
  return 0;
}

/** Region of a district; 0 for a number that is not a district. */
inline uint16_t sirenRegion(uint32_t district) {
  constexpr uint32_t count=sizeof(kSirenDistricts)/sizeof(kSirenDistricts[0]);
  if(district<kFirstSirenDistrict||district-kFirstSirenDistrict>=count)return 0;
  return sirenItem(kSirenDistricts[district-kFirstSirenDistrict]).region;
}

/** District of a city that the list has next to the regions; 0: not one. */
inline uint16_t sirenCityDistrict(uint32_t city) {
  for(const auto& stored:kSirenCities) {
    const SirenCity item=sirenItem(stored);
    if(item.id==city)return item.district;
  }
  return 0;
}

/** District of a community; 0 for a number that is not a community. */
inline uint16_t sirenCommunityDistrict(uint32_t community) {
  if(community>kLastSirenCommunity)return 0;
  uint16_t id=kFirstSirenDistrict,found=0,nearest=0;
  for(const auto& stored:kSirenDistricts) {
    const uint16_t first=sirenItem(stored).community;
    if(first<=community&&first>nearest) { nearest=first; found=id; }
    ++id;
  }
  return found;
}

/** Address of the alerts of one place, with those of the districts and
 *  communities in it. For a district also the alert of its whole region. */
inline void sirenPlaceUrl(char (&out)[64],uint16_t region,const char* key) {
  const unsigned id=key[0]?sirenDistrict(region,key):region;
  USP_SNPRINTF(out,sizeof(out),"https://siren.pp.ua/uasiren/v1/regions/%u/alerts?scope=all",id);
}

/** Strict reader of the list. It fills the same RegionalFrame as RegionalParser. */
template<class Reader> class SirenParser : public RegionalParser<Reader> {
 public:
  explicit SirenParser(Reader& input,uint32_t maxBytes=kSirenMaxBytes)
      :RegionalParser<Reader>(input,maxBytes){}
  /** Longest answer that is read. One place of it takes about 400 bytes, and
   *  a region has fewer than 100 districts and communities. */
  static constexpr uint32_t kSirenMaxBytes=65535;

  void setChoice(const RegionalChoice& choice) {
    RegionalParser<Reader>::setChoice(choice);
    dayAgo_=choice.dayAgo;
  }

  /**
   * Read the list to its end.
   *
   * @param selected region that the panel watches
   * @param output   gets the highest level in that region (or in the chosen
   *                 district); unchanged when the list is refused
   * @return false for a list that cannot be trusted
   */
  bool parse(uint16_t selected,RegionalFrame& output) {
    chosen_=this->district_?sirenDistrict(selected,this->district_):0;
    if(!validRegion(selected)||(this->district_&&!chosen_)||!this->take('['))return false;
    RegionalFrame frame;
    if(!this->take(']')) {
      do { if(!place(selected,frame))return false; } while(this->take(','));
      if(!this->take(']'))return false;
    }
    this->whitespace();
    if(this->c_!=-1||this->overflow_)return false;
    output=frame;
    return true;
  }

 private:
  enum class Kind : uint8_t { Unknown, Region, District, Community };
  /** One alert of one place. */
  struct Record {
    uint32_t id=0;
    Kind kind=Kind::Unknown;
    bool air=false;
    char since[20]={};    // its start, "2026-12-26T20:54:00"
    RegionalEvidence level=RegionalEvidence::Unknown;
  };
  /** A place of the service; its number does not change. */
  struct Place {
    uint16_t region=0;
    uint16_t district=0;   // 0: a whole region
    Kind kind=Kind::Unknown;
  };
  uint16_t chosen_=0;            // number of the chosen district, 0: all of them
  const char* dayAgo_=nullptr;   // see RegionalChoice::dayAgo

  /** The next text into token_; one that is too long is kept as "". */
  bool word() { return this->text(this->token_,sizeof(this->token_)); }

  /** A number written as a text: "703". */
  bool numberText(uint32_t& value) {
    if(!word()||!this->token_[0]||strlen(this->token_)>5)return false;
    value=0;
    for(const char* c=this->token_;*c;++c) {
      if(*c<'0'||*c>'9')return false;
      value=value*10+uint32_t(*c-'0');
    }
    return value<=UINT16_MAX;   // the numbers of regions have 16 bits
  }

  /** One place of the list: its number and its alerts matter. */
  bool place(uint16_t selected,RegionalFrame& frame) {
    if(!this->take('{'))return false;
    bool seen=false;
    do {
      if(!word()||!this->take(':'))return false;
      if(USP_TEXT_IS(this->token_,"regionId")) {
        uint32_t id=0;
        if(!numberText(id)||foreign(placeOf(id),selected))return false;
      } else if(!USP_TEXT_IS(this->token_,"activeAlerts")) {
        if(!this->skipValue())return false;
      } else if(seen||!alerts(selected,frame)) return false;
      else seen=true;
    } while(this->take(','));
    return seen&&this->take('}');
  }

  bool alerts(uint16_t selected,RegionalFrame& frame) {
    if(!this->take('['))return false;
    if(this->take(']'))return true;
    do {
      Record record;
      if(!alert(record)||!count(record,selected,frame))return false;
    } while(this->take(','));
    return this->take(']');
  }

  /** One alert: its place, kind, start and level, each given once. */
  bool alert(Record& record) {
    if(!this->take('{'))return false;
    unsigned fields=0;
    do {
      if(!word()||!this->take(':'))return false;
      const char* key=this->token_;
      const unsigned bit=USP_TEXT_IS(key,"regionId")?1:USP_TEXT_IS(key,"regionType")?2:
          USP_TEXT_IS(key,"type")?4:USP_TEXT_IS(key,"lastUpdate")?8:
          USP_TEXT_IS(key,"activeAlertLevels")?16:0;
      if(fields&bit)return false;
      fields|=bit;
      if(!field(bit,record))return false;
    } while(this->take(','));
    return (fields&15)==15&&this->take('}');
  }

  /** The start of an alert: a real date and time in UTC, with or without a
   *  fraction of a second. A damaged one could look old and hide an alert. */
  bool start(Record& record) {
    Stamp stamp;
    if(!word()||!parseStamp(this->token_,stamp)||stamp.offset)return false;
    memcpy(record.since,this->token_,19);
    return true;
  }

  bool field(unsigned bit,Record& record) {
    const char* value=this->token_;
    switch(bit) {
      case 0: return this->skipValue();   // a field the panel does not use
      case 1: return numberText(record.id);
      case 2:
        if(!word())return false;
        record.kind=USP_TEXT_IS(value,"State")?Kind::Region:USP_TEXT_IS(value,"District")?Kind::District:
            USP_TEXT_IS(value,"Community")?Kind::Community:Kind::Unknown;
        return true;
      case 4:
        if(!word())return false;
        record.air=USP_TEXT_IS(value,"AIR");
        return value[0]!=0;
      case 8: return start(record);
      default: return levels(record.level);
    }
  }

  /** The list of levels; the highest one counts. */
  bool levels(RegionalEvidence& level) {
    if(!this->take('['))return false;
    if(this->take(']'))return true;
    do {
      if(!this->take('{'))return false;
      do {
        if(!word()||!this->take(':'))return false;
        if(!USP_TEXT_IS(this->token_,"alertLevel")) {
          if(!this->skipValue())return false;
          continue;
        }
        if(!word())return false;
        const auto found=USP_TEXT_IS(this->token_,"Yellow")?RegionalEvidence::Warning:
            RegionalEvidence::Active;
        if(found>level)level=found;
      } while(this->take(','));
      if(!this->take('}'))return false;
    } while(this->take(','));
    return this->take(']');
  }

  /** What a number of the service stands for. */
  static Place placeOf(uint32_t id) {
    Place found;
    if((found.district=sirenCityDistrict(id)))found.kind=Kind::Region;   // listed as one
    else if(sirenRegion(id)) { found.district=uint16_t(id); found.kind=Kind::District; }
    else if((found.district=sirenCommunityDistrict(id)))found.kind=Kind::Community;
    else if(validRegion(uint16_t(id))) { found.region=uint16_t(id); found.kind=Kind::Region; }
    if(found.district)found.region=sirenRegion(found.district);
    return found;
  }

  /** True for a place that the panel did not ask about. */
  bool foreign(const Place& found,uint16_t selected) const {
    return found.kind!=Kind::Unknown&&(found.region!=selected||
           (chosen_&&found.district&&found.district!=chosen_));
  }

  /**
   * Count one alert. False when its place is not known or is not the one the
   * panel asked about: leaving out an alert could look like an all-clear, so
   * the whole answer is refused. The place is checked first, also for an
   * alert that does not count.
   */
  bool count(const Record& record,uint16_t selected,RegionalFrame& frame) {
    const Place found=placeOf(record.id);
    const bool known=found.kind!=Kind::Unknown;
    if(foreign(found,selected)||(known&&found.kind!=record.kind))return false;
    if(!record.air)return true;
    if(record.kind==Kind::Community) {
      // Some communities near the front have had an alert for months. With
      // them the alert of the whole district would never end; NEPTUN leaves
      // them out as well.
      if(dayAgo_&&strcmp(record.since,dayAgo_)<0)return true;
      if(!frame.oldest[0]||strcmp(record.since,frame.oldest)<0)
        memcpy(frame.oldest,record.since,sizeof(frame.oldest));
    }
    if(!known)return false;
    // An alert without a known level is taken as the higher one.
    const auto level=record.level==RegionalEvidence::Unknown?RegionalEvidence::Active:record.level;
    ++frame.entries;
    ++frame.matched;
    if(level>frame.evidence)frame.evidence=level;
    return true;
  }
};
}  // namespace uspmini
