#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace uspmini {
template<class Text> bool sameNetworkText(const Text& a,const Text& b){
  const size_t n=a.length();
  return n==b.length()&&(!n||memcmp(a.c_str(),b.c_str(),n)==0);
}
template<class S> bool sameNetworkIdentity(const S& a,const S& b){
  if(a.wifiCount!=b.wifiCount||a.wifiCount>sizeof(a.wifi)/sizeof(a.wifi[0]))
    return false;
  for(unsigned i=0;i<a.wifiCount;++i)
    if(!sameNetworkText(a.wifi[i].ssid,b.wifi[i].ssid)||
       !sameNetworkText(a.wifi[i].pass,b.wifi[i].pass))return false;
  return sameNetworkText(a.hostname,b.hostname)&&
         sameNetworkText(a.apSsid,b.apSsid)&&sameNetworkText(a.apPass,b.apPass);
}
// Tells whether the panel restarts after its settings were saved. A changed
// network always needs it. In setup mode the button "Save & connect" asks
// for it too (`connectAsked`): the restart is what tries the saved networks
// at once, also when nothing in them changed (issue 398). Without a saved
// network there is nothing to connect to.
inline bool saveNeedsRestart(bool networkChanged,bool connectAsked,
                             bool setupMode,uint8_t savedNetworks){
  return networkChanged||(connectAsked&&setupMode&&savedNetworks>0);
}
}
