#pragma once
#include <ArduinoJson.h>
#include "MiniFlashText.h"   // USP_KEY(): JSON keys kept in flash
#include "MiniSettingsIntegrity.h"
#include <type_traits>
namespace uspmini {
template<class Text> bool jsonText(Text& dst,JsonVariantConst value){
  if(!value.is<const char*>())return false;
  const auto v=value.as<JsonString>();
  return checkedText(dst,v.c_str(),v.size());
}
template<class Text> bool copyText(Text& dst,const Text& src){
  if(!src.length())return checkedText(dst,"",0);
  return checkedText(dst,src.c_str(),src.length());
}
inline bool optionalText(JsonVariantConst value){
  return value.isUnbound()||value.is<const char*>();
}
// Caller owns the checked transaction. During boot a failed parse instead
// marks configuration integrity unavailable and prohibits network setup.
template<class S> bool applyWifiList(S& s,JsonArrayConst list){
  using Cred=typename std::remove_reference<decltype(s.wifi[0])>::type;
  constexpr unsigned limit=sizeof(s.wifi)/sizeof(s.wifi[0]);
  if(s.wifiCount>limit)return false;
  Cred old[limit];
  // Only accepted rows with an omitted/empty password need the old list.
  // Match the application loop's row validation and accepted-row limit.
  bool retain=false;
  unsigned accepted=0;
  for(JsonVariantConst row:list){
    if(accepted>=limit)break;
    if(!row.is<JsonObjectConst>())return false;
    const auto ssid=row[USP_KEY("ssid")],pass=row[USP_KEY("pass")];
    if(!optionalText(ssid)||!optionalText(pass))return false;
    if(!ssid.as<JsonString>().size())continue;
    ++accepted;
    if(!pass.as<JsonString>().size())retain=true;
  }
  const unsigned count=retain?s.wifiCount:0;
  for(unsigned i=0;i<count;++i){
    if(!copyText(old[i].ssid,s.wifi[i].ssid)||!copyText(old[i].pass,s.wifi[i].pass))return false;
  }
  s.wifiCount=0;
  for(JsonVariantConst row:list){
    if(s.wifiCount>=limit)break;
    if(!row.is<JsonObjectConst>())return false;
    const auto ssid=row[USP_KEY("ssid")],pass=row[USP_KEY("pass")];
    if(!optionalText(ssid)||!optionalText(pass))return false;
    const JsonString name=ssid.as<JsonString>();
    if(!name.size())continue;
    auto& dst=s.wifi[s.wifiCount];
    if(!jsonText(dst.ssid,ssid))return false;
    const JsonString password=pass.as<JsonString>();
    if(password.size()){
      if(!jsonText(dst.pass,pass))return false;
    }else{
      if(!checkedText(dst.pass,"",0))return false;
      for(unsigned i=0;i<count;++i){
        if(sameNetworkText(old[i].ssid,dst.ssid)){
          if(!copyText(dst.pass,old[i].pass))return false;
          break;
        }
      }
    }
    ++s.wifiCount;
  }
  return true;
}
template<class S> bool applyWifiSettings(S& s,JsonObjectConst root){
  if(!root[USP_KEY("wifi")].isUnbound()){
    if(!root[USP_KEY("wifi")].is<JsonArrayConst>())return false;
    return applyWifiList(s,root[USP_KEY("wifi")].as<JsonArrayConst>());
  }
  const auto ssid=root[USP_KEY("staSsid")],pass=root[USP_KEY("staPass")];
  if(!optionalText(ssid)||!optionalText(pass))return false;
  if(!ssid.as<JsonString>().size())return true;
  if(!jsonText(s.wifi[0].ssid,ssid))return false;
  if(pass.as<JsonString>().size()&&!jsonText(s.wifi[0].pass,pass))return false;
  if(!s.wifiCount)s.wifiCount=1;
  return true;
}
}
