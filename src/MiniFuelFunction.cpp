// The fuel prices as a function of the panel (MiniFunctions.h): when the
// files are asked, the screen and the part in GET /api/status. The prices
// and the requests are in MiniFuelFeed.cpp.
#include "MiniFuelFunction.h"

#if USP_MINI_FUEL
#include "Clock.h"            // clockSynced()
#include "Gfx.h"
#include "MiniFlashLabel.h"
#include "MiniFuelFeed.h"
#include "MiniFuelStatus.h"   // writeFuelPrices()
#include "MiniScreenKit.h"
#include "MiniSmoothFit.h"
#include "Settings.h"
#include <Arduino_GFX_Library.h>

namespace uspmini {
namespace fuel {
// ---- Requests ---------------------------------------------------------------
void configure(MiniClient& client,const ClockSettings& clock,bool shown) {
  fuelFeed.choose(client,shown?shownFuelList(clock.miniFuelList):0);
}
bool due(uint32_t now) { return fuelFeed.due(now)>=0; }
void fetch(MiniClient& client,uint32_t now) {
  const int file=fuelFeed.due(now);
  if(file>=0)fuelFeed.ask(client,file);
}

// ---- Screen -----------------------------------------------------------------
using namespace screenkit;
namespace {
// ---------------------------------------------------------------------------
// Fuel page, 240 x 240 (prices of filling station chains, MiniFuel.h):
//   y   2..22   title "Пальне" (left) and status dots (right)
//   y  32..48   small clock, as on the voltage page
//   y  56..71   column names: "А-95", "ДП", "Газ"
//   y  76..176  one row per chosen chain (up to four): "WOG 81.90 94.90 59.90",
//               the kopecks in small digits
//   y 184..199  the day of the prices: "ціни на 14.12", or that they are old
// ---------------------------------------------------------------------------
constexpr int kHeadTop=56,kRowTop=76,kRowStep=27;
constexpr int kNameX=6;
// Right edges of the columns, 57 points apart: room for "100.90" too.
constexpr int kRight[kFuelKinds]={120,177,234};

// How old the prices on the screen are; Expired also when there are none.
RatesAge shownAge() {
  const FuelPrices* fuel=fuelFeed.prices();
  return fuel?fuelAge(int64_t(time(nullptr)),fuel->at):RatesAge::Expired;
}
// How old the prices of one chain on the screen are; Expired when none.
RatesAge chainAge(int chain) {
  const FuelPrices* fuel=fuelFeed.prices();
  return fuel?fuelChainAge(*fuel,chain,int64_t(time(nullptr))):RatesAge::Expired;
}
// Column names above the prices.
void heads(Language lang,uint16_t bg) {
  char text[24];
  label(lang,MINI_LABEL_LITERAL("А-95"),MINI_LABEL_LITERAL("А-95"),
      MINI_LABEL_LITERAL("A-95"),text);
  textRightAt(smallFont(),text,kRight[0],kHeadTop,muted(),bg);
  label(lang,MINI_LABEL_LITERAL("ДП"),MINI_LABEL_LITERAL("ДТ"),
      MINI_LABEL_LITERAL("diesel"),text);
  textRightAt(smallFont(),text,kRight[1],kHeadTop,muted(),bg);
  label(lang,MINI_LABEL_LITERAL("Газ"),MINI_LABEL_LITERAL("Газ"),
      MINI_LABEL_LITERAL("LPG"),text);
  textRightAt(smallFont(),text,kRight[2],kHeadTop,muted(),bg);
}
// A price written as on the board of a filling station: large hryvnias and
// small kopecks ("81" and ".90"), or "-" when there is none. Its right
// edge is at `right`; returns its left edge.
int price(uint16_t kopecks,int right,int top,uint16_t color,uint16_t bg) {
  char whole[8]="-",part[8]="";
  if(kopecks) {
    USP_SNPRINTF(whole,sizeof(whole),"%u",unsigned(kopecks/100));
    USP_SNPRINTF(part,sizeof(part),".%02u",unsigned(kopecks%100));
  }
  const int partX=right-smoothWidth(smallFont(),part);
  const int x=partX-smoothWidth(usualFont(),whole);
  smoothText(usualFont(),whole,x,top,kopecks?color:muted(),bg);
  smoothText(smallFont(),part,partX,top+4,color,bg);
  return x;
}
// One row: the chain, then its three prices. A long chain name is cut
// where the first price begins. The row of the average of Ukraine has a
// translated name, in grey: it is not a chain. The name is short so that it
// fits before the prices whole (the full word would be cut).
void row(Language lang,int chain,const uint16_t* prices,int top,uint16_t color,uint16_t bg) {
  int left=240;
  for(int kind=kFuelKinds-1;kind>=0;kind--)
    left=price(prices?prices[kind]:0,kRight[kind],top,color,bg);
  // Always false in a build without the average: the compiler drops it.
  const bool average=USP_MINI_FUEL_AVERAGE&&chain==kFuelAverage;
  char title[24]="";
#if USP_MINI_FUEL_AVERAGE
  if(average)label(lang,MINI_LABEL_LITERAL("Серед."),
      MINI_LABEL_LITERAL("Средн."),MINI_LABEL_LITERAL("Average"),title);
#endif
  char name[24];
  smoothFit(smallFont(),average?title:kFuelChainList[chain].title,name,sizeof(name),left-kNameX-4);
  smoothText(smallFont(),name,kNameX,top+3,average?muted():accent(),bg);
}
}  // namespace

// Changes whenever the fuel rows have to be drawn again: new prices,
// another age class of the file or of one chosen chain, or another choice
// of rows. Bits: 0-6 the choice, 7-20 two bits of age per row, 21-22 the
// age of the newest file, from 23 up the number of the download.
uint32_t drawKey(const ClockSettings& clock) {
  const uint8_t list=shownFuelList(clock.miniFuelList);
  uint32_t rows=0;
  for(int chain=0;chain<kFuelChains;chain++)
    if(list&(1u<<chain))rows|=uint32_t(chainAge(chain))<<(2*chain);
  return (fuelFeed.revision()<<23)|(uint32_t(shownAge())<<21)|(rows<<7)|list;
}
void drawTitle(Language lang,uint16_t bg) {
  char title[24];
  label(lang,MINI_LABEL_LITERAL("Пальне"),
      MINI_LABEL_LITERAL("Топливо"),MINI_LABEL_LITERAL("Fuel"),title);
  screenTitle(title,ink(),bg);
}
// Column names, rows and the bottom line; redrawn when drawKey() changes.
// Each row has the colour of its own age: a chain the collector could not
// read lately is grey beside fresh ones, and a chain older than a week
// shows dashes. The bottom line tells when the file was made.
void drawValues(Language lang,const ClockSettings& clock,uint16_t bg) {
  const RatesAge age=shownAge();
  const FuelPrices* fuel=age==RatesAge::Expired?nullptr:fuelFeed.prices();
  gfxDev()->fillRect(kScreenEdge,kHeadTop,240-2*kScreenEdge,kRateAgeTop-kHeadTop,bg);
  heads(lang,bg);
  int top=kRowTop;
  const uint8_t list=shownFuelList(clock.miniFuelList);
  for(int chain=0;chain<kFuelChains;chain++) {
    if(!(list&(1u<<chain)))continue;
    const RatesAge rowAge=fuel?chainAge(chain):RatesAge::Expired;
    row(lang,chain,rowAge==RatesAge::Expired?nullptr:fuel->price[chain],top,
        rowAge==RatesAge::Fresh?ink():muted(),bg);
    top+=kRowStep;
  }
  // The day and time the prices were collected, by the panel's clock.
  char when[16]="";
  if(fuel)dayAndTime(fuel->at,when);
  pricesAgeLine(lang,fuel,when,age,bg);
}

// ---- GET /api/status --------------------------------------------------------
// "disabled" while the screen is off, "" after a good answer; the time the
// file was made, how many chains it has and their prices.
void writeStatus(smalltv::StatusOut& out) {
  using smalltv::statusout::member;
  const int64_t now=int64_t(time(nullptr));
  smalltv::statusout::memberReason(out,PSTR(",\"miniFuelError\":"),fuelFeed.error());
  member(out,PSTR(",\"miniFuelHttp\":"),fuelFeed.status());
#if USP_MINI_FUEL_AVERAGE
  member(out,PSTR(",\"miniFuelAverage\":"),true);   // the page offers the row
  writeFuelAverageReceipt(out,fuelFeed.averageReceipt(),now,clockSynced());
#endif
  const FuelPrices* prices=fuelFeed.prices();
  if(!prices)return;
  member(out,PSTR(",\"miniFuelTime\":"),prices->at);
  member(out,PSTR(",\"miniFuelChains\":"),unsigned(fuelChainsKnown(*prices,kFuelChainMask)));
  // The prices themselves, for the generator cost on the settings page.
  writeFuelPrices(out,*prices,now);
}
}  // namespace fuel
}  // namespace uspmini
#endif  // USP_MINI_FUEL
