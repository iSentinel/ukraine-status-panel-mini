#pragma once
#include "MiniNetworkIdentity.h"
#include "MiniApPolicy.h"
#include <memory>
#include <new>
#include <utility>
namespace uspmini {
// All String fields in the selected Mini Settings ABI, including unused
// WiFi slots. Scalar/array members use the implicit value copy.
template<class S> bool sameSettingsStrings(const S& a,const S& b){
#if defined(USP_MINI_MQTT) && !USP_MINI_MQTT
  // The MQTT settings a build without MQTT keeps as text (Settings.h): a
  // copy that lost them must not be saved or used to roll back.
  if(!sameNetworkText(a.mqttKept,b.mqttKept))return false;
#endif
  for(unsigned i=0;i<sizeof(a.wifi)/sizeof(a.wifi[0]);++i)
    if(!sameNetworkText(a.wifi[i].ssid,b.wifi[i].ssid)||
       !sameNetworkText(a.wifi[i].pass,b.wifi[i].pass))return false;
  return sameNetworkText(a.hostname,b.hostname)&&
    sameNetworkText(a.apSsid,b.apSsid)&&sameNetworkText(a.apPass,b.apPass)&&
    sameNetworkText(a.clock.tz,b.clock.tz)&&sameNetworkText(a.clock.tzPosix,b.clock.tzPosix)&&
    sameNetworkText(a.clock.lang,b.clock.lang)&&
    sameNetworkText(a.auth.user,b.auth.user)&&sameNetworkText(a.auth.pass,b.auth.pass);
}
// Compare the bytes actually retained by Arduino String after assignment.
template<class Text> bool checkedText(Text& dst,const char* src,size_t size){
  if(!src || strlen(src)!=size)return false;
  dst=src;
  return dst.length()==size&&(!size||memcmp(dst.c_str(),src,size)==0);
}
template<class S> bool apCredentialUsable(const S& s){
  return !s.apBlocked&&validApPassword(s.apPass.c_str(),s.apPass.length());
}
template<class S> bool settingsUsable(const S& s){
  return !s.integrityFailed&&apCredentialUsable(s);
}
template<class S> bool assignApCredential(S& s,const char* p,size_t n){
  if(!validApPassword(p,n))return false;
  s.apBlocked=true;
  s.apPass=p;
  if(s.apPass.length()!=n||(n&&memcmp(s.apPass.c_str(),p,n)!=0))return false;
  s.apBlocked=false;
  return true;
}
// A failed rollback copy must not mutate live settings. Move restoration
// transfers existing buffers rather than attempting a second allocation.
// The copy is kept in the heap, not on the stack: the settings take more
// than a kilobyte, and the save that runs while the copy is kept (JSON text,
// file writes) needs most of the 4 KB stack of the ESP8266 sketch. With no
// memory for the copy nothing is changed and the result is false.
template<class S,class Apply,class Save,class Observe>
bool checkedSettingsTransaction(S& s,Apply apply,Save save,Observe observe){
  std::unique_ptr<S> previous(new (std::nothrow) S(s));
  if(!previous||!sameSettingsStrings(s,*previous))return false;
  if(apply(s)&&settingsUsable(s)&&save(s)){
    observe(*previous,s);return true;
  }
  s=std::move(*previous);
  return false;
}
}
