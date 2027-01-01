#pragma once
// Fills the screens of the long glass (MiniStrip.h) with the data and the
// words of the panel. Included by MiniRoundView.h only, inside its unnamed
// namespace: that file has the parts that all kinds of large glass share.

/** True when the page has a look of its own for the long glass. */
bool roundPage(const MiniMode::View& v) { return usualLargePage(v); }

/** The colours and the state of the alert, with the place when there is
 *  nothing else to say. */
uspmini::RoundLook stripLook(const MiniMode::View& v,uint32_t alertSeconds) {
  uspmini::RoundLook look=roundLook(v,alertSeconds);
  if(look.word[0]&&!look.more[0])roundRegion(v.lang,look.more);
  return look;
}

void showStripPower(const MiniMode::View& v,uspmini::RoundLook look) {
  uspmini::StripPower page;
  page.power=roundPower(v);
  look.back=powerChartBg(v.bg);   // the plan is hard to see on the red of an alert
  if(powerDayKnown(v.power,v.powerEpoch,true)&&v.power->tomorrow.count)page.tomorrow=&v.power->tomorrow;
  strlcpy(page.names[0],pick(v.lang,"Сьогодні","Сегодня","Today"),sizeof(page.names[0]));
  strlcpy(page.names[1],pick(v.lang,"Завтра","Завтра","Tomorrow"),sizeof(page.names[1]));
  drawStripPower(s_canvas,look,page);
}

/** Draw the page of `v` for the long glass. */
void drawLargePage(const MiniMode::View& v,uint32_t alertSeconds) {
  if(v.page==Page::Alert)return drawStripAlert(s_canvas,roundAlert(v,alertSeconds));
  const uspmini::RoundLook look=stripLook(v,alertSeconds);
  if(v.page==Page::Time)return drawStripClock(s_canvas,look,roundClock(v));
  if(v.page==Page::Power)return showStripPower(v,look);
  char time[6]="--:--";
  if(v.valid)uspmini::writeClockHM(time,v.now);
  drawStripWeather(s_canvas,look,roundWeather(v,look),time);
}

/** What stands beside the screens of 240 x 240 points: once a second, and at
 *  once when `now` is true. */
void updateBeside(const MiniMode::View& v,uint32_t alertSeconds,bool now) {
  static uint32_t last=0;
  const uint32_t second=millis()/1000;
  if(!now&&second==last)return;
  last=second;
  uspmini::stripBeside(stripLook(v,alertSeconds),roundClock(v));
}
void showCanvas() { uspmini::stripShow(); }
