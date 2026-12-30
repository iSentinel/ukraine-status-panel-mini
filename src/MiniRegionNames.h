#pragma once
// The names of the regions for the enlarged region of the alert map screen,
// in the three languages of the panel. The Ukrainian names are those of the
// alert list (MiniRegionalEvidence.h).
#include <stddef.h>
#include <stdint.h>
#include "MiniAlertMap.h"
#include "MiniCities.h"   // Language
#include "MiniFlashLabel.h"
#include "MiniFlashText.h"
#include "MiniRegionalEvidence.h"

namespace uspmini {
// In the order of mapArea(), each name ends with a zero byte.
constexpr char kRegionNamesRu[] USP_FLASH=
    "Хмельницкая\0Винницкая\0Ровенская\0Волынская\0Днепропетровская\0"
    "Житомирская\0Закарпатская\0Запорожская\0Ивано-Франковская\0Киевская\0"
    "Кировоградская\0Луганская\0Николаевская\0Одесская\0Полтавская\0Сумская\0"
    "Тернопольская\0Харьковская\0Херсонская\0Черкасская\0Черниговская\0"
    "Черновицкая\0Львовская\0Донецкая\0АР Крым и Севастополь\0Киев";
constexpr char kRegionNamesEn[] USP_FLASH=
    "Khmelnytskyi\0Vinnytsia\0Rivne\0Volyn\0Dnipropetrovsk\0Zhytomyr\0"
    "Zakarpattia\0Zaporizhzhia\0Ivano-Frankivsk\0Kyiv\0Kirovohrad\0Luhansk\0"
    "Mykolaiv\0Odesa\0Poltava\0Sumy\0Ternopil\0Kharkiv\0Kherson\0Cherkasy\0"
    "Chernihiv\0Chernivtsi\0Lviv\0Donetsk\0Crimea and Sevastopol\0Kyiv city";

/**
 * Name of a region for the screen, for example "Харківська область" or
 * "Kharkiv region". The city of Kyiv is told from the Kyiv region.
 *
 * @param out gets the name; 64 bytes are enough for all of them
 */
inline void oblastName(uint16_t region,Language lang,char* out,size_t size) {
  const uint8_t area=mapArea(region);
  out[0]=0;
  if(!area)return;
  if(lang==Language::Uk) {
    regionName(region,out,size);
    return;
  }
  const char* names=lang==Language::Ru?kRegionNamesRu:kRegionNamesEn;
  for(uint8_t skip=area-1;skip;++names)if(!USP_TEXT_BYTE(names,0))--skip;
  size_t at=0;
  auto add=[&](const char* text) {   // `text` is in flash
    while(at+1<size&&USP_TEXT_BYTE(text,0))out[at++]=char(USP_TEXT_BYTE(text++,0));
    out[at]=0;
  };
  add(names);
  if(area<25)add(lang==Language::Ru?MINI_LABEL_LITERAL(" область"):MINI_LABEL_LITERAL(" region"));
}
}  // namespace uspmini
