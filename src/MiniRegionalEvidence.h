#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "MiniAlertMap.h"
#ifdef ARDUINO
#include <pgmspace.h>
#endif

namespace uspmini {
enum class RegionalEvidence : uint8_t { Unknown, Warning, Active };
struct RegionalFrame {
  RegionalEvidence evidence=RegionalEvidence::Unknown;
  uint32_t version=0;
  char updatedAt[40]={};
  // List of siren.pp.ua: the earliest start of an alert that counts only
  // during its first day, "2026-12-26T20:54:00"; "" when there is none.
  char oldest[20]={};
  uint16_t entries=0;
  uint16_t matched=0;
};
struct alignas(4) RegionName { char name[64]; uint16_t id; };
inline const RegionName (&regionNames())[30] {
#ifdef ARDUINO
  static const RegionName names[] PROGMEM={
#else
  static const RegionName names[]={
#endif
    {"Хмельницька область",3},{"Вінницька область",4},
    {"Рівненська область",5},{"Волинська область",8},
    {"Дніпропетровська область",9},{"Житомирська область",10},
    {"Закарпатська область",11},{"Запорізька область",12},
    {"Івано-Франківська область",13},{"Київська область",14},
    {"Кіровоградська область",15},{"Луганська область",16},
    {"Миколаївська область",17},{"Одеська область",18},
    {"Полтавська область",19},{"Сумська область",20},
    {"Тернопільська область",21},{"Харківська область",22},
    {"Херсонська область",23},{"Черкаська область",24},
    {"Чернігівська область",25},{"Чернівецька область",26},
    {"Львівська область",27},{"Донецька область",28},
    {"м. Київ",31},{"Київ",31},{"місто Київ",31},
    {"Автономна Республіка Крим",9999},{"АР Крим",9999},
    {"Севастополь",9999}
  };
  return names;
}
inline bool regionName(uint16_t wanted,char* out,size_t capacity) {
  if(!out || capacity<64)return false;
  for(const auto& n:regionNames()) {
    uint16_t id;
#ifdef ARDUINO
    memcpy_P(&id,&n.id,sizeof(id));
#else
    id=n.id;
#endif
    if(id!=wanted)continue;
#ifdef ARDUINO
    memcpy_P(out,n.name,64);
#else
    memcpy(out,n.name,64);
#endif
    out[63]=0;
    return true;
  }
  out[0]=0;
  return false;
}
inline uint16_t regionId(const char* name) {
  for (const auto& n:regionNames()) {
#ifdef ARDUINO
    if(!strcmp_P(name,n.name)) {
      uint16_t id; memcpy_P(&id,&n.id,sizeof(id)); return id;
    }
#else
    if(!strcmp(n.name,name))return n.id;
#endif
  }
  return 0;
}
// A district is stored as its NEPTUN key (lowercase Ukrainian, the longest
// "білгород-дністровський" is 43 bytes in UTF-8) and its name for the screen
// without the word "район" (the longest is 45 bytes).
constexpr size_t kDistrictKeySize=48;
constexpr size_t kDistrictNameSize=48;
// Where the panel watches alerts: a region id and, optionally, the NEPTUN
// key of one of its districts (see RegionalParser::setDistrict()).
struct RegionalChoice {
  RegionalChoice(uint16_t r=31,const char* d=nullptr):region(r),district(d){}
  uint16_t region;
  const char* district;
  // The owner's place on the map, in degrees, for the nearest target
  // (MiniNearest.h). These defaults mean "not set".
  float lat=91, lon=181;
  // The time a day ago, "2026-12-26T20:54:00", for the list of siren.pp.ua
  // (MiniSirenAlerts.h); nullptr: not needed.
  const char* dayAgo=nullptr;
  // The answer of siren.pp.ua is about the chosen place only, not the whole
  // country: then an empty list is a good answer.
  bool onePlace=false;
#if USP_MINI_ALERT_MAP
  AlertMap* map=nullptr;   // gets the levels of all regions; nullptr: not needed
#endif
};
inline bool validRegion(uint16_t id) {
  return id==3 || id==4 || id==5 || (id>=8 && id<=28) ||
      id==31 || id==9999;
}
// Evidence only: absence must never imply a clear state. Transport framing,
// certificate validation and a verified freshness contract belong to caller.
// Strict, bounded schema reader; unexpected data fails closed.
template<class Reader> class RegionalParser {
 public:
  // maxBytes: the longest body that is read; a longer one fails.
  explicit RegionalParser(Reader& input,uint32_t maxBytes=65536)
      :input_(input),maxBytes_(maxBytes){advance();}
  // Optional district: the NEPTUN "key" of one raion of the selected
  // region, for example "бучанський" (nullptr or "" = the whole region).
  // With a district, a record of the "raions" list counts only when its key
  // is this one; a record of the "oblasts" list (an alert for the whole
  // region) always counts. The text must outlive parse().
  void setDistrict(const char* key){district_=key&&key[0]?key:nullptr;}
  // Everything a reader takes from the owner's choice of place. The alert
  // list needs the district; TargetScanner has its own setChoice().
  void setChoice(const RegionalChoice& choice) {
    setDistrict(choice.district);
#if USP_MINI_ALERT_MAP
    map_=choice.map;
#endif
  }
  bool parse(uint16_t selected,RegionalFrame& output) {
    if(!validRegion(selected) || !take('{'))return false;
    RegionalFrame frame;
    unsigned fields=0;
    do {
      char key[20];   // a longer key is none of the ones below: kept as "" and skipped
      if(!text(key,sizeof(key)) || !take(':'))return false;
      unsigned bit=0;
      if(!strcmp(key,"version")) {
        bit=1;if(!number(frame.version))return false;
      } else if(!strcmp(key,"updatedAt")) {
        bit=2;if(!string(frame.updatedAt,sizeof(frame.updatedAt)) || !frame.updatedAt[0])return false;
      } else if(!strcmp(key,"raions")) {
        bit=4;raionList_=true;if(!array(selected,frame))return false;
      } else if(!strcmp(key,"oblasts")) {
        bit=8;raionList_=false;if(!array(selected,frame))return false;
      } else if(skipValue()) {
        continue;   // a field the panel does not use: skipped
      } else return false;
      if(fields&bit)return false;
      fields|=bit;
    } while(take(','));
    if(fields!=15 || !take('}'))return false;
    whitespace();
    if(c_!=-1 || overflow_)return false;
    output=frame;
    return true;
  }
 protected:   // shared with TargetScanner (MiniRegionalTargets.h)
  Reader& input_;
  uint32_t maxBytes_;
  int c_=-1;
  uint32_t bytes_=0;
  bool overflow_=false;
  char token_[96]={};
  const char* district_=nullptr;   // see setDistrict()
  bool textCut_=false;             // the last kept text() was too long: kept as ""
  bool raionList_=false;           // reading the "raions" list now
#if USP_MINI_ALERT_MAP
  AlertMap* map_=nullptr;          // see RegionalChoice::map
#endif
  void advance() {
    c_=input_.next();
    if(c_>=0 && ++bytes_>maxBytes_) {overflow_=true;c_=-1;}
  }
  void whitespace(){while(c_==' ' || c_=='\n' || c_=='\r' || c_=='\t')advance();}
  bool take(int expected){
    whitespace();if(c_!=expected)return false;advance();return true;
  }
  bool number(uint32_t& n) {
    whitespace();
    if(c_<'0'||c_>'9')return false;
    n=0;
    if(c_=='0'){advance();return !(c_>='0'&&c_<='9');}
    while(c_>='0'&&c_<='9'){
      const unsigned d=unsigned(c_-'0');
      if(n>(UINT32_MAX-d)/10u)return false;
      n=n*10u+d;advance();
    }
    return true;
  }
  static int hex(int c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
  }
  static bool append(char* out,size_t cap,size_t& n,unsigned c) {
    if(!c || n+1>=cap)return false;
    out[n++]=char(c);return true;
  }
  // Four hex digits of a \u escape; -1 when they are not hex digits.
  long hex4() {
    long cp=0;
    for(int i=0;i<4;++i){
      const int d=hex(c_);if(d<0)return -1;
      cp=cp*16+d;advance();
    }
    return cp;
  }
  // The rest of a \u escape (after "\u"), written out as UTF-8. A character
  // beyond 0xFFFF (an emoji) comes as two escapes in a row, a "high" and a
  // "low" half; a half alone is not valid.
  bool unicode(char* out,size_t cap,size_t& n) {
    long cp=hex4();
    if(cp<32)return false;
    if(cp>=0xdc00&&cp<=0xdfff)return false;          // a low half first
    if(cp>=0xd800&&cp<=0xdbff) {                     // a high half: the low one must follow
      if(c_!='\\')return false;
      advance();
      if(c_!='u')return false;
      advance();
      const long low=hex4();
      if(low<0xdc00||low>0xdfff)return false;
      cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
    }
    if(cp<128)return append(out,cap,n,cp);
    if(cp<2048)return append(out,cap,n,0xc0|(cp>>6)) &&
        append(out,cap,n,0x80|(cp&63));
    if(cp<0x10000)return append(out,cap,n,0xe0|(cp>>12)) &&
        append(out,cap,n,0x80|((cp>>6)&63)) && append(out,cap,n,0x80|(cp&63));
    return append(out,cap,n,0xf0|(cp>>18)) && append(out,cap,n,0x80|((cp>>12)&63)) &&
        append(out,cap,n,0x80|((cp>>6)&63)) && append(out,cap,n,0x80|(cp&63));
  }
  static bool validUtf8(const char* text,size_t size) {
    const auto* b=reinterpret_cast<const uint8_t*>(text);
    for(size_t i=0;i<size;) {
      const uint8_t a=b[i++];
      if(a<0x20 || a==0x7f)return false;
      if(a<0x80)continue;
      if(a<0xc2 || a>0xf4)return false;
      const size_t n=a<0xe0?1:a<0xf0?2:3;
      if(size-i<n)return false;
      const uint8_t next=b[i];
      if((a==0xe0&&next<0xa0)||(a==0xed&&next>=0xa0)||
         (a==0xf0&&next<0x90)||(a==0xf4&&next>=0x90))return false;
      for(size_t j=0;j<n;++j)if((b[i++]&0xc0)!=0x80)return false;
    }
    return true;
  }
  bool string(char* out,size_t cap) {
    if(!take('"'))return false;
    size_t n=0;
    while(c_!='"'){
      if(c_<32 || c_>255)return false;
      if(c_=='\\'){
        advance();
        if(c_=='u'){advance();if(!unicode(out,cap,n))return false;continue;}
        if(c_!='"'&&c_!='\\'&&c_!='/')return false;
      }
      if(!append(out,cap,n,unsigned(c_)))return false;
      advance();
    }
    advance();out[n]=0;return validUtf8(out,n);
  }
  // The character a JSON escape such as \n stands for, or 0 when the
  // letter after "\" is not one of the escapes JSON allows.
  static char escaped(int c) {
    switch(c) {
      case '"': return '"';
      case '\\': return '\\';
      case '/': return '/';
      case 'b': return '\b';
      case 'f': return '\f';
      case 'n': return '\n';
      case 'r': return '\r';
      case 't': return '\t';
      default: return 0;
    }
  }
  // One byte of a text, checked as UTF-8 while it streams by. `need` is how
  // many continuation bytes are still due, `low`/`high` the allowed range
  // of the next one (the rules of validUtf8()). False for a bad byte.
  static bool utf8Step(uint8_t b,uint8_t& need,uint8_t& low,uint8_t& high) {
    if(need) {
      if(b<low || b>high)return false;
      --need;low=0x80;high=0xbf;
      return true;
    }
    low=0x80;high=0xbf;
    if(b<0x80)return true;
    if(b<0xc2 || b>0xf4)return false;
    need=b<0xe0?1:b<0xf0?2:3;
    if(b==0xe0)low=0xa0;
    if(b==0xed)high=0x9f;
    if(b==0xf0)low=0x90;
    if(b==0xf4)high=0x8f;
    return true;
  }
  // A JSON string. With `out` it is kept (as UTF-8); a text longer than
  // `size` is kept as "" (no known name is that long). Without `out` it is
  // only skipped. Only the escapes of JSON and valid UTF-8 are accepted.
  bool text(char* out,size_t size) {
    if(!this->take('"'))return false;
    size_t n=0;
    bool fits=out!=nullptr;
    uint8_t need=0,low=0x80,high=0xbf;
    while(need || this->c_!='"') {
      if(this->c_<32 || this->c_>255)return false;   // also the end of input
      char part[5];
      size_t count=0;
      if(!need && this->c_=='\\') {
        this->advance();
        if(this->c_=='u') {
          this->advance();
          if(!this->unicode(part,sizeof(part),count))return false;
        } else if(!escaped(this->c_)) return false;
        else { part[count++]=escaped(this->c_); this->advance(); }
      } else {
        if(!utf8Step(uint8_t(this->c_),need,low,high))return false;
        part[count++]=char(this->c_); this->advance();
      }
      fits=fits && n+count<size;
      if(fits) { memcpy(out+n,part,count); n+=count; }
    }
    this->advance();
    if(out)out[fits?n:0]=0;
    textCut_=out && !fits;
    return true;
  }
  // Deepest nesting of objects and arrays in a skipped value.
  static constexpr unsigned kSkipDepth=16;
  // Longest number, true, false or null that is accepted.
  static constexpr size_t kScalarMax=32;

  // "key": of an object member that is skipped.
  bool memberKey() { return text(nullptr,0) && this->take(':'); }

  // Any JSON value: text, number, true/false/null, object or array, read
  // strictly by the JSON rules (commas, colons, matching brackets) without
  // recursion. Objects and arrays may be nested kSkipDepth deep.
  bool skipValue() {
    uint32_t objects=0;   // bit i set: the container at depth i is an object
    unsigned depth=0;
    for(;;) {
      this->whitespace();
      if(this->c_=='{' || this->c_=='[') {
        if(depth>=kSkipDepth)return false;
        const bool object=this->c_=='{';
        objects=object?objects|(1u<<depth):objects&~(1u<<depth);
        ++depth;
        this->advance();
        this->whitespace();
        if(this->c_!=(object?'}':']')) {        // not empty: first member
          if(object && !memberKey())return false;
          continue;
        }
        this->advance();                         // empty: a whole value
        --depth;
      } else if(this->c_=='"') {
        if(!text(nullptr,0))return false;
      } else if(!scalar(nullptr,0)) return false;
      // After a value: close containers, or a comma and the next member.
      for(;;) {
        if(!depth)return true;
        const bool object=(objects>>(depth-1))&1u;
        this->whitespace();
        if(this->c_==(object?'}':']')) { this->advance(); --depth; continue; }
        if(this->c_!=',')return false;
        this->advance();
        if(object && !memberKey())return false;
        break;
      }
    }
  }
  // A number (JSON rules: -0.5e3 yes, 01 or .5 or +1 no), true, false or
  // null. With `out` its text is kept; a value that does not fit in `size`
  // fails. Without `out` it is only skipped.
  bool scalar(char* out,size_t size) {
    this->whitespace();
    size_t n=0;
    auto keep=[&]() {
      if(out && n+1<size)out[n]=char(this->c_);
      ++n;
      this->advance();
    };
    auto digits=[&]() {
      if(this->c_<'0' || this->c_>'9')return false;
      while(this->c_>='0' && this->c_<='9')keep();
      return true;
    };
    if(this->c_=='t' || this->c_=='f' || this->c_=='n') {
      const char* word=this->c_=='t'?"true":this->c_=='f'?"false":"null";
      for(const char* w=word;*w;++w) { if(this->c_!=*w)return false; keep(); }
    } else {
      if(this->c_=='-')keep();
      if(this->c_=='0')keep();
      else if(!digits())return false;
      if(this->c_=='.') { keep(); if(!digits())return false; }
      if(this->c_=='e' || this->c_=='E') {
        keep();
        if(this->c_=='+' || this->c_=='-')keep();
        if(!digits())return false;
      }
    }
    // The value must end here: "01", "1x" or "truex" are not JSON.
    const int c=this->c_;
    if((c>='0'&&c<='9') || (c>='a'&&c<='z') || (c>='A'&&c<='Z') || c=='.' || c=='-' || c=='+')
      return false;
    if(n>kScalarMax || (out && n>=size))return false;
    if(out)out[n]=0;
    return true;
  }
  bool record(uint16_t selected,RegionalFrame& frame) {
    if(!take('{') || frame.entries>=512)return false;
    unsigned fields=0;
    uint16_t region=0;
    bool ownDistrict=false;   // the record's key is the chosen district
    RegionalEvidence evidence=RegionalEvidence::Unknown;
    do {
      // A key longer than token_ is none of the ones below: kept as "" and skipped.
      if(!text(token_,sizeof(token_)) || !take(':'))return false;
      unsigned bit=0;
      if(!strcmp(token_,"key"))bit=1;
      else if(!strcmp(token_,"name"))bit=2;
      else if(!strcmp(token_,"oblast"))bit=4;
      else if(!strcmp(token_,"level"))bit=8;
      else if(!strcmp(token_,"since"))bit=16;
      else if(skipValue())continue;   // a newer field (e.g. "reasons"): not needed
      else return false;
      if(fields&bit)return false;
      fields|=bit;
      if(!string(token_,sizeof(token_)) || !token_[0])return false;
      if(bit==1)ownDistrict=district_ && !strcmp(token_,district_);
      if(bit==4)region=regionId(token_);
      if(bit==8)evidence=!strcmp(token_,"red")?RegionalEvidence::Active:
          !strcmp(token_,"yellow")?RegionalEvidence::Warning:RegionalEvidence::Unknown;
    }while(take(','));
    if(fields!=31 || !take('}') || !region || evidence==RegionalEvidence::Unknown)return false;
    ++frame.entries;
#if USP_MINI_ALERT_MAP
    if(map_)map_->note(region,uint8_t(evidence),raionList_);
#endif
    // A district narrows only the "raions" list (see setDistrict()).
    if(region==selected && (!district_ || !raionList_ || ownDistrict)){
      ++frame.matched;
      if(uint8_t(evidence)>uint8_t(frame.evidence))frame.evidence=evidence;
    }
    return true;
  }
  bool array(uint16_t selected,RegionalFrame& frame) {
    if(!take('['))return false;
    if(take(']'))return true;
    do{if(!record(selected,frame))return false;}while(take(','));
    return take(']');
  }
};
}
