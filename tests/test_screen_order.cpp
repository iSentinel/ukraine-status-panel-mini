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

// Every order of the ten older screens, with the world clock screen (11)
// put in each of the eleven places in turn and the home server screen (15)
// in each of the twelve places in turn: all twelve-screen orders would be
// too many to try (479001600).
static void roundTrips() {
  unsigned ids[]={0,1,3,4,5,6,7,8,9,10};
  unsigned count=0;
  do {
    unsigned full[12];
    const unsigned place=count%11,widgets=(count/11)%12;
    for(unsigned i=0,j=0;i<11;++i)full[i]=i==place?11:ids[j++];
    for(unsigned i=11;i>widgets;--i)full[i]=full[i-1];
    full[widgets]=15;
    ScreenOrder packed=0,restored=0;
    for(unsigned i=0;i<12;++i)packed|=ScreenOrder(full[i])<<(4*i);
    JsonDocument doc;
    writeScreenOrder(doc.to<JsonArray>(),packed);
    assert(readScreenOrder(doc.as<JsonVariantConst>(),restored)&&restored==packed);
    for(unsigned i=0;i<12;++i){
      assert(pageBit(screenAt(kPageMask|kAlertPageMask,i,restored))==(1u<<full[i]));
    }
    ++count;
  } while(std::next_permutation(ids,ids+10));
  assert(count==3628800);
}

static void invalidOrders() {
  for(const char* bad:{"null","{}","0","[]","[0,1,3,5,6,7,4]","[0,1,3,5,6,7,4,8,8]",
      "[0,1,3,5,6,7,4,4]","[0,1,3,5,6,7,4,2]","[0,1,3,5,6,7,4,-1]",
      "[0,1,3,5,6,7,4,255]","[0,1,3,5,6,7,4,true]","[0,1,3,5,6,7,4,8.5]",
      "[0,1,3,5,6,7,4,\"8\"]","[0,1,3,5,6,7,4,9]",
      "[0,1,3,5,6,7,4,8,2]","[0,1,3,5,6,7,4,8,9,9]",
      "[0,1,3,5,6,7,4,10]",
      "[0,1,10,3,5,6,7,4,8,9,10]","[0,1,10,3,5,6,7,4,8,2]",
      "[0,11,1,10,3,5,6,7,4,8,9,11]",
      "[0,11,1,10,3,5,6,7,4,8,12]",
      "[0,11,1,10,3,5,6,7,4,8,9,12]","[0,1,3,5,6,7,4,15]",
      "[0,11,1,10,3,5,6,7,4,8,9,15,15]","[0,11,1,10,3,5,6,7,4,8,9,14]","[0,11,1,10,3,5,6,7,4,8,9,16]",
      "[0,11,1,10,3,5,6,7,4,9,15]","[0,11,1,10,15,5,6,7,4,8,9]"}){
    JsonDocument doc;
    assert(!deserializeJson(doc,bad));
    ScreenOrder retained=kDefaultScreenOrder;
    assert(!readScreenOrder(doc.as<JsonVariantConst>(),retained)&&retained==kDefaultScreenOrder);
  }
}

int main() {
  roundTrips();
  invalidOrders();
  assert(decode("[0,11,1,10,3,5,6,7,4,8,9,15]")==kDefaultScreenOrder);
  // A list saved before the home server screen existed: that screen goes
  // to the end.
  assert(decode("[0,11,1,10,3,5,6,7,4,8,9]")==kDefaultScreenOrder);
  assert(decode("[9,8,7,4,6,5,3,10,1,11,0]")==decode("[9,8,7,4,6,5,3,10,1,11,0,15]"));
  assert(decode("[15,9,8,7,4,6,5,3,10,1,11,0]")!=decode("[9,8,7,4,6,5,3,10,1,11,0]"));
  // A list with only some of the added screens (a test build of another
  // branch): the missing ones are put in by the table, the rest keeps its
  // order. Which ones are missing does not depend on the length.
  assert(decode("[0,1,3,5,6,7,4,8,10]")==decode("[0,11,1,3,5,6,7,4,8,10,9,15]"));
  assert(decode("[0,11,1,3,5,6,7,4,8,9]")==decode("[0,11,1,10,3,5,6,7,4,8,9,15]"));
  assert(decode("[15,0,1,3,5,6,7,4,8,9]")==decode("[15,0,11,1,10,3,5,6,7,4,8,9]"));
  assert(decode("[0,11,1,10,3,5,6,7,4,8,15]")==decode("[0,11,1,10,3,5,6,7,4,8,15,9]"));
  assert(decode("[8,7,4,6,5,3,1,0,15]")==decode("[8,7,4,6,5,3,1,10,0,11,15,9]"));
  // A list saved before the world clock screen existed: that screen goes
  // right after the clock screen.
  assert(decode("[0,1,10,3,5,6,7,4,8,9]")==kDefaultScreenOrder);
  assert(decode("[9,8,7,4,6,5,3,10,1,0]")==decode("[9,8,7,4,6,5,3,10,1,0,11]"));
  assert(decode("[0,9,8,7,4,6,5,3,10,1]")==decode("[0,11,9,8,7,4,6,5,3,10,1]"));
  // A list saved before the second weather screen existed: that screen
  // goes right after the weather screen.
  assert(decode("[0,1,3,5,6,7,4,8,9]")==kDefaultScreenOrder);
  assert(decode("[9,8,7,4,6,5,3,1,0]")==decode("[9,8,7,4,6,5,3,1,10,0,11]"));
  // A list saved before the fuel screen existed: the fuel screen goes last.
  assert(decode("[0,1,3,5,6,7,4,8]")==kDefaultScreenOrder);
  assert(decode("[8,7,4,6,5,3,1,0]")==decode("[8,7,4,6,5,3,1,10,0,11,9]"));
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
  assert(screenAt(kPageMask,9)==Page::Fuel&&screenAt(kPageMask,0,decode("[9,8,7,4,6,5,3,1,0]"))==Page::Fuel);
  // The second weather screen follows the first one in a new panel.
  assert(screenAt(kTimePageMask|kWeatherPageMask|kWeather2PageMask,2)==Page::Weather2);
  assert(weatherPage(Page::Weather)&&weatherPage(Page::Weather2)&&!weatherPage(Page::Time));
  Page named=Page::Time;
  assert(pageByName("weather2",named)&&named==Page::Weather2);
  // The world clock screen follows the clock screen in a new panel.
  assert(screenAt(kTimePageMask|kWorldPageMask|kWeatherPageMask,1)==Page::World);
  assert(pageByName("world",named)&&named==Page::World&&pageBit(Page::World)==kWorldPageMask);
  // The home server screen is the last one in a new panel.
  assert(screenAt(kTimePageMask|kWidgetsPageMask,1)==Page::Widgets);
  assert(pageByName("widgets",named)&&named==Page::Widgets&&pageBit(Page::Widgets)==kWidgetsPageMask);
  assert(screenId(kDefaultScreenOrder,kOrderSize-1)==15);
  printf("PASS: 3628800 order permutations (world clock and home server screen in every place), invalid input, live changes, touch and alert priority\n");
}
