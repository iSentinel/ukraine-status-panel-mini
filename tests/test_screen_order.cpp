#include <algorithm>
#include <cassert>
#include <cstdio>
#include "MiniScreenOrder.h"
using namespace uspmini;

static ScreenOrder decode(const char* text) {
  JsonDocument doc;
  assert(!deserializeJson(doc,text));
  ScreenOrder order=0;
  assert(readScreenOrder(doc.as<JsonVariantConst>(),order));
  return order;
}

static void roundTrips() {
  unsigned ids[]={0,1,3,4,5,6,7,8,9,10};
  unsigned count=0;
  do {
    ScreenOrder packed=0,restored=0;
    for(unsigned i=0;i<10;++i)packed|=ScreenOrder(ids[i])<<(4*i);
    JsonDocument doc;
    writeScreenOrder(doc.to<JsonArray>(),packed);
    assert(readScreenOrder(doc.as<JsonVariantConst>(),restored)&&restored==packed);
    for(unsigned i=0;i<10;++i){
      assert(pageBit(screenAt(kPageMask|kAlertPageMask,i,restored))==(1u<<ids[i]));
    }
    ++count;
  } while(std::next_permutation(ids,ids+10));
  assert(count==3628800);
}

static void invalidOrders() {
  for(const char* bad:{"null","{}","0","[]","[0,1,3,5,6,7,4]","[0,1,3,5,6,7,4,8,8]",
      "[0,1,3,5,6,7,4,4]","[0,1,3,5,6,7,4,2]","[0,1,3,5,6,7,4,-1]",
      "[0,1,3,5,6,7,4,255]","[0,1,3,5,6,7,4,true]","[0,1,3,5,6,7,4,8.5]",
      "[0,1,3,5,6,7,4,\"8\"]","[0,1,3,5,6,7,4,9]","[0,1,3,5,6,7,4,8,10]",
      "[0,1,3,5,6,7,4,8,2]","[0,1,3,5,6,7,4,8,9,9]",
      "[0,1,3,5,6,7,4,10]","[0,1,3,5,6,7,4,8,11]","[0,1,3,5,6,7,4,8,9,11]",
      "[0,1,10,3,5,6,7,4,8,9,10]","[0,1,10,3,5,6,7,4,8,2]"}){
    JsonDocument doc;
    assert(!deserializeJson(doc,bad));
    ScreenOrder retained=kDefaultScreenOrder;
    assert(!readScreenOrder(doc.as<JsonVariantConst>(),retained)&&retained==kDefaultScreenOrder);
  }
}

int main() {
  roundTrips();
  invalidOrders();
  assert(decode("[0,1,10,3,5,6,7,4,8,9]")==kDefaultScreenOrder);
  // A list saved before the second weather screen existed: that screen
  // goes right after the weather screen.
  assert(decode("[0,1,3,5,6,7,4,8,9]")==kDefaultScreenOrder);
  assert(decode("[9,8,7,4,6,5,3,1,0]")==decode("[9,8,7,4,6,5,3,1,10,0]"));
  // A list saved before the fuel screen existed: the fuel screen goes last.
  assert(decode("[0,1,3,5,6,7,4,8]")==kDefaultScreenOrder);
  assert(decode("[8,7,4,6,5,3,1,0]")==decode("[8,7,4,6,5,3,1,10,0,9]"));
  assert(decode("[9,8,7,4,6,5,3,1,0]")!=decode("[8,7,4,6,5,3,1,0,9]"));
  const ScreenOrder custom=decode("[8,7,4,6,5,3,1,0]");
  Rotation r;
  const unsigned active=kPageMask|kAlertPageMask;
  const auto none=ScreenAction::None;
  assert(r.update(0,active,5,false)==Page::Time);
  assert(r.update(100,active,5,false,none,custom)==Page::Svitlobot);
  assert(r.update(5100,active,5,false,none,custom)==Page::Alert);
  assert(r.update(5200,kPageMask,5,false,none,custom)==Page::Voltage);
  assert(r.update(5300,active,5,false,none,custom)==Page::Voltage);
  assert(r.update(5400,kPageMask,5,false,none,custom)==Page::Voltage);
  assert(r.update(5500,kPageMask,5,false,ScreenAction::Next,custom)==Page::Crypto);
  assert(r.update(5600,kPageMask,5,false,ScreenAction::First,custom)==Page::Svitlobot);
  assert(r.update(5700,kPageMask,5,true,none,custom)==Page::Alert);
  assert(r.update(5800,kPageMask,5,false,none,custom)==Page::Svitlobot);
  assert(r.update(5900,0,5,false,none,custom)==Page::Time);
  assert(r.update(6000,123,5,false,none,custom)==Page::Voltage);
  assert(r.update(6100,123,5,false)==Page::Time);
  assert(screenAt(123,5)==Page::Voltage);
  assert(screenAt(kPageMask,8)==Page::Fuel&&screenAt(kPageMask,0,decode("[9,8,7,4,6,5,3,1,0]"))==Page::Fuel);
  // The second weather screen follows the first one in a new panel.
  assert(screenAt(kTimePageMask|kWeatherPageMask|kWeather2PageMask,2)==Page::Weather2);
  assert(weatherPage(Page::Weather)&&weatherPage(Page::Weather2)&&!weatherPage(Page::Time));
  Page named=Page::Time;
  assert(pageByName("weather2",named)&&named==Page::Weather2);
  printf("PASS: 3628800 order permutations, invalid input, live changes, touch and alert priority\n");
}
