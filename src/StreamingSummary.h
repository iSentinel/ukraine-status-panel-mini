#pragma once
#include "MiniPowerSpan.h"
namespace uspmini {
// Checks the power schedule summary byte by byte while it arrives, so the
// whole reply (2 to 9 KB) never has to be kept in memory. Only the summary
// revision and time are kept (PowerSummary).
class StreamingSummary {
  enum State:uint8_t {KeyFirst,KeyNext,Colon,ObjValue,ObjAfter,ArrFirst,ArrValue,ArrAfter};
  enum Token:uint8_t {None,Key,Str,Number,Literal};
  enum Num:uint8_t {Minus,Zero,Int,Dot,Frac,Exp,Sign,Digits};
  enum Esc:uint8_t {Plain,Slash,Hex,LowSlash,LowU,LowHex};
  struct Frame {State state;uint8_t base;};
 public:
  // Longest reply that is read. The service repeats the whole text of a notice
  // about emergency outages for each region it names, about 600 bytes a time:
  // on 2026-12-30 eleven regions made 8,312 bytes. This has room for two such
  // notices for all 25 regions. A longer limit takes no more memory, and the
  // time limit of the request (MiniPowerBudget.h) holds as before.
  static constexpr size_t kCap=32768;
  bool feed(const char* p,size_t n){
    if(bad_||finished_||(!p&&n)||n>kCap-total_)return fail();
    total_+=n;
    for(size_t i=0;i<n;++i)if(!byte(uint8_t(p[i])))return fail();
    return true;
  }
  bool finish(int64_t now,PowerSummary& out){
    if(bad_||finished_||token_!=None||!done_||depth_||fields_!=7||
       !recent(value_.at,now,120))return fail();
    finished_=true;out=value_;return true;
  }
 private:
  Frame frames_[7]{};
  uint32_t hashes_[64]{};
  PowerSummary value_{};
  size_t total_=0;
  uint32_t hash_=0,cp_=0,min_=0;
  uint16_t hex_=0;
  char raw_[42]{},key_[4]{};
  uint8_t depth_=0,used_=0,fields_=0,target_=0,captured_=0,keyLen_=0;
  uint8_t utfLeft_=0,hexLeft_=0,litPos_=0;
  const char* literal_=nullptr;
  Token token_=None;
  Num num_=Zero;
  Esc esc_=Plain;
  bool bad_=false,done_=false,finished_=false;
  bool fail(){bad_=true;return false;}
  static bool digit(uint8_t c){return c>='0'&&c<='9';}
  static bool ws(uint8_t c){return c==' '||c=='\t'||c=='\r'||c=='\n';}
  bool push(State s){
    if(depth_==7)return false;
    frames_[depth_++]={s,used_};return true;
  }
  bool pop(){
    used_=frames_[--depth_].base;
    if(!depth_)done_=true;
    return true;
  }
  bool save(uint8_t c){
    if(!target_)return true;
    if(captured_==sizeof(raw_))return false;
    raw_[captured_++]=char(c);return true;
  }
  bool endValue(){
    token_=None;
    if(!target_)return true;
    PowerSpan s(raw_,raw_+captured_);
    bool demo;Stamp at;
    if(target_==1){if(!spanU32(s,value_.rev))return false;}
    else if(target_==2){if(!spanBool(s,demo))return false;value_.real=!demo;}
    else {if(!spanStamp(s,at))return false;value_.at=at.epoch;value_.nanos=at.nanos;}
    fields_|=target_==1?1:target_==2?2:4;
    target_=0;return true;
  }
  bool endKey(){
    Frame& f=frames_[depth_-1];
    if(used_>=64)return false;
    for(unsigned i=f.base;i<used_;++i)if(hashes_[i]==hash_)return false;
    hashes_[used_++]=hash_;
    target_=0;
    if(depth_==1){
      if(keyLen_==3&&!memcmp(key_,"rev",3))target_=1;
      else if(keyLen_==4&&!memcmp(key_,"demo",4))target_=2;
      else if(keyLen_==2&&!memcmp(key_,"at",2))target_=3;
    }
    token_=None;f.state=Colon;return true;
  }
  bool stringByte(uint8_t c){
    if(token_==Key){
      if(c=='"')return endKey();
      if(c<32||c>=127||c=='\\')return false;
      hash_=(hash_^c)*16777619u;
      if(keyLen_<4)key_[keyLen_++]=char(c);else keyLen_=5;
      return true;
    }
    if(!save(c))return false;
    if(utfLeft_){
      if((c&0xc0)!=0x80)return false;
      cp_=(cp_<<6)|(c&63);
      return --utfLeft_|| (cp_>=min_&&cp_<=0x10ffff&&!(cp_>=0xd800&&cp_<=0xdfff));
    }
    if(esc_==Hex||esc_==LowHex){
      unsigned v;
      if(digit(c))v=c-'0';else if(c>='a'&&c<='f')v=c-'a'+10;
      else if(c>='A'&&c<='F')v=c-'A'+10;else return false;
      hex_=uint16_t((hex_<<4)|v);
      if(--hexLeft_)return true;
      if(esc_==LowHex){esc_=Plain;return hex_>=0xdc00&&hex_<=0xdfff;}
      if(!hex_||(hex_>=0xdc00&&hex_<=0xdfff))return false;
      esc_=hex_>=0xd800&&hex_<=0xdbff?LowSlash:Plain;return true;
    }
    if(esc_==LowSlash){esc_=LowU;return c=='\\';}
    if(esc_==LowU){esc_=LowHex;hexLeft_=4;hex_=0;return c=='u';}
    if(esc_==Slash){
      esc_=Plain;
      if(c=='u'){esc_=Hex;hexLeft_=4;hex_=0;return true;}
      return c=='"'||c=='\\'||c=='/'||c=='b'||c=='f'||c=='n'||c=='r'||c=='t';
    }
    if(c=='"')return endValue();
    if(c<32)return false;
    if(c=='\\'){esc_=Slash;return true;}
    if(c<128)return true;
    if(c>=0xc2&&c<=0xdf){utfLeft_=1;cp_=c&31;min_=0x80;}
    else if(c>=0xe0&&c<=0xef){utfLeft_=2;cp_=c&15;min_=0x800;}
    else if(c>=0xf0&&c<=0xf4){utfLeft_=3;cp_=c&7;min_=0x10000;}
    else return false;
    return true;
  }
  bool numberByte(uint8_t c,bool& consumed){
    consumed=true;
    switch(num_){
      case Minus:if(!digit(c))return false;num_=c=='0'?Zero:Int;break;
      case Zero:case Int:
        if(digit(c)){if(num_==Zero)return false;}
        else if(c=='.')num_=Dot;
        else if(c=='e'||c=='E')num_=Exp;
        else consumed=false;
        break;
      case Dot:if(!digit(c))return false;num_=Frac;break;
      case Frac:if(c=='e'||c=='E')num_=Exp;else if(!digit(c))consumed=false;break;
      case Exp:if(c=='+'||c=='-')num_=Sign;else if(digit(c))num_=Digits;else return false;break;
      case Sign:if(!digit(c))return false;num_=Digits;break;
      case Digits:if(!digit(c))consumed=false;break;
    }
    return consumed?save(c):endValue();
  }
  bool beginValue(uint8_t c){
    if(depth_>=7)return false; // value depth >6
    captured_=0;
    if(c=='{'||c=='['){if(target_)return false;return push(c=='{'?KeyFirst:ArrFirst);}
    if(!save(c))return false;
    if(c=='"'){token_=Str;esc_=Plain;utfLeft_=0;return true;}
    if(c=='t'||c=='f'||c=='n'){
      token_=Literal;literal_=c=='t'?"true":c=='f'?"false":"null";litPos_=1;return true;
    }
    if(c=='-'||digit(c)){token_=Number;num_=c=='-'?Minus:c=='0'?Zero:Int;return true;}
    return false;
  }
  bool byte(uint8_t c){
    if(token_==Key||token_==Str)return stringByte(c);
    if(token_==Literal){
      if(c!=uint8_t(literal_[litPos_++])||!save(c))return false;
      return literal_[litPos_]?true:endValue();
    }
    if(token_==Number){bool consumed;if(!numberByte(c,consumed))return false;if(consumed)return true;}
    if(ws(c))return true;
    if(done_)return false;
    if(!depth_)return c=='{'&&push(KeyFirst);
    Frame& f=frames_[depth_-1];
    switch(f.state){
      case KeyFirst:if(c=='}')return pop();[[fallthrough]];
      case KeyNext:if(c!='"')return false;token_=Key;hash_=2166136261u;keyLen_=0;return true;
      case Colon:if(c!=':')return false;f.state=ObjValue;return true;
      case ObjValue:f.state=ObjAfter;return beginValue(c);
      case ObjAfter:if(c=='}')return pop();if(c!=',')return false;f.state=KeyNext;return true;
      case ArrFirst:if(c==']')return pop();[[fallthrough]];
      case ArrValue:f.state=ArrAfter;return beginValue(c);
      case ArrAfter:if(c==']')return pop();if(c!=',')return false;f.state=ArrValue;return true;
    }
    return false;
  }
};
}
