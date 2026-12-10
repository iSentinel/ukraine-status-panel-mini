#pragma once
#include <stdint.h>
#include <stddef.h>
namespace uspmini {
// A bounded JSON grammar preflight. ASCII unescaped keys only; collisions
// reject conservatively. Unknown values may be ignored by the adapter.
class PowerJsonGuard {
 public:
  bool check(const char* data,size_t size) {
    if(!data||!size||size>2048)return false;
    p_=data;end_=data+size;used_=0;
    ws();if(!value(0))return false;ws();return p_==end_;
  }
 private:
  const char* p_=nullptr;const char* end_=nullptr;
  uint32_t keys_[64]{};
  unsigned used_=0;
  char peek()const{return p_==end_?0:*p_;}
  bool take(char c){if(peek()!=c||p_==end_)return false;++p_;return true;}
  void ws(){while(p_!=end_&&(peek()==' '||peek()=='\r'||peek()=='\n'||peek()=='\t'))++p_;}
  static bool digit(char c){return c>='0'&&c<='9';}
  bool literal(const char* s){while(*s)if(!take(*s++))return false;return true;}
  bool hex4(uint16_t& out) {
    out=0;
    for(unsigned i=0;i<4;++i){
      const char c=peek();unsigned n;
      if(digit(c))n=c-'0';
      else if(c>='a'&&c<='f')n=c-'a'+10;
      else if(c>='A'&&c<='F')n=c-'A'+10;
      else return false;
      out=uint16_t((out<<4)|n);++p_;
    }
    return true;
  }
  bool unicodeEscape() {
    uint16_t u;
    if(!hex4(u)||u==0||(u>=0xdc00&&u<=0xdfff))return false;
    if(u<0xd800||u>0xdbff)return true;
    return take('\\')&&take('u')&&hex4(u)&&u>=0xdc00&&u<=0xdfff;
  }
  bool utf8(uint8_t lead) {
    unsigned n;uint32_t cp,min;
    if(lead>=0xc2&&lead<=0xdf){n=1;cp=lead&31u;min=0x80;}
    else if(lead>=0xe0&&lead<=0xef){n=2;cp=lead&15u;min=0x800;}
    else if(lead>=0xf0&&lead<=0xf4){n=3;cp=lead&7u;min=0x10000;}
    else return false;
    while(n--){
      if(p_==end_)return false;
      const uint8_t c=*p_++;
      if((c&0xc0)!=0x80)return false;
      cp=(cp<<6)|(c&63u);
    }
    return cp>=min&&cp<=0x10ffff&&!(cp>=0xd800&&cp<=0xdfff);
  }
  bool string(uint32_t* hash=nullptr) {
    if(!take('"'))return false;
    uint32_t h=2166136261u;
    while(p_!=end_){
      const unsigned char c=*p_++;
      if(c=='"'){if(hash)*hash=h;return true;}
      if(c<32)return false;
      if(hash){if(c>=127||c=='\\')return false;h=(h^c)*16777619u;}
      else if(c=='\\'){
        if(p_==end_)return false;
        const char e=*p_++;
        if(e=='u'){if(!unicodeEscape())return false;}
        else if(e!='"'&&e!='\\'&&e!='/'&&e!='b'&&e!='f'&&e!='n'&&e!='r'&&e!='t')return false;
      } else if(c>=128&&!utf8(c))return false;
    }
    return false;
  }
  bool number() {
    take('-');
    if(!take('0')){
      if(peek()<'1'||peek()>'9')return false;
      do{++p_;}while(digit(peek()));
    }
    if(take('.')){if(!digit(peek()))return false;do{++p_;}while(digit(peek()));}
    if(take('e')||take('E')){
      if(!take('+'))take('-');
      if(!digit(peek()))return false;
      do{++p_;}while(digit(peek()));
    }
    return true;
  }
  bool object(unsigned depth) {
    const unsigned base=used_;
    ws();if(take('}'))return true;
    do{
      ws();uint32_t h;
      if(!string(&h)||used_>=64)return false;
      for(unsigned i=base;i<used_;++i)if(keys_[i]==h)return false;
      keys_[used_++]=h;
      ws();if(!take(':')||!value(depth+1))return false;
      ws();
    }while(take(','));
    used_=base;return take('}');
  }
  bool array(unsigned depth) {
    ws();if(take(']'))return true;
    do{if(!value(depth+1))return false;ws();}while(take(','));
    return take(']');
  }
  bool value(unsigned depth) {
    if(depth>6)return false;
    ws();
    if(take('{'))return object(depth);
    if(take('['))return array(depth);
    if(peek()=='"')return string();
    if(peek()=='t')return literal("true");
    if(peek()=='f')return literal("false");
    if(peek()=='n')return literal("null");
    return number();
  }
};
}
