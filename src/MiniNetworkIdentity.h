#pragma once
#include <stddef.h>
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
}
