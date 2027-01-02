#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Automatic network name of the panel: usp-<model>-<last 6 hex of Wi-Fi MAC>,
// for example usp-ultra-4d5e6f. The same name is used for DHCP and mDNS.
namespace uspmini {
constexpr size_t kHostnameCapacity=32;
// Short model words that may appear in an automatic name. Keep this list in
// step with FW_HOST_MODEL in BoardTarget.h: names of the automatic form with
// any of these words are reserved (see reservedHostname).
constexpr const char* kHostModels[]={"ultra","sdc2","c2","nmtv","pro","radar360",
                                      "amoled216","muma154","strip349"};
constexpr size_t kMacTailDigits=6;  // last three MAC bytes as hex
inline bool hostAlnum(char c) {
  return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');
}
inline bool hostHex(char c) {
  return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');
}
inline bool validHostname(const char* s) {
  if(!s)return false;
  size_t n=strlen(s);
  if(!n||n>=kHostnameCapacity||!hostAlnum(s[0])||!hostAlnum(s[n-1]))return false;
  for(size_t i=0;i<n;++i)if(!hostAlnum(s[i])&&s[i]!='-')return false;
  return true;
}
// Lower case of a Latin letter; other characters stay as they are.
inline char hostLower(char c) {
  return (c>='A'&&c<='Z')?static_cast<char>(c-'A'+'a'):c;
}
// True when `s` starts with `word`, ignoring the case of letters. `word` is
// written in lower case. Stops at the end of `s`, so a shorter `s` is safe.
inline bool startsNoCase(const char* s,const char* word) {
  for(;*word;++s,++word)if(hostLower(*s)!=*word)return false;
  return true;
}
// True when `s` is `prefix` followed by exactly `digits` hex characters.
inline bool prefixHex(const char* s,const char* prefix,size_t digits) {
  const size_t p=strlen(prefix);
  if(strlen(s)!=p+digits||memcmp(s,prefix,p)!=0)return false;
  for(size_t i=p;i<p+digits;++i)if(!hostHex(s[i]))return false;
  return true;
}
// True for usp-<known model> and usp-<known model>-<6 hex>: the form of the
// automatic name. Such a name is reserved: it cannot be newly saved as a
// custom name (see acceptedHostname), so a saved name of this form is always
// one the owner typed before 0.6.1 and is kept.
// Network names do not depend on letter case (USP-Ultra.local is the same
// name as usp-ultra.local), so any mix of upper and lower case is reserved.
inline bool reservedHostname(const char* s) {
  if(!s||!startsNoCase(s,"usp-"))return false;
  for(const char* model:kHostModels){
    const size_t m=strlen(model);
    if(!startsNoCase(s+4,model))continue;
    if(s[4+m]==0)return true;  // fallback name without the MAC part
    if(s[4+m]=='-'&&prefixHex(s+5+m,"",kMacTailDigits))return true;
  }
  return false;
}
// Saved names that mean "use the automatic name": empty and the automatic
// names of 0.6.0 and earlier (usp-mini, usp-mini-<12 hex>). A copied backup
// with such a name therefore gets the new unit's own name.
// Letter case matters here on purpose, as in 0.6.0: a saved USP-Mini was a
// name the owner typed, and it is kept after the update.
inline bool automaticHostname(const char* s) {
  if(!s||!*s||strcmp(s,"usp-mini")==0)return true;
  return prefixHex(s,"usp-mini-",12);
}
// May `wanted` be saved, given the name saved now? Empty selects the
// automatic name. A reserved name is refused unless it is the saved one
// already, so a name kept from an older version can be saved again as is.
inline bool acceptedHostname(const char* wanted,const char* saved) {
  if(!wanted)return false;
  if(!*wanted)return true;
  if(!validHostname(wanted))return false;
  return !reservedHostname(wanted)||(saved&&strcmp(wanted,saved)==0);
}
inline bool usableStationMac(const uint8_t* mac) {
  if(!mac||(mac[0]&1))return false;
  uint8_t any=0;
  for(size_t i=0;i<6;++i)any|=mac[i];
  return any!=0;
}
// Writes the name to use into `out`. `model` is one of kHostModels.
// Returns false only for an automatic-name MAC failure: `out` then holds
// usp-<model>, which is valid but may be shared with another panel.
inline bool resolveHostname(const char* saved,const char* model,
                            const uint8_t* mac,char (&out)[kHostnameCapacity]) {
  if(!automaticHostname(saved)&&validHostname(saved)){
    memcpy(out,saved,strlen(saved)+1);
    return true;
  }
  const size_t base=4+strlen(model);  // length of "usp-<model>"
  memcpy(out,"usp-",4);
  memcpy(out+4,model,strlen(model)+1);
  if(!usableStationMac(mac))return false;
  constexpr char hex[]="0123456789abcdef";
  out[base]='-';
  for(size_t i=0;i<3;++i){  // MAC bytes 3..5 differ from chip to chip
    out[base+1+2*i]=hex[mac[3+i]>>4];
    out[base+2+2*i]=hex[mac[3+i]&15];
  }
  out[base+1+kMacTailDigits]=0;
  return true;
}
} // namespace uspmini
