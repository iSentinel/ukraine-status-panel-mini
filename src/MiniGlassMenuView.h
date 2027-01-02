#pragma once
// Fills the windows of the square glass (MiniCurtain.h, the battery window
// of MiniSquare.h) with data and words, and does what the finger asks for
// (MiniGlassMenu.h). Included by MiniMode.cpp only, after MiniRoundView.h.
#include "MiniCurtain.h"

uint8_t appBrightnessPct();            // main.cpp
void appSetBrightnessPct(uint8_t pct);

namespace {
uspmini::RoundLook s_menuLook;
int s_curtainHeight=0;   // points of the curtain that can be seen
uspmini::SquareCurtain s_curtain;
uspmini::SquareScreens s_screens;
uspmini::SquareBatteryPage s_batteryPage;

constexpr uint8_t kCurtainTimerMinutes=10;

const char* menuPageName(Language lang,Page page) {
  switch(page) {
    case Page::Time:return pick(lang,"Годинник","Часы","Clock");
    case Page::Weather:return pick(lang,"Погода","Погода","Weather");
    case Page::Weather2:return pick(lang,"Погода 2","Погода 2","Weather 2");
    case Page::Power:return pick(lang,"Світло","Свет","Power");
    case Page::Voltage:return pick(lang,"Напруга","Напряжение","Voltage");
    case Page::Currency:return pick(lang,"Курси","Курсы","Rates");
    case Page::Crypto:return pick(lang,"Крипто","Крипто","Crypto");
    case Page::Fuel:return pick(lang,"Пальне","Топливо","Fuel");
    case Page::World:return pick(lang,"Міста","Города","Cities");
    case Page::Sports:return pick(lang,"Спорт","Спорт","Sports");
    case Page::Diag:return pick(lang,"Про панель","О панели","Panel");
    case Page::AlertMap:return pick(lang,"Карта","Карта","Map");
    case Page::Widgets:return pick(lang,"Дім","Дом","Home");
    case Page::Own1:return pick(lang,"Мій 1","Мой 1","Mine 1");
    case Page::Own2:return pick(lang,"Мій 2","Мой 2","Mine 2");
    case Page::Svitlobot:return "SvitloBot";
    default:return pick(lang,"ПК","ПК","PC");
  }
}

/** The text of a part of a window; a longer one is cut. */
template <size_t N>
void menuText(char (&out)[N],const char* text) { strlcpy(out,text,N); }

/** Screens in the order of the rotation. @return how many */
uint8_t menuPages(const ClockSettings& c,uspmini::ScreenMask screens,Page (&out)[uspmini::kScreenIds]) {
  using namespace uspmini;
  uint8_t count=0;
  for(uint8_t place=0;place<kScreenIds;++place) {
    const Page page=orderedPage(c.miniScreenOrder,place);
    if(page!=Page::Alert&&(screens&pageBit(page)))out[count++]=page;
  }
  return count;
}

/** "Дані свіжі", or the first service whose data are old. */
void menuDataRow(const MiniMode::View& v,uspmini::SquareCurtain::Row& row) {
  using namespace uspmini;
  const Dot dots[]={v.alert==Alert::Unknown||v.alert==Alert::StaleActive?Dot::Old:Dot::Good,
                    statusDot(v.dots,2),statusDot(v.dots,3),statusDot(v.dots,4)};
  const char* names[]={pick(v.lang,"тривоги","тревоги","alerts"),pick(v.lang,"погода","погода","weather"),
                       pick(v.lang,"світло","свет","power"),"Shelly"};
  row.color=roundGreen();
  menuText(row.name,pick(v.lang,"Дані свіжі","Данные свежие","Data is fresh"));
  menuText(row.state,"");
  for(int i=v.clock->miniAlertsOn?0:1;i<4;++i) {
    if(dots[i]!=Dot::Old&&dots[i]!=Dot::Bad)continue;
    row.color=dotColor(dots[i]);
    menuText(row.name,pick(v.lang,"Дані старі","Данные старые","Data is old"));
    menuText(row.state,names[i]);
    return;
  }
}

/** "заряджається", "живлення від USB" or "без живлення 00:41". */
template <size_t N>
void batteryStateText(Language lang,const uspmini::BatteryRun& run,char (&out)[N]) {
  const uspmini::BatteryState now=uspmini::amoledBattery();
  if(now.charging)return menuText(out,pick(lang,"заряджається","заряжается","charging"));
  if(now.external)return menuText(out,pick(lang,"живлення від USB","питание от USB","USB power"));
  char time[6]="";
  const uint32_t minutes=run.minutes();
  uspmini::writePowerTime(time,unsigned(minutes>5999?5999:minutes));
  snprintf(out,N,"%s %s",pick(lang,"без живлення","без питания","no power"),time);
}

void fillCurtainTiles(const MiniMode::View& v,bool held,const uspmini::TimerView& timer) {
  uspmini::SquareCurtain& s=s_curtain;
  const char* on=pick(v.lang,"увімкнено","включён","on");
  const char* off=pick(v.lang,"вимкнено","выключен","off");
  menuText(s.tiles[0].name,pick(v.lang,"Ніч","Ночь","Night"));
  s.tiles[0].on=clockNightActive();
  menuText(s.tiles[0].state,s.tiles[0].on?on:off);
  menuText(s.tiles[1].name,pick(v.lang,"Екрани","Экраны","Screens"));
  s.tiles[1].on=held;
  menuText(s.tiles[1].state,held?pick(v.lang,"стоять","стоят","on hold"):pick(v.lang,"гортаються","листаются","in turn"));
  menuText(s.tiles[2].name,pick(v.lang,"Таймер","Таймер","Timer"));
  s.tiles[2].on=timer.phase!=uspmini::TimerPhase::Off;
  if(s.tiles[2].on) {
    char left[8];
    uspmini::timerText(left,timer.left);
    menuText(s.tiles[2].state,left);
  } else snprintf(s.tiles[2].state,sizeof(s.tiles[2].state),pick(v.lang,"%u хв","%u мин","%u min"),
                  unsigned(kCurtainTimerMinutes));
}

void fillCurtain(const MiniMode::View& v,const uspmini::BatteryRun& run) {
  uspmini::SquareCurtain& s=s_curtain;
  s={};
  squareTime(v,s.time);
  if(v.valid)dayAndDate(v.lang,v.now,v.clock->miniDateFormat,true,s.date);
  s.battery=squareBatteryLook();
  s.light=appBrightnessPct();
  const bool wifi=netConnected();
  menuText(s.rows[0].name,wifi?netSSID().c_str():pick(v.lang,"Немає Wi-Fi","Нет Wi-Fi","No Wi-Fi"));
  menuText(s.rows[0].state,wifi?netIP().c_str():"");
  s.rows[0].color=wifi?roundGreen():C_RED;
  menuDataRow(v,s.rows[1]);
  snprintf(s.rows[2].name,sizeof(s.rows[2].name),"%s %u%%",pick(v.lang,"Батарея","Батарея","Battery"),
           unsigned(s.battery.percent));
  batteryStateText(v.lang,run,s.rows[2].state);
}

void fillScreens(const MiniMode::View& v,const Page* pages,uint8_t count,uint8_t part) {
  using namespace uspmini;
  SquareScreens& s=s_screens;
  s={};
  menuText(s.title,pick(v.lang,"Екрани","Экраны","Screens"));
  s.shown=v.page;
  if(count>kScreenTiles)snprintf(s.part,sizeof(s.part),"%u/%u",unsigned(part+1),unsigned((count+kScreenTiles-1)/kScreenTiles));
  for(int i=part*kScreenTiles;i<count&&s.count<kScreenTiles;++i) {
    auto& tile=s.tiles[s.count++];
    tile.page=pages[i];
    menuText(tile.name,menuPageName(v.lang,pages[i]));
  }
}

/** Time left on the battery: "~2 год", or a dash while it is not known. */
template <size_t N>
void batteryLeftText(Language lang,int32_t minutes,char (&out)[N]) {
  if(minutes<0)return menuText(out,"--");
  if(minutes<60)snprintf(out,N,pick(lang,"~%d хв","~%d мин","~%d min"),int(minutes));
  else snprintf(out,N,pick(lang,"~%d год","~%d ч","~%d h"),int((minutes+30)/60));
}

void fillBattery(const MiniMode::View& v,const uspmini::BatteryDay& day,const uspmini::BatteryRun& run) {
  uspmini::SquareBatteryPage& s=s_batteryPage;
  s={};
  s.battery=squareBatteryLook();
  s.day=&day;
  menuText(s.title,pick(v.lang,"Батарея","Батарея","Battery"));
  squareTime(v,s.time);
  batteryStateText(v.lang,run,s.state);
  batteryLeftText(v.lang,run.minutesLeft(),s.facts[0].value);
  menuText(s.facts[0].label,pick(v.lang,"залишилось","осталось","left"));
  const unsigned volts=uspmini::amoledBattery().millivolts;
  snprintf(s.facts[1].value,sizeof(s.facts[1].value),"%u%c%02u %s",volts/1000,v.lang==Language::En?'.':',',
           volts%1000/10,pick(v.lang,"В","В","V"));
  menuText(s.facts[1].label,pick(v.lang,"напруга","напряжение","voltage"));
  menuText(s.chart,pick(v.lang,"Заряд за добу","Заряд за сутки","Charge in 24 hours"));
  menuText(s.from,pick(v.lang,"24 год тому","24 ч назад","24 h ago"));
  menuText(s.now,pick(v.lang,"зараз","сейчас","now"));
}

void curtainWindow(FrameCanvas& c) { uspmini::drawSquareCurtain(c,s_menuLook,s_curtain,s_curtainHeight); }
void screensWindow(FrameCanvas& c) { uspmini::drawSquareScreens(c,s_menuLook,s_screens); }
void batteryWindow(FrameCanvas& c) { uspmini::drawSquareBattery(c,s_menuLook,s_batteryPage); }

/** True when the line at the bottom is the usual "no alert". */
bool quietAlert(const MiniMode::View& v) { return v.alert==Alert::Clear&&!v.allClear&&!v.test; }
} // namespace

/** Tell the timers of the light what is new on the glass. */
void MiniMode::noteGlass(const View& v,bool touched) {
  const uint32_t now=millis();
  if(touched)alertLight_.brighten(now);
  idle_.update(now,touched||notice_||v.page!=lastPage_);
  quietLine_.update(now,touched||!quietAlert(v));
}

/** Give the finger and the battery to the rules of the windows. */
uspmini::MenuAction MiniMode::readMenu(const View& v,uint8_t screens) {
  uspmini::MenuInput in;
  in.now=millis();
  in.finger=uspmini::amoledFinger();     // before the gesture, see AmoledInput.cpp
  in.gesture=uspmini::amoledGesture();
  in.screens=screens;
  in.calm=!v.alarm&&!v.test;
  noteGlass(v,in.finger.down||in.gesture.kind!=uspmini::Gesture::None);
  const uspmini::BatteryState battery=uspmini::amoledBattery();
  in.battery=battery.present;
  batteryDay_.note(in.now,battery);
  batteryRun_.note(in.now,battery);
  return menu_.update(in);
}

/** Do what the finger asked for. True when another screen may be due. */
bool MiniMode::doMenu(const View& v,const uspmini::MenuAction& action,const Page* pages,uint8_t count) {
  using uspmini::MenuAction;
#if USP_MINI_MEDS
  // The finger answers the reminder, not the screen hidden by it.
  const bool onScreen=action.kind==MenuAction::Tap||action.kind==MenuAction::Next||action.kind==MenuAction::Previous;
  if(onScreen&&dosesOnGlass(v)) {
    if(action.kind==MenuAction::Tap)tapDoses(action.x,action.y);
    return false;
  }
#endif
  int at=0;
  while(at<count&&pages[at]!=v.page)++at;
  switch(action.kind) {
    case MenuAction::Next:showPage(pages[at+1<count?at+1:0]);return true;
    case MenuAction::Previous:showPage(pages[at&&at<count?at-1:count-1]);return true;
    case MenuAction::Show:showPage(pages[action.value]);return true;
    case MenuAction::Tap:
      // The two tiles of the main screen open the screens they are about.
      if(v.page!=Page::Time||!s_homeOn)return false;
      if(uspmini::kHomeWeatherArea.has(action.x,action.y))showPage(Page::Weather);
      else if(uspmini::kHomePowerArea.has(action.x,action.y))showPage(Page::Power);
      else return false;
      return true;
    case MenuAction::Light:appSetBrightnessPct(uint8_t(action.value));return false;
    case MenuAction::Night:clockAskNight(!clockNightActive());drawn_=false;return false;
    case MenuAction::Hold:
      if(heldPage_==uspmini::kNoPin) {
        if(uint8_t(v.page)<uspmini::kScreenIds)heldPage_=uint8_t(v.page);
        return false;
      }
      heldPage_=uspmini::kNoPin;
      showPage(v.page);   // from here on they turn
      return true;
    case MenuAction::Timer: {
      uspmini::TimerPlan plan;
      plan.work=timer().phase==uspmini::TimerPhase::Off?kCurtainTimerMinutes:0;
      startTimer(plan);
      return true;
    }
    default:return false;
  }
}

/** Show the window that is open now, with fresh data. False: no memory. */
bool MiniMode::showMenu(const View& v,const Page* pages,uint8_t count) {
  using uspmini::Layer;
  s_menuLook=roundLook(v,duration_.seconds());
  s_curtainHeight=menu_.curtainHeight();
  if(s_curtainHeight) {
    fillCurtain(v,batteryRun_);
    fillCurtainTiles(v,heldPage_!=uspmini::kNoPin,timer());
    return uspmini::squareWindow(curtainWindow);
  }
  if(menu_.layer()==Layer::Screens) {
    fillScreens(v,pages,count,menu_.part());
    return uspmini::squareWindow(screensWindow);
  }
  if(menu_.layer()==Layer::Battery) {
    fillBattery(v,batteryDay_,batteryRun_);
    return uspmini::squareWindow(batteryWindow);
  }
  return uspmini::squareWindow(nullptr);
}

/** One look at the finger, before every drawing of the screen. True when it
 *  asked for another screen. */
bool MiniMode::serviceMenu(const View& v) {
  Page pages[uspmini::kScreenIds];
  const uint8_t count=menuPages(*v.clock,menuScreens_,pages);
  if(!count)return false;
  const auto action=readMenu(v,count);
  const bool other=doMenu(v,action,pages,count);
  // What the window shows: draw it again only when that has changed.
  const uint32_t key=uint32_t(menu_.curtainHeight())|uint32_t(menu_.layer())<<10|uint32_t(menu_.part())<<12|
      (millis()/1000&0xffff)<<16;
  if(action.kind!=uspmini::MenuAction::None||key!=lastMenuKey_) {
    lastMenuKey_=key;
    if(!showMenu(v,pages,count)) {   // nobody sees it, so it must not take a tap
      menu_.close();
      lastMenuKey_=UINT32_MAX;       // the next try draws it anew
    }
  }
  return other;
}
