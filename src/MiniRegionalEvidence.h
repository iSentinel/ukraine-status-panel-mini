#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef ARDUINO
#include <pgmspace.h>
#endif

namespace uspmini {
enum class RegionalEvidence : uint8_t { Unknown, Warning, Active };
struct RegionalFrame {
  RegionalEvidence evidence=RegionalEvidence::Unknown;
  uint32_t version=0;
  char updatedAt[40]={};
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
  bool parse(uint16_t selected,RegionalFrame& output) {
    if(!validRegion(selected) || !take('{'))return false;
    RegionalFrame frame;
    unsigned fields=0;
    do {
      char key[20];
      if(!string(key,sizeof(key)) || !take(':'))return false;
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
  bool raionList_=false;           // reading the "raions" list now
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
  bool unicode(char* out,size_t cap,size_t& n) {
    uint16_t cp=0;
    for(int i=0;i<4;++i){
      const int d=hex(c_);if(d<0)return false;
      cp=uint16_t(cp*16+d);advance();
    }
    if(cp<32 || (cp>=0xd800&&cp<=0xdfff))return false;
    if(cp<128)return append(out,cap,n,cp);
    if(cp<2048)return append(out,cap,n,0xc0|(cp>>6)) &&
        append(out,cap,n,0x80|(cp&63));
    return append(out,cap,n,0xe0|(cp>>12)) &&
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
    return scalar(nullptr,0);
  }
  // A number, true, false or null. With `out` its text is kept (cut to
  // `size`); without `out` it is only skipped.
  bool scalar(char* out,size_t size) {
    size_t n=0;
    while(this->c_=='-' || this->c_=='+' || this->c_=='.' ||
          (this->c_>='0' && this->c_<='9') || (this->c_>='a' && this->c_<='z') ||
          (this->c_>='A' && this->c_<='Z')) {
      if(out && n+1<size)out[n]=char(this->c_);
      ++n;
      this->advance();
    }
    if(out && size)out[n<size?n:size-1]=0;
    return n>0;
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
  bool record(uint16_t selected,RegionalFrame& frame) {
    if(!take('{') || frame.entries>=512)return false;
    unsigned fields=0;
    uint16_t region=0;
    bool ownDistrict=false;   // the record's key is the chosen district
    RegionalEvidence evidence=RegionalEvidence::Unknown;
    do {
      if(!string(token_,sizeof(token_)) || !take(':'))return false;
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
