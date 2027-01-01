#pragma once
// Fills the screens of the square glass (MiniSquare.h) with the data and the
// words of the panel. Included by MiniRoundView.h only, inside its unnamed
// namespace: that file has the parts that both kinds of large glass share.

uspmini::FlipFace s_flipFace;
bool s_homeOn=false;   // the main screen is on the glass: its tiles can be tapped

// The first minute of an alert colours the whole glass; then only its edge.
constexpr uint32_t kSquareFirstSeconds=60;

uspmini::BatteryLook squareBatteryLook() {
  const uspmini::BatteryState now=uspmini::amoledBattery();
  uspmini::BatteryLook look;
  look.shown=now.present;look.external=now.external;look.percent=now.percent;
  return look;
}

/** The time "14:26" for the line at the top. */
void squareTime(const MiniMode::View& v,char (&out)[6]) {
  strcpy(out,"--:--");
  if(v.valid)uspmini::writeClockHM(out,v.now);
}

/** The view of another page, to show its data on the main screen. */
uspmini::RoundPower squarePowerData(MiniMode::View v,int64_t* epoch=nullptr) {
  readPower(v);
  if(epoch)*epoch=v.powerEpoch;
  return roundPower(v);
}
uspmini::RoundWeather squareWeatherData(MiniMode::View v,const uspmini::RoundLook& look) {
  if(v.page!=Page::Weather2)v.page=Page::Weather;
  return roundWeather(v,look);
}

/** What the next change of the plan does, and when: "увімкнуть", "о 16:30". */
void squareChange(Language lang,const uspmini::RoundPower& p,char (&change)[32],char (&at)[16]) {
  if(p.changeAt<0)return;
  strlcpy(change,p.off?pick(lang,"увімкнуть","включат","back on"):
                       pick(lang,"вимкнуть","отключат","next cut"),sizeof(change));
  char time[6]="";
  uspmini::writePowerTime(time,unsigned(p.changeAt));
  snprintf(at,sizeof(at),"%s %s",pick(lang,"о","в","at"),time);
}

/** "без світла 13 год" for one day of the plan. */
void squareTotal(Language lang,const uspmini::PowerDay* day,char (&out)[40]) {
  if(!day||!day->count) {
    strlcpy(out,pick(lang,"немає графіка","нет графика","no plan yet"),sizeof(out));
    return;
  }
  unsigned minutes=0;
  for(int i=0;i<day->count;++i)
    if(day->slots[i].kind==uspmini::PowerSlot::Off)minutes+=day->slots[i].end-day->slots[i].start;
  char hours[8];
  snprintf(hours,sizeof(hours),minutes%60?"%u%c%u":"%u",minutes/60,lang==Language::En?'.':',',minutes%60*10/60);
  if(!minutes)strlcpy(out,pick(lang,"без відключень","без отключений","no cuts"),sizeof(out));
  else snprintf(out,sizeof(out),pick(lang,"без світла %s год","без света %s ч","%s h without power"),hours);
}

void showSquareHome(const MiniMode::View& v,const uspmini::RoundLook& look) {
  using namespace uspmini;
  SquareHome home;
  home.clock=roundClock(v);
  if(v.valid)dayAndDate(v.lang,v.now,v.clock->miniDateFormat,false,home.clock.date);
  home.weather=squareWeatherData(v,look);
  home.power=squarePowerData(v);
  home.battery=squareBatteryLook();
  home.wifi=netConnected();
  const auto& w=home.weather;
  if(w.dayCount)snprintf(home.range,sizeof(home.range),
      pick(v.lang,"вдень %s   вночі %s","днём %s   ночью %s","day %s   night %s"),w.days[0].high,w.days[0].low);
  char change[32]="",at[16]="";
  squareChange(v.lang,home.power,change,at);
  if(at[0])snprintf(home.change,sizeof(home.change),"%s %s",change,at);
  drawSquareHome(s_canvas,look,home);
  s_homeOn=true;
}

void showSquarePower(const MiniMode::View& v,const uspmini::RoundLook& look) {
  using namespace uspmini;
  SquarePower page;
  page.power=roundPower(v);
  squareChange(v.lang,page.power,page.change,page.at);
  if(powerDayKnown(v.power,v.powerEpoch,true)&&v.power->tomorrow.count)page.tomorrow=&v.power->tomorrow;
  strlcpy(page.names[0],pick(v.lang,"Сьогодні","Сегодня","Today"),sizeof(page.names[0]));
  strlcpy(page.names[1],pick(v.lang,"Завтра","Завтра","Tomorrow"),sizeof(page.names[1]));
  squareTotal(v.lang,page.power.plan,page.totals[0]);
  squareTotal(v.lang,page.tomorrow,page.totals[1]);
  drawSquarePower(s_canvas,look,page);
}

void showSquareWeather(const MiniMode::View& v,const uspmini::RoundLook& look) {
  using namespace uspmini;
  SquareWeather page;
  page.weather=roundWeather(v,look);
  squareTime(v,page.time);
  const SecondWeather* second=miniClient.weather2();
  const Weather* now=v.page==Page::Weather?&miniClient.weather():second?&second->data:nullptr;
  for(int i=0;now&&i<page.weather.dayCount;++i) {
    page.days[i]=condition(now->days[i].code);
    auto& day=page.weather.days[i];
    // "Ср 16.12"; without the time the name is already the date.
    if(strcmp(day.date,now->days[i].date)&&strlen(day.date)+strlen(now->days[i].date)+2<=sizeof(day.date)) {
      strcat(day.date," ");
      strcat(day.date,now->days[i].date);
    }
  }
  drawSquareWeather(s_canvas,look,page);
}

#if USP_MINI_ALERT_MAP
uspmini::SquareMap squareMap(const MiniMode::View& v) {
  using namespace uspmini;
  SquareMap map;
  if(const AlertMap* levels=miniClient.alertMap())map.levels=*levels;
  map.kinds=v.clock->miniMapKinds?miniClient.mapKinds():nullptr;
  map.inks=mapInks(miniClient.alertMapFresh(),0);
  map.home=mapArea(v.region);
  map.occupied=v.clock->miniMapOccupied;
  return map;
}

const char* squareThreatWord(Language lang,uint8_t kind) {
  switch(kind) {
    case uspmini::Ballistic:return pick(lang,"Балістика","Баллистика","Ballistic");
    case uspmini::Missile:return pick(lang,"Ракети","Ракеты","Missiles");
    case uspmini::Bomb:return pick(lang,"КАБ","КАБ","Bombs");
    case uspmini::Mig:return pick(lang,"МіГ-31К","МиГ-31К","MiG-31K");
    case uspmini::Drone:return pick(lang,"БПЛА","БПЛА","Drones");
    default:return pick(lang,"Інше","Другое","Other");
  }
}

/** The kinds of threats now on the map, the most dangerous first. */
void squareLegend(Language lang,uspmini::SquareMapPage& page) {
  uint8_t seen=0;
  for(uint8_t area=1;page.map.kinds&&area<=uspmini::kMapAreas;++area)seen|=page.map.kinds->of(area);
  for(int rank=0;rank<uspmini::kThreatKinds;++rank) {
    const uint8_t kind=uspmini::threatAt(rank);
    if(!(seen&kind)||page.legendCount==4)continue;
    auto& entry=page.legend[page.legendCount++];
    entry.kind=kind;
    strlcpy(entry.word,squareThreatWord(lang,kind),sizeof(entry.word));
  }
}

void showSquareMap(const MiniMode::View& v,const uspmini::RoundLook& look) {
  using namespace uspmini;
  SquareMapPage page;
  page.map=squareMap(v);
  page.old=!miniClient.alertMapFresh();
  strlcpy(page.title,pick(v.lang,"Тривоги","Тревоги","Alerts"),sizeof(page.title));
  squareTime(v,page.time);
  mapAgeText(v.lang,false,miniClient.alertMap(),miniClient.alertMapAgeMs()/1000,v.second,page.age);
  if(!page.old)snprintf(page.count,sizeof(page.count),"%u",unsigned(page.map.levels.alerts()));
  strlcpy(page.areas[0],pick(v.lang,"областей","областей","regions"),sizeof(page.areas[0]));
  strlcpy(page.areas[1],pick(v.lang,"з тривогою","с тревогой","with alerts"),sizeof(page.areas[1]));
  squareLegend(v.lang,page);
  drawSquareMapPage(s_canvas,look,page);
}
#endif  // USP_MINI_ALERT_MAP

void showSquareAlert(const MiniMode::View& v,uint32_t seconds) {
  using namespace uspmini;
  SquareAlert page;
  page.alert=roundAlert(v,seconds);
  page.first=v.test||seconds<kSquareFirstSeconds;
  page.rests=v.alertRests;
#if USP_MINI_ALERT_MAP
  const SquareMap map=squareMap(v);
  if(miniClient.alertMapFresh())page.map=&map;
#endif
  if(!page.first&&page.alert.call[0])
    strlcpy(page.alert.call,pick(v.lang,"ЗАЛИШАЙТЕСЯ В УКРИТТІ","ОСТАВАЙТЕСЬ В УКРЫТИИ","STAY IN THE SHELTER"),
            sizeof(page.alert.call));
  drawSquareAlert(s_canvas,page);
}

/** The flip clock. False when there is no memory for its cards. */
bool showSquareFlip(const MiniMode::View& v,const uspmini::RoundLook& look) {
  using namespace uspmini;
  FlipFace::Time time{-1,-1,-1,timeFormat(*v.clock)!=0};
  if(v.valid)time={v.now.tm_hour,v.now.tm_min,v.now.tm_sec,time.seconds};
  // The next alert check may hold the screen: a card must not stop half way.
  if(!s_flipFace.draw(s_canvas,time,millis(),miniClient.lanStepFits(kFlipFullMs)))return false;
  // No quiet green dot: only a state that needs a look.
  if(v.clock->miniAlertsOn&&v.alert!=Alert::Clear)s_canvas.disc(uspmini::kSquare/2,466,4,look.state);
  return true;
}

/** The clock page in the look the owner chose. An alert needs its line at
 *  the bottom, so it brings the main screen. */
void showSquareClock(const MiniMode::View& v,const uspmini::RoundLook& look) {
  const bool flip=uspmini::ClockFace(v.clock->miniClockFace)==uspmini::ClockFace::Flip;
  if(!v.alarm&&clockNightActive())return uspmini::drawSquareNight(s_canvas,look,roundClock(v),uspmini::nightPlace(millis()/60000));
  if(!v.alarm&&flip&&showSquareFlip(v,look))return;
  showSquareHome(v,look);
}

/** True when the page has a look of its own for the square glass. */
bool roundPage(const MiniMode::View& v) {
  using uspmini::PowerLayout;
  const auto layout=PowerLayout(v.clock->miniPowerLayout);
  switch(v.page) {
    case Page::Alert:case Page::Weather2:return true;
    case Page::Time:return v.newYear==uspmini::NewYear::Off;
    case Page::Weather:return !v.combined;
    case Page::Power:return layout==PowerLayout::Bands||layout==PowerLayout::Grid;
#if USP_MINI_ALERT_MAP
    case Page::AlertMap:return !v.oblast;
#endif
    default:return false;
  }
}

/** Draw the page of `v` for the square glass. */
void drawLargePage(const MiniMode::View& v,uint32_t alertSeconds) {
  s_homeOn=false;
  if(v.page==Page::Alert)return showSquareAlert(v,alertSeconds);
  uspmini::RoundLook look=roundLook(v,alertSeconds);
  if(look.word[0]&&!look.more[0])roundRegion(v.lang,look.more);   // there is room for the place
  if(v.page==Page::Time)showSquareClock(v,look);
  else if(v.page==Page::Power)showSquarePower(v,look);
#if USP_MINI_ALERT_MAP
  else if(v.page==Page::AlertMap)showSquareMap(v,look);
#endif
  else showSquareWeather(v,look);
}
void showCanvas() { uspmini::squareShow(); }
