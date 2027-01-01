#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>
#include "MiniScreenOrder.h"
using namespace uspmini;

static ScreenOrder decode(const char* text) {
  JsonDocument doc;
  assert(!deserializeJson(doc,text));
  ScreenOrder order=kDefaultScreenOrder;
  assert(readScreenOrder(doc.as<JsonVariantConst>(),order));
  return order;
}

/** Put `id` at place `at` of `list` (holding `count` entries). */
static void insertAt(unsigned* list,unsigned count,unsigned at,unsigned id) {
  for(unsigned i=count;i>at;--i)list[i]=list[i-1];
  list[at]=id;
}

// Every order of the ten older screens, with the world clock screen (11),
// the diagnostics screen (13), the sports screen (12), the home server
// screen (15) and the alert map (14) put in other places in turn: all
// orders of sixteen screens would be too many to try.
static void roundTrips() {
  unsigned ids[]={0,1,3,4,5,6,7,8,9,10};
  unsigned count=0;
  do {
    unsigned full[16];
    std::copy(ids,ids+10,full);
    insertAt(full,10,count%11,11);         // world clocks: one of 11 places
    insertAt(full,11,count/11%12,13);      // diagnostics: one of 12 places
    insertAt(full,12,count/132%13,12);     // sports: one of 13 places
    insertAt(full,13,count/1716%14,15);    // home server: one of 14 places
    insertAt(full,14,count%15,2);
    insertAt(full,15,count/15%16,14);      // alert map: one of 16 places
    ScreenOrder packed=kDefaultScreenOrder,restored=kDefaultScreenOrder;
    for(unsigned i=0;i<16;++i)packed.ids[i]=uint8_t(full[i]);
    JsonDocument doc;
    writeScreenOrder(doc.to<JsonArray>(),packed);
    assert(readScreenOrder(doc.as<JsonVariantConst>(),restored)&&restored==packed);
    for(unsigned i=0,j=0;i<16;++i){
      if(full[i]==2)continue;
      assert(pageBit(screenAt(kPageMask|kAlertPageMask,j++,restored))==(1u<<full[i]));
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
      "[0,1,3,5,6,7,4,8,9,9]",
      "[0,1,3,5,6,7,4,10]","[0,1,10,3,5,6,7,4,8,9,10]",
      "[0,11,1,10,3,5,6,7,4,8,9,11]",
      "[0,11,1,10,3,5,6,7,4,8,9,12,12]","[0,11,1,10,3,5,6,7,4,8,9,13,13]",
      "[0,11,1,10,3,5,6,7,4,8,9,16]","[0,11,1,10,3,5,6,7,4,8,9,13,14,14]",
      "[0,11,1,10,3,5,6,7,4,8,9,13,12,12]","[0,11,1,10,3,5,6,7,4,9,13]",
      "[0,11,1,10,13,5,6,7,4,8,9]","[0,1,3,5,6,7,4,15]",
      "[0,11,1,10,3,5,6,7,4,8,9,13,12,15,15]","[0,11,1,10,3,5,6,7,4,9,14]",
      "[0,11,1,10,3,5,6,7,4,9,15]","[0,11,1,10,15,5,6,7,4,8,9]"}){
    JsonDocument doc;
    assert(!deserializeJson(doc,bad));
    ScreenOrder retained=kDefaultScreenOrder;
    assert(!readScreenOrder(doc.as<JsonVariantConst>(),retained)&&retained==kDefaultScreenOrder);
  }
}

/** The list `text` as the panel writes it again; "" when it is refused. */
static std::string again(const char* text) {
  ScreenList list;
  return readScreenList(text,list)?std::string(writeScreenList(list.order,list.on,list.seconds).c_str()):"";
}

// "miniScreenList": the names of the screens, off ("-") and own seconds.
static void namedLists() {
  const char* const full="weather,time:20,-world,-weather2:300,power,-currency,-crypto,alert:5,-voltage,"
                         "-svitlobot,-own2,-fuel,-diag,-sports,-widgets,aida64,-map,own1:15";
  assert(again(full)==full);
  ScreenList list;
  assert(readScreenList(full,list));
  assert(list.on==(kTimePageMask|kWeatherPageMask|kPowerPageMask|kOwn1PageMask));
  assert(list.seconds[0]==20&&list.seconds[10]==300&&list.seconds[7]==5&&list.seconds[16]==15&&!list.seconds[1]);
  assert(list.order.ids[0]==1&&list.order.ids[10]==17&&list.order.ids[17]==16);
  // Screens left out are off. The world clock and the second weather go
  // beside their screens, the others to the end.
  assert(again("weather,time")=="weather,-weather2,time,-world,-power,-currency,-crypto,alert,-voltage,"
                                "-svitlobot,-fuel,-diag,-sports,-widgets,aida64,-map,-own1,-own2");
  // A screen of newer firmware is left out, the rest is kept.
  assert(again("time,radio:30,weather")==again("time,weather")&&again("time,-radio").size());
  // With nothing switched on the clock is kept.
  assert(readScreenList("-time,-weather",list)&&list.on==kTimePageMask);
  assert(!readScreenList(nullptr,list));
  for(const char* bad:{"",",","time,","time,,weather",",time","time,time","time,-time","--time","-","radio",
                       "time:","time:4","time:301","time:0","time:20s","time:0020","time:20:30","time 20",
                       "Time","time, weather","time:-5"})
    assert(again(bad).empty());
  // The longest text has room in the memory taken for it.
  for(uint16_t& one:list.seconds)one=300;
  const String longest=writeScreenList(kDefaultScreenOrder,0,list.seconds);
  assert(longest.length()<=kScreenIds*16);
  // Every screen has a name of its own, also one this build leaves out.
  for(uint8_t a:kDefaultScreenOrder.ids)
    assert(screenByName(pageName(a==7?Page::Alert:Page(a)),strlen(pageName(a==7?Page::Alert:Page(a))))==a);
}

int main() {
  namedLists();
  roundTrips();
  invalidOrders();
  assert(decode("[0,11,1,10,3,5,6,7,4,8,9,13,12,15]")==kDefaultScreenOrder);
  // A list saved before the sports and home server screens existed: they
  // go last, in this order.
  assert(decode("[0,11,1,10,3,5,6,7,4,8,9,13]")==kDefaultScreenOrder);
  assert(decode("[9,8,7,4,6,5,3,10,1,0,11,13]")==decode("[9,8,7,4,6,5,3,10,1,0,11,13,12,15]"));
  // A list of a test build with the sports screen but without the
  // diagnostics screen: the diagnostics screen goes last, then the home
  // server screen.
  assert(decode("[0,11,1,10,3,5,6,7,4,8,9,12]")==decode("[0,11,1,10,3,5,6,7,4,8,9,12,13,15]"));
  assert(decode("[0,11,1,10,3,5,6,7,4,8,9,12]")!=kDefaultScreenOrder);
  // A list saved before the diagnostics, sports and home server screens
  // existed: they go last, in this order, the rest keeps its order.
  assert(decode("[0,11,1,10,3,5,6,7,4,8,9]")==kDefaultScreenOrder);
  assert(decode("[9,8,7,4,6,5,3,10,1,0,11]")==decode("[9,8,7,4,6,5,3,10,1,0,11,13,12,15]"));
  assert(decode("[13,9,8,7,4,6,5,3,10,1,0,11]")!=decode("[9,8,7,4,6,5,3,10,1,0,11]"));
  assert(decode("[15,9,8,7,4,6,5,3,10,1,0,11]")!=decode("[9,8,7,4,6,5,3,10,1,0,11]"));
  // A list saved before the world clock screen existed: that screen goes
  // right after the clock screen.
  assert(decode("[0,1,10,3,5,6,7,4,8,9]")==kDefaultScreenOrder);
  assert(decode("[9,8,7,4,6,5,3,10,1,0]")==decode("[9,8,7,4,6,5,3,10,1,0,11]"));
  assert(decode("[0,9,8,7,4,6,5,3,10,1]")==decode("[0,11,9,8,7,4,6,5,3,10,1]"));
  // A list saved before the second weather screen existed: that screen
  // goes right after the weather screen.
  assert(decode("[0,1,3,5,6,7,4,8,9]")==kDefaultScreenOrder);
  assert(decode("[9,8,7,4,6,5,3,1,0]")==decode("[9,8,7,4,6,5,3,1,10,0,11]"));
  // A list with only some of the added screens (a test build of another
  // branch): the missing ones are put in by the table, the rest keeps its
  // order. Which ones are missing does not depend on the length.
  assert(decode("[0,1,3,5,6,7,4,8,10]")==decode("[0,11,1,3,5,6,7,4,8,10,9,13,12,15]"));
  assert(decode("[0,11,1,3,5,6,7,4,8,9]")==decode("[0,11,1,10,3,5,6,7,4,8,9,13,12,15]"));
  assert(decode("[13,0,1,3,5,6,7,4,8,9]")==decode("[13,0,11,1,10,3,5,6,7,4,8,9,12,15]"));
  assert(decode("[15,0,1,3,5,6,7,4,8,9]")==decode("[15,0,11,1,10,3,5,6,7,4,8,9,13,12]"));
  assert(decode("[0,11,1,10,3,5,6,7,4,8,13]")==decode("[0,11,1,10,3,5,6,7,4,8,13,9,12,15]"));
  assert(decode("[0,11,1,10,3,5,6,7,4,8,15]")==decode("[0,11,1,10,3,5,6,7,4,8,15,9,13,12]"));
  assert(decode("[8,7,4,6,5,3,1,0,13]")==decode("[8,7,4,6,5,3,1,10,0,11,13,9,12,15]"));
  assert(decode("[8,7,4,6,5,3,1,0,15]")==decode("[8,7,4,6,5,3,1,10,0,11,15,9,13,12]"));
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
  // The diagnostics screen joins the rotation like any other screen.
  assert(r.update(5950,kTimePageMask|kDiagPageMask,5,false,none,custom)==Page::Time);
  assert(r.update(11000,kTimePageMask|kDiagPageMask,5,false,none,custom)==Page::Diag);
  assert(r.update(16000,kTimePageMask|kDiagPageMask,5,false,none,custom)==Page::Time);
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
  // The diagnostics screen is in a new panel before the home server
  // screen, which is last; each has its own name.
  assert(screenAt(kTimePageMask|kDiagPageMask,1)==Page::Diag);
  assert(pageByName("diag",named)&&named==Page::Diag&&pageBit(Page::Diag)==kDiagPageMask);
  // A build with the sports screen shows a saved sports bit as it is.
  assert(visibleScreens(kSportsPageMask|kTimePageMask)==(kSportsPageMask|kTimePageMask));
  // In a new panel the sports screen comes after the diagnostics screen,
  // and the home server screen is last; each has its own name.
  assert(screenAt(kPageMask,11)==Page::Sports);
  assert(screenAt(kTimePageMask|kSportsPageMask,1)==Page::Sports);
  assert(pageByName("sports",named)&&named==Page::Sports&&pageBit(Page::Sports)==kSportsPageMask);
  assert(screenAt(kTimePageMask|kWidgetsPageMask,1)==Page::Widgets);
  assert(pageByName("widgets",named)&&named==Page::Widgets&&pageBit(Page::Widgets)==kWidgetsPageMask);
  // The alert map is the last one in a new panel, after the PC screen. A
  // list saved before it existed gets it at the end; its own place is kept.
  assert(kNumberedIds==16&&kDefaultScreenOrder.ids[14]==2&&kDefaultScreenOrder.ids[15]==14);
  assert(decode("[0,11,1,10,3,5,6,7,4,8,9,13,12,15,2]")==kDefaultScreenOrder);
  assert(decode("[14,0,11,1,10,3,5,6,7,4,8,9,13,12,15,2]")!=kDefaultScreenOrder);
  assert(decode("[14,0,11,1,10,3,5,6,7,4,8,9,13,12,15]").ids[0]==14);
  assert(screenCount(kPageMask)==16);
  printf("PASS: 3628800 order permutations (world clock, diagnostics, sports, home server and alert map screen in other places), invalid input, live changes, touch and alert priority\n");
}
