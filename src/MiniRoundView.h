#pragma once
// Fills the round screens (MiniRound.h) with the data and the words of the
// panel, and decides when they are drawn. Included by MiniMode.cpp only: it
// uses the texts and the colours of the usual screens.
#include "MiniRound.h"
#if USP_STRIP_SCREEN
#include "MiniStrip.h"
#endif
#if USP_SQUARE_SCREEN
#include "AmoledInput.h"
#include "MiniFlipFace.h"
#include "MiniGlass.h"
#include "MiniSquare.h"
#endif

namespace {
#if USP_SQUARE_SCREEN
FrameCanvas& s_canvas=uspmini::squareCanvas();   // MiniGlass.h
#elif USP_STRIP_SCREEN
FrameCanvas& s_canvas=uspmini::stripCanvas();   // MiniStrip.h
#else
FrameCanvas s_canvas;
#endif
bool s_roundOn=false;   // a round screen is on the glass now

uint16_t roundGreen() { return gfxTint(0x2DE7); }

/** Copy a text kept in flash, in small letters after the first one. */
template <size_t N>
void smallLabel(char (&out)[N],const char* flash) {
  uspmini::copyFlashLabel(out,flash);
  uspmini::sentenceCase(out);
}

/** The state of the services that need a look. The alerts have the ring. */
void roundDots(uspmini::RoundLook& look,uint16_t dots) {
  using namespace uspmini;
  constexpr unsigned kAlertDot=1;
  for(unsigned i=0;i<kStatusDotCount;++i) {
    const Dot dot=statusDot(dots,i);
    if(i!=kAlertDot&&(dot==Dot::Old||dot==Dot::Bad))look.dots[look.dotCount++]=dotColor(dot);
  }
}

/** The place watched for alerts, without the name of the source. */
template <size_t N>
void roundRegion(Language lang,char (&out)[N]) {
  char region[72];
  if(miniClient.regionalMode())regionText(region);
  else uspmini::copyFlashLabel(region,kyivCity(lang));
  const char* text=!strncmp(region,"NEPTUN / ",9)||strncmp(region,"NEPTUN ",7)?region:region+7;
  strlcpy(out,text,N);
  if(!miniClient.regionalMode())uspmini::sentenceCase(out);
}

/** The two lines while an alert is on: how long, and what flies. */
void roundAlarmState(uspmini::RoundLook& look,const MiniMode::View& v,uint32_t seconds) {
  const bool stale=v.alert==Alert::StaleActive;
  smallLabel(look.word,stale?staleWord(v.lang):miniClient.regionalMode()?regionalWarning(v.lang):
      pick(v.lang,MINI_LABEL_LITERAL("ТРИВОГА"),MINI_LABEL_LITERAL("ТРЕВОГА"),MINI_LABEL_LITERAL("AIR ALERT")));
  if(v.clock->miniAlertDuration) {
    char value[16];
    uspmini::formatDuration(value,seconds);
    strlcat(look.word," ",sizeof(look.word));
    strlcat(look.word,value,sizeof(look.word));
  }
  char where[48],distance[40];
  if(nearestTexts(v.lang,distance,where))strlcpy(look.more,distance,sizeof(look.more));
  else if(!threatText(v.lang,v.threats,look.more))roundRegion(v.lang,look.more);
}

/** The two lines without an alert. */
void roundQuietState(uspmini::RoundLook& look,const MiniMode::View& v) {
  smallLabel(look.word,v.allClear?allClearWord(v.lang):quietWord(v.lang,v.alert));
  char line[72];
  if(v.allClear)allClearText(v.lang,v.lasted,v.alertsToday,line);
  else if(v.curfew>=0)curfewText(v.lang,v.curfew,line);
  else if(miniClient.regionalMode()) {roundRegion(v.lang,look.more);return;}
  else lastAlertText(v.lang,v.agoMinutes,line);
  uspmini::sentenceCase(line);
  // The name of the place alone is not said twice on one screen.
  char city[sizeof(ClockSettings::weatherName)];
  placeName(v.lang,*v.clock,city);
  if(!sameName(line,city))strlcpy(look.more,line,sizeof(look.more));
}

uspmini::RoundLook roundLook(const MiniMode::View& v,uint32_t alertSeconds) {
  uspmini::RoundLook look;
  look.back=v.bg;look.ink=ink();look.muted=s_alarmScreen?ink():muted();
  look.tile=tile();look.accent=accent();
  roundDots(look,v.dots);
  if(!v.clock->miniAlertsOn){look.ring=tile();return look;}
  if(v.alarm) {
    look.wide=true;
    look.ring=alarmPalette(v.threats).card;
    look.state=s_alarmScreen?C_WHITE:look.ring;
    roundAlarmState(look,v,alertSeconds);
    return look;
  }
  look.ring=look.state=v.alert==Alert::Clear?roundGreen():C_YELLOW;
  roundQuietState(look,v);
#if USP_SQUARE_SCREEN
  look.quiet=v.quiet;
#endif
  return look;
}

/** The second clock: "Варшава 21:47 +1". */
void roundSecondClock(const MiniMode::View& v,char (&out)[64]) {
  if(!v.clock->clock2Posix[0])return;
  char time[12];
  secondClockTime(*v.clock,v.now,v.valid,time);
  snprintf(out,sizeof(out),"%s  %s",v.clock->clock2Label,time);
}

/** The address of the panel, and a newer firmware when there is one. */
void roundAddress(Language lang,uspmini::RoundClock& clock) {
  uspmini::formatPanelIP(netIPv4(),clock.address);
  const char* update=miniClient.updateVersion();
  if(update[0])snprintf(clock.update,sizeof(clock.update),"%s %s",
                        pick(lang,"Оновлення","Обновление","Update"),update);
}

uspmini::RoundClock roundClock(const MiniMode::View& v) {
  using namespace uspmini;
  const auto& c=*v.clock;
  RoundClock clock;
  placeName(v.lang,c,clock.city);
  if(v.valid) {
    writeClockHM(clock.time,v.now);
    clock.hour=v.now.tm_hour;
    clock.minute=v.now.tm_min;
    if(timeFormat(c))clock.second=v.now.tm_sec;
    dayAndDate(v.lang,v.now,c.miniDateFormat,true,clock.date);
  } else smallLabel(clock.date,noTimeWord(v.lang));
  const ClockWeather weather=clockWeatherNow();
  if(weather.shown) {
    clockDegreesText(clock.degrees,weather.degrees);
    clock.icon=weather.icon;
  }
  roundSecondClock(v,clock.secondClock);
  roundAddress(v.lang,clock);
  const ClockInks inks=clockInks(c,v.bg);
  clock.digits=inks.digits;clock.colon=inks.colon;
  // Without a colour of the owner the seconds are as bright as the digits.
  clock.seconds=c.miniClockColors[int(ClockRole::Seconds)]==kNoOwnColor?inks.digits:inks.seconds;
  clock.cityInk=s_alarmScreen?ink():clockInk(c,ClockRole::City,v.bg);
  clock.dateInk=v.valid?clockInk(c,ClockRole::Date,v.bg):C_YELLOW;
  clock.secondInk=clockInk(c,ClockRole::SecondClock,v.bg);
  return clock;
}

void addRow(uspmini::RoundAlert& a,const char* text) {
  if(text[0]&&a.rowCount<4)strlcpy(a.rows[a.rowCount++],text,sizeof(a.rows[0]));
}
/** The rows of the band: the kinds of the threat, the nearest target and
 *  the place. The same choice as in alarmLines() and regionalCaution(). */
void roundAlertRows(const MiniMode::View& v,bool caution,uspmini::RoundAlert& a) {
  char causes[80],distance[40],where[48];
  const bool near=miniClient.regionalMode()&&nearestTexts(v.lang,distance,where);
  if(!caution) {
    const int count=threatText(v.lang,v.threats,causes);
    if(!count&&!miniClient.regionalMode())uspmini::copyFlashLabel(causes,noTypeWord(v.lang));
    if(!near||v.threats!=nearestKind())addRow(a,causes);
  }
  if(near){addRow(a,distance);addRow(a,where);}
  roundRegion(v.lang,causes);
  addRow(a,causes);
}

uspmini::RoundAlert roundAlert(const MiniMode::View& v,uint32_t seconds) {
  using namespace uspmini;
  RoundAlert a;
  const AlarmPalette p=alarmPalette(v.threats);
  a.back=v.bg;a.card=p.card;a.ink=p.fg;
  a.light=C_WHITE;a.warning=C_YELLOW;
  if(v.valid)writeClockHM(a.time,v.now);
  // Only a warning, or a report of a region that is no longer fresh.
  const bool caution=miniClient.regionalMode()&&
      miniClient.regionalDisplay()!=RegionalDisplay::ReportedActive;
  copyFlashLabel(a.title,caution?regionalWarning(v.lang):
      pick(v.lang,MINI_LABEL_LITERAL("ТРИВОГА"),MINI_LABEL_LITERAL("ТРЕВОГА"),MINI_LABEL_LITERAL("AIR ALERT")));
  roundAlertRows(v,caution,a);
  if(v.clock->miniAlertDuration)formatDuration(a.duration,seconds);
  if(v.test)copyFlashLabel(a.call,testWord(v.lang));
  else if(!caution)copyFlashLabel(a.call,shelterCall(v.lang));
  if(!v.test&&v.alert==Alert::StaleActive&&!caution)copyFlashLabel(a.stale,staleWord(v.lang));
  return a;
}

void roundDetail(uspmini::RoundWeather& w,const char* text,uint16_t color) {
  if(!text[0])return;
  uspmini::RoundDetail& detail=w.details[w.detailCount++];
  strlcpy(detail.text,text,sizeof(detail.text));
  uspmini::sentenceCase(detail.text);
  detail.color=color;
}

/** The lines the owner chose, and the air. */
void roundDetails(const MiniMode::View& v,const uspmini::Weather& now,const uspmini::Air* air,
                  uint16_t color,uspmini::RoundWeather& w) {
  WeatherTexts texts;
  weatherTexts(v.lang,now,v.clock->miniWeatherLines,texts);
  roundDetail(w,texts.feels,color);
  if(air) {
    const auto level=uspmini::airLevel(air->index);
    const bool old=miniClient.airOld();
    char value[24],line[56];
    uspmini::copyFlashLabel(value,airWord(v.lang,level));
    if(old)strlcat(value,"?",sizeof(value));
    detailText(line,v.lang,MINI_LABEL_LITERAL("ПОВІТРЯ:"),MINI_LABEL_LITERAL("ВОЗДУХ:"),
               MINI_LABEL_LITERAL("AIR:"),value);
    roundDetail(w,line,old?color:airInk(level,color));
  }
  roundDetail(w,texts.humidity,color);
  roundDetail(w,texts.wind,color);
}

/** Name of a forecast day: "Ср", or its date while the time is not known. */
void roundDayName(const MiniMode::View& v,const char* date,char (&out)[16]) {
  strlcpy(out,date,sizeof(out));
  int day=0,month=0;
  if(!v.valid||sscanf(date,"%d.%d",&day,&month)!=2)return;
  tm at{};
  at.tm_mday=day;
  at.tm_mon=month-1;
  at.tm_year=v.now.tm_year+(at.tm_mon+6<v.now.tm_mon);   // January after December
  at.tm_hour=12;
  if(mktime(&at)<0)return;
  const int row=v.lang==Language::Uk?0:v.lang==Language::Ru?1:2;
  strlcpy(out,uspmini::kShortWeekdays[row][unsigned(at.tm_wday)%7],sizeof(out));
}

void roundForecast(const MiniMode::View& v,const uspmini::Weather& now,uspmini::RoundWeather& w) {
  w.dayCount=now.forecastDays>3?3:now.forecastDays;
  for(int i=0;i<w.dayCount;++i) {
    const auto& day=now.days[i];
    auto& shown=w.days[i];
    roundDayName(v,day.date,shown.date);
    snprintf(shown.high,sizeof(shown.high),"%+d°",uspmini::shownDegrees(day.high));
    snprintf(shown.low,sizeof(shown.low),"%+d°",uspmini::shownDegrees(day.low));
  }
}

/** The weather itself; `stale` keeps the old numbers, in grey. */
void roundWeatherNow(const MiniMode::View& v,const uspmini::Weather& now,const uspmini::Air* air,
                     bool stale,uspmini::RoundWeather& w) {
  using namespace uspmini;
  snprintf(w.degrees,sizeof(w.degrees),"%+d°",shownDegrees(now.temp));
  w.degreesInk=stale?muted():ink();
  w.icon=condition(now.code);
  const bool icy=(v.clock->miniWeatherLines&kWeatherIce)&&iceRisk(now);
  smallLabel(w.word,stale?unavailableWord(v.lang,true):icy?icyWord(v.lang):conditionWord(v.lang,now.code));
  w.wordInk=stale||icy?powerGold():ink();
  roundDetails(v,now,air,s_alarmScreen?ink():muted(),w);
  roundForecast(v,now,w);
}

uspmini::RoundWeather roundWeather(const MiniMode::View& v,const uspmini::RoundLook& look) {
  using namespace uspmini;
  const auto& c=*v.clock;
  const bool first=v.page==Page::Weather;
  RoundWeather w;
  if(first)placeName(v.lang,c,w.city);
  else shownName(v.lang,-1,c.weather2Name,w.city);
  if(!w.city[0])
    coordinatesText(w.city,sizeof(w.city),first?c.lat:c.weather2Lat,first?c.lon:c.weather2Lon);
  SunTimes sun;
  if(first&&clockSunToday(c,sun)&&sun.kind==SUN_NORMAL) {
    w.sunrise=sun.rise;w.sunset=sun.set;
    w.now=v.second/60;
  }
  const SecondWeather* second=first?nullptr:miniClient.weather2();
  if(first?miniClient.weatherSeen():second&&second->seen)
    roundWeatherNow(v,first?miniClient.weather():second->data,first?miniClient.air():nullptr,!v.weather,w);
  else {
    smallLabel(w.word,unavailableWord(v.lang,false));
    w.wordInk=look.muted;
  }
  return w;
}

/** The words above the big digits: "Немає світла ще". */
void roundPowerWord(const MiniMode::View& v,uspmini::PowerTitle title,
                    const uspmini::PowerBoundary& next,uspmini::RoundPower& p) {
  const bool off=title==uspmini::PowerTitle::Countdown&&next.active&&next.kind==uspmini::PowerSlot::Off;
  const PowerTitleText text=powerTitleText(title,next);
  smallLabel(p.word,off?pick(v.lang,MINI_LABEL_LITERAL("НЕМАЄ СВІТЛА ЩЕ"),MINI_LABEL_LITERAL("НЕТ СВЕТА ЕЩЁ"),
      MINI_LABEL_LITERAL("NO POWER FOR")):pick(v.lang,text.uk,text.ru,text.en));
  p.wordInk=text.color;
}

/** "до 16:30" for an outage that is on, "о 21:00" for the next one. */
void roundPowerUntil(Language lang,const uspmini::PowerBoundary& next,uspmini::RoundPower& p) {
  char time[6]="";
  uspmini::writePowerTime(time,unsigned(next.active?next.end:next.start)%1440);
  p.off=next.active;
  p.changeAt=(next.active?next.end:next.start)%1440;
  snprintf(p.until,sizeof(p.until),"%s %s",next.active?pick(lang,"до","до","until"):
           pick(lang,"о","в","at"),time);
}

void roundPowerTitle(const MiniMode::View& v,uspmini::RoundPower& p) {
  const char* group=v.clock->miniPowerGroup[0]?v.clock->miniPowerGroup:"--";
  if(v.power&&v.power->backup)
    snprintf(p.title,sizeof(p.title),"%s · %s",pick(v.lang,"Запасний план","Запасной план","Backup plan"),group);
  else snprintf(p.title,sizeof(p.title),"%s %s",pick(v.lang,"Черга","Очередь","Group"),group);
}

uspmini::RoundPower roundPower(const MiniMode::View& v) {
  using namespace uspmini;
  RoundPower p;
  roundPowerTitle(v,p);
  for(const auto kind:{PowerSlot::Unknown,PowerSlot::NotPlanned,PowerSlot::Off,PowerSlot::Possible})
    p.colors[int(kind)]=powerColor(kind);
  if(powerDayKnown(v.power,v.powerEpoch,false))p.plan=&v.power->today;
  p.now=v.powerMinute;
  const auto next=v.power&&v.powerState==PowerViewState::Reported?
      nextDisplayPowerBoundary(*v.power,v.powerEpoch,true):PowerBoundary{};
  const auto title=powerTitle(v.power,v.powerState,v.powerEpoch,next);
  roundPowerWord(v,title,next,p);
  // The big digits: the time left, or the expected return of the power.
  const int restore=title==PowerTitle::EmergencyUntil?powerRestoreMinute(*v.power,v.powerEpoch):-1;
  strcpy(p.left,"--:--");
  if(restore>=0)writePowerTime(p.left,unsigned(restore));
  else if(next.valid) {
    writePowerTime(p.left,next.left);
    roundPowerUntil(v.lang,next,p);
  }
  if(v.valid)writeClockHM(p.time,v.now);
  return p;
}

/** True when the page has a look of its own on every kind of large glass. */
bool usualLargePage(const MiniMode::View& v) {
  using uspmini::PowerLayout;
  const auto layout=PowerLayout(v.clock->miniPowerLayout);
  switch(v.page) {
    case Page::Alert:case Page::Weather2:return true;
    case Page::Time:return v.newYear==uspmini::NewYear::Off;
    case Page::Weather:return !v.combined;
    case Page::Power:return layout==PowerLayout::Bands||layout==PowerLayout::Grid;
    default:return false;
  }
}

#if USP_SQUARE_SCREEN
#include "MiniSquareView.h"
#elif USP_STRIP_SCREEN
#include "MiniStripView.h"
#else
bool roundPage(const MiniMode::View& v) { return usualLargePage(v); }
/** Draw the page of `v` for the round glass. */
void drawLargePage(const MiniMode::View& v,uint32_t alertSeconds) {
  if(v.page==Page::Alert)return drawRoundAlert(s_canvas,roundAlert(v,alertSeconds));
  uspmini::RoundLook look=roundLook(v,alertSeconds);
  if(v.page==Page::Power) {
    // The colours of the plan are hard to see on the red of an alert.
    look.back=powerChartBg(v.bg);
    if(s_alarmScreen)look.state=look.ink;
    drawRoundPower(s_canvas,look,roundPower(v));
  } else if(v.page!=Page::Time)drawRoundWeather(s_canvas,look,roundWeather(v,look));
  else if(uspmini::ClockFace(v.clock->miniClockFace)==uspmini::ClockFace::Hands)
    drawRoundHands(s_canvas,look,roundClock(v));
  else drawRoundClock(s_canvas,look,roundClock(v));
}
void showCanvas() { s_canvas.show(); }
#endif  // USP_SQUARE_SCREEN
} // namespace

// True when something on a round screen changed since the last drawing.
bool MiniMode::roundDue(const View& v) const {
  const bool everySecond=v.page==Page::Alert||(v.page==Page::Time&&timeFormat(*v.clock)!=0);
#if USP_SQUARE_SCREEN
  if(v.quiet!=lastQuiet_||s_flipFace.turning()||uspmini::squareMoveDue()||(v.page==Page::AlertMap&&v.currencyRevision!=lastCurrencyRevision_))return true;
#endif
  return needsRepaint(v)||(everySecond&&v.second!=lastSecond_)||v.second/60!=lastSecond_/60||
      v.dots!=lastDots_||v.nearest!=lastNearest_||netIPv4()!=lastPanelIP_||
      (v.clock->miniAlertDuration&&duration_.seconds()!=lastDuration_);
}

// Draw the screen for the round glass. False when the page has none, or the
// memory for the picture is missing: then the usual screen is drawn.
bool MiniMode::drawRound(const View& v) {
  if(!roundPage(v)||!s_canvas.begin()) {
    if(s_roundOn)drawn_=false;   // nothing of the round screen may stay
    s_roundOn=false;
    return false;
  }
  if(!s_roundOn||!drawn_)s_canvas.forget();
  else if(!roundDue(v))return true;
  s_roundOn=true;
  lastPanelIP_=netIPv4();
  drawLargePage(v,duration_.seconds());
  showCanvas();
  return true;
}
