#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace uspmini {
constexpr size_t kHostnameCapacity=64;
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
// Reserve the generated namespace. A copied backup gets the new unit's ID.
inline bool automaticHostname(const char* s) {
  if(!s||!*s||strcmp(s,"usp-mini")==0)return true;
  if(strlen(s)!=21||memcmp(s,"usp-mini-",9)!=0)return false;
  for(size_t i=9;i<21;++i)if(!hostHex(s[i]))return false;
  return true;
}
inline bool usableStationMac(const uint8_t* mac) {
  if(!mac||(mac[0]&1))return false;
  uint8_t any=0;
  for(size_t i=0;i<6;++i)any|=mac[i];
  return any!=0;
}
// Returns false only for an automatic-name MAC failure. Output remains valid.
inline bool resolveHostname(const char* saved,const uint8_t* mac,
                            char (&out)[kHostnameCapacity]) {
  if(!automaticHostname(saved)&&validHostname(saved)){
    memcpy(out,saved,strlen(saved)+1);
    return true;
  }
  memcpy(out,"usp-mini",9);
  if(!usableStationMac(mac))return false;
  memcpy(out,"usp-mini-",9);
  constexpr char hex[]="0123456789abcdef";
  for(size_t i=0;i<6;++i){
    out[9+2*i]=hex[mac[i]>>4];
    out[10+2*i]=hex[mac[i]&15];
  }
  out[21]=0;
  return true;
}
} // namespace uspmini
