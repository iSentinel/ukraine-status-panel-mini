#include "MiniMode.h"
#if USP_MINI_AIDA64
#include "MiniAida64Display.h"
#endif
#if USP_MINI_ALERT_MAP
#include "MiniAlertMapDraw.h"
#include "MiniOblastDraw.h"
#include "MiniOccupied.h"
#include "MiniRegionNames.h"
#endif
#include "config.h"
#include "Clock.h"
#include "Gfx.h"
#include "MiniWeatherCodes.h"
#include "MiniWeatherMotion.h"
#include "MiniFont.h"
#include "MiniSetup.h"
#include "MiniTheme.h"
#include "MiniTimeHeaderLayout.h"
#include "MiniNewYearDraw.h"
#include "MiniClockDigits.h"
#include "MiniFlipClock.h"
#include "MiniSmoothColor.h"
#include "MiniFlashLabel.h"
#include "MiniPowerUiClock.h"
#include "MiniPowerDisplayBoundary.h"
#include "MiniPowerLayout.h"
#include "MiniPowerDayStats.h"
#include "MiniSmoothText.h"
#include "MiniSmoothFit.h"
#include "MiniCryptoLayout.h"
#include "MiniStatusDots.h"
#include "MiniNoticeText.h"
#include "Net.h"
#include "LoopDiag.h"
#include "BuildInfo.h"
#include "MiniDiagScreen.h"
#include "MiniHistory.h"         // USP_MINI_HISTORY
#include "Platform.h"
#include "MiniDecimal.h"     // formatDecimal(), wholeNumber()
#include "MiniFlashText.h"   // USP_SNPRINTF(), textEmpty(): texts in flash
#include <Arduino_GFX_Library.h>
#include <LittleFS.h>
#include <new>

MiniMode g_miniMode;
using uspmini::Alert;
using uspmini::Language;
using uspmini::Page;
using uspmini::miniClient;
using uspmini::Condition;
extern void miniUaCentered(const char*,int,int,uint16_t);
extern void miniUaText(const char*,int,int,int,uint16_t);

namespace {
// Outer band of the screen, 4 points wide. Page parts that are redrawn
// never clear it (only a full repaint does), so the optional alert frame
// drawn there stays whole and does not flicker.
constexpr int kScreenEdge=4;
// The colour theme of the screen drawn now (MiniTheme.h), set in read().
uint8_t s_theme=0;
uint16_t themed(uspmini::ThemeColor color) { return gfxTint(uspmini::themeColor(s_theme,color)); }
uint16_t ink() { return themed(uspmini::ThemeColor::Ink); }
#if USP_SQUARE_SCREEN
// Black points of an AMOLED are off: they save the glass and the battery.
uint16_t base() { return s_theme?themed(uspmini::ThemeColor::Base):0; }
#else
uint16_t base() { return themed(uspmini::ThemeColor::Base); }
#endif
uint16_t tile() { return themed(uspmini::ThemeColor::Tile); }
uint16_t accent() { return themed(uspmini::ThemeColor::Accent); }
uint16_t muted() { return themed(uspmini::ThemeColor::Muted); }
struct AlarmPalette { uint16_t bg,card,fg; };
// True while the whole background has an alert colour (set in read()).
// Some texts are drawn lighter then; on any other background they keep
// their usual colours.
bool s_alarmScreen=false;
// True while energy saving takes the seconds off the clock (set in read()).
bool s_noSeconds=false;
// The time format to draw: the owner's, or the one without seconds.
uint8_t timeFormat(const ClockSettings& clock) { return s_noSeconds?0:clock.miniTimeFormat; }
// Scale r, g and b by the same part so that `value` becomes at most `limit`.
void dimTo(uint32_t& r,uint32_t& g,uint32_t& b,uint32_t value,uint32_t limit) {
  if(value<=limit)return;
  r=r*limit/value;g=g*limit/value;b=b*limit/value;
}
// Background of the screens: the owner's colour (miniBackground) or
// the usual dark one. A bright colour is darkened, keeping its hue, so the
// light text stays readable (grey text keeps a contrast of at least 3).
uint16_t quietBackground(const ClockSettings& c) {
  if(c.miniBackground==kDefaultBackground)return base();
  uint32_t r=(c.miniBackground>>16)&0xFF,g=(c.miniBackground>>8)&0xFF,b=c.miniBackground&0xFF;
  constexpr uint32_t kMaxLight=60;     // overall brightness limit, 0..255
  constexpr uint32_t kMaxChannel=110;  // limit of the strongest of r, g, b
  dimTo(r,g,b,(r*299+g*587+b*114)/1000,kMaxLight);
  dimTo(r,g,b,r>g?(r>b?r:b):(g>b?g:b),kMaxChannel);
  return gfxTint(uint16_t(((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3)));   // to 5-6-5 bits
}
// Bits that choose the alert colour. Kyiv: the causes of the alert. A
// regional (NEPTUN) alert of either level: the kinds of targets in the
// region (yellow drones, red missiles, purple ballistic). Missiles that
// NEPTUN has not placed in any region yet count as ours during their first
// minute: the screen is red (or purple) until NEPTUN says where they are.
// With no known kind the colour follows the NEPTUN level: its yellow level
// is yellow, its red level red. A yellow level whose data has just become
// old (the region left the NEPTUN list, or NEPTUN is out of reach) stays
// yellow, so the end of a yellow alert is not shown in red.
uint8_t colourBits(uint8_t bits) {
  using uspmini::RegionalDisplay;
  if(!miniClient.regionalMode())return bits;
  const uint8_t seen=miniClient.colourTargets()|miniClient.unplacedThreats();
  if(seen)return seen;
  const RegionalDisplay level=miniClient.regionalDisplay();
  const bool yellow=level==RegionalDisplay::ReportedWarning||
                    level==RegionalDisplay::StaleWarning;
  return yellow?uspmini::Drone:uspmini::Other;
}
AlarmPalette alarmPalette(uint8_t bits) {
  using uspmini::ThreatColor;
  switch(uspmini::threatColor(colourBits(bits))) {
    case ThreatColor::Drones:return {gfxTint(0x6280),gfxTint(0xFE65),gfxTint(0x1080)};
    case ThreatColor::Ballistic:return {gfxTint(0x38AC),gfxTint(0x81D8),C_WHITE};
    default:return {gfxTint(0x7801),C_RED,C_WHITE};
  }
}

void label(Language lang,const char* ua,const char* ru,const char* en,
           int y,int scale,uint16_t color) {
  if (lang!=Language::En) miniUaCentered(lang==Language::Ru?ru:ua,y,scale,color);
  else gfxDrawCentered(en,y,gfxFitSize(en,224,scale),color);
}
__attribute__((noinline)) void labelFlash(Language lang,const char* ua,
    const char* ru,const char* en,int y,int scale,uint16_t color) {
  char text[48];
  const char* selected=lang==Language::En?en:lang==Language::Ru?ru:ua;
  if(uspmini::copyFlashLabel(text,selected))label(lang,text,text,text,y,scale,color);
}
void textAt(const char* text,int x,int y,int size,uint16_t fg,uint16_t bg) {
  auto* d=gfxDev();
  d->setTextWrap(false);
  d->setTextSize(size);
  d->setTextColor(fg,bg);
  d->setCursor(x,y);
  d->print(text);
  d->setTextColor(ink());
  d->setTextWrap(true);
}
// The text for the screen's language.
const char* pick(Language lang,const char* uk,const char* ru,const char* en) {
  return lang==Language::Uk?uk:lang==Language::Ru?ru:en;
}
template <size_t N>
int fitText(const SmoothFont& font,const char* text,char (&out)[N],int width) {
  return uspmini::smoothFit(font,text,out,N,width);
}
// Centred text in the 17 px font, or in the 13 px font when it is too wide.
void fitCentered(const char* text,int y,uint16_t fg,uint16_t bg,int room=228) {
  using namespace uspmini;
  const int width=smoothWidth(kSmoothText,text);
  if(width<=room)smoothText(kSmoothText,text,(240-width)/2,y,fg,bg);
  else smoothCentered(kSmoothSmall,text,y+2,fg,bg);
}
// True when `a` and `b` are the same text if letter case is ignored, for
// Latin and Cyrillic letters ("Киев" and "КИЕВ", "Kyiv" and "KYIV").
bool sameName(const char* a,const char* b) {
  using namespace uspmini;
  while(*a&&*b) {
    uint16_t x=capitalGlyph(nextGlyph(a)),y=capitalGlyph(nextGlyph(b));
    if(x<128)x=uint16_t(toupper(x));
    if(y<128)y=uint16_t(toupper(y));
    if(x!=y)return false;
  }
  return !*a&&!*b;
}
// Number of the built-in city called `name` in any of the three
// languages, or -1 when no built-in city has that name.
int cityNamed(const char* name) {
  using namespace uspmini;
  const size_t length=strlen(name);
  if(!length||length>=kCityLabelSize)return -1;
  char label[kCityLabelSize];
  for(unsigned i=0;i<kCityCount;++i) {
    const auto c=city(i);
    // The Latin and Cyrillic case mappings above preserve UTF-8 length.
    for(unsigned j=0;j<3;++j){
      if(size_t(c.offsets[j+1]-c.offsets[j])!=length)continue;
      cityLabel(c,Language(j),label);
      if(sameName(name,label))return int(i);
    }
  }
  return -1;
}
// Name of a place for the screen: the city number `index` of the built-in
// list (-1: none) in the screen's language, or else `name`. A `name` that
// is the name of a built-in city is shown in the screen's language too.
template <size_t N>
void shownName(Language lang,int index,const char* name,char (&out)[N]) {
  if(index<0)index=cityNamed(name);
  if(index<0) {strlcpy(out,name,N);return;}
  uspmini::cityLabel(uspmini::city(index),lang,out);
}
// Name of the main place (the weather place): a city of the built-in list
// in the screen's language, the name picked in the web page, or "".
// A place picked in the web page keeps its name in the language of the
// search ("Киев"). If that is the name of a built-in city, the city's name
// in the screen's language is shown instead ("КИЇВ" for Ukrainian).
template <size_t N>
void placeName(Language lang,const ClockSettings& clock,char (&out)[N]) {
  shownName(lang,uspmini::validCity(clock.weatherCity)?clock.weatherCity:-1,clock.weatherName,out);
}
uint16_t dotColor(uspmini::Dot dot) {
  using uspmini::Dot;
  return dot==Dot::Good?C_GREEN:dot==Dot::Old?C_YELLOW:dot==Dot::Bad?C_RED:C_DGRAY;
}
// Status dots in the top right corner. Each dot covers its old self, so
// nothing has to be cleared first. The last (Shelly) dot is drawn only when
// a Shelly is set. The dots left by the owner stand together at the right.
void drawStatusDots(uint16_t dots) {
  using namespace uspmini;
  const uint8_t off=dotsOff(dots);
  int i=kStatusDotCount-1;
  if(statusDot(dots,i)==Dot::Off)--i;
  for(int x=kStatusDotX+i*kStatusDotStep;i>=0;--i) {
    if(off>>i&1)continue;
    gfxDev()->fillCircle(x,kStatusDotY,kStatusDotR,dotColor(statusDot(dots,i)));
    x-=kStatusDotStep;
  }
}
// The weather in one word, as a flash string.
const char* conditionWord(Language lang,uint8_t code) {
  switch(uspmini::condition(code)) {
    case Condition::Clear: return pick(lang,MINI_LABEL_LITERAL("ЯСНО"),MINI_LABEL_LITERAL("ЯСНО"),MINI_LABEL_LITERAL("CLEAR"));
    case Condition::Cloud: return pick(lang,MINI_LABEL_LITERAL("ХМАРНО"),MINI_LABEL_LITERAL("ОБЛАЧНО"),MINI_LABEL_LITERAL("CLOUDY"));
    case Condition::Fog: return pick(lang,MINI_LABEL_LITERAL("ТУМАН"),MINI_LABEL_LITERAL("ТУМАН"),MINI_LABEL_LITERAL("FOG"));
    case Condition::Drizzle: return pick(lang,MINI_LABEL_LITERAL("МРЯКА"),MINI_LABEL_LITERAL("МОРОСЬ"),MINI_LABEL_LITERAL("DRIZZLE"));
    case Condition::Rain: return pick(lang,MINI_LABEL_LITERAL("ДОЩ"),MINI_LABEL_LITERAL("ДОЖДЬ"),MINI_LABEL_LITERAL("RAIN"));
    case Condition::Snow: return pick(lang,MINI_LABEL_LITERAL("СНІГ"),MINI_LABEL_LITERAL("СНЕГ"),MINI_LABEL_LITERAL("SNOW"));
    case Condition::Storm: return pick(lang,MINI_LABEL_LITERAL("ГРОЗА"),MINI_LABEL_LITERAL("ГРОЗА"),MINI_LABEL_LITERAL("STORM"));
    default: return pick(lang,MINI_LABEL_LITERAL("НЕВІДОМО"),MINI_LABEL_LITERAL("НЕИЗВЕСТНО"),MINI_LABEL_LITERAL("UNKNOWN"));
  }
}
void conditionLine(Language lang,uint8_t code,int y) {
  const char* word=conditionWord(lang,code);
  labelFlash(lang,word,word,word,y,2,
             uspmini::condition(code)==Condition::Unknown?muted():ink());
}
// Snowflake for snow weather, drawn with lines only (no picture in memory).
// Six arms around the centre, each arm with a small "V" near its tip.
void snowflakeIcon(int x,int y,uint16_t col) {
  auto* d=gfxDev();
  // Arm tips relative to the centre, going round in 60 degree steps.
  static const int8_t ax[]={0,14,14,0,-14,-14};
  static const int8_t ay[]={-16,-8,8,16,8,-8};
  const int cx=x+20, cy=y+20;
  for(int i=0;i<6;++i) {
    d->drawLine(cx,cy,cx+ax[i],cy+ay[i],col);
    d->drawLine(cx+1,cy,cx+1+ax[i],cy+ay[i],col);  // second line: thicker arm
    // Small "V": from a point on the arm towards both neighbour arms.
    const int bx=cx+ax[i]*5/8, by=cy+ay[i]*5/8;
    for(int k=1;k<6;k+=4) {
      const int j=(i+k)%6;
      d->drawLine(bx,by,bx+ax[j]*5/16,by+ay[j]*5/16,col);
    }
  }
  d->fillCircle(cx,cy,3,col);
}
// Pictures on the screen now that may move (MiniWeatherMotion.h): at most
// two, one of each place. Only fresh weather moves.
struct MovingPicture { uint8_t x,y,code; };
MovingPicture s_moving[2];
uint8_t s_movingCount=0;   // drawFull() starts again from 0
// One step of the moving weather picture, over the still or the last one.
void weatherMotion(const MovingPicture& at,uint8_t step,uint16_t bg) {
  using namespace uspmini;
  const WeatherInks inks={bg,gfxTint(0xBDDF),gfxTint(0xFE25),accent(),muted()};
  uint16_t points[kWeatherPicture];
  gfxWindowBegin(at.x,at.y,kWeatherPicture,kWeatherPicture);
  for(int row=0;row<kWeatherPicture;++row) {
    weatherMotionRow(points,row,at.code,step,inks);
    gfxWindowRow(points,kWeatherPicture);
  }
  gfxWindowEnd();
}
// Original procedural RGB565 icons, 40x40 logical pixels, no image buffer.
// A `fresh` one is noted in s_moving.
void weatherIcon(int x,int y,uint8_t code,bool fresh,uint16_t bg) {
  auto* d=gfxDev();
  if(fresh&&uspmini::weatherMoves(uspmini::condition(code))&&s_movingCount<2)
    s_moving[s_movingCount++]={uint8_t(x),uint8_t(y),code};
  const auto c=uspmini::condition(code);
  const uint16_t sun=gfxTint(0xFE25), cloud=gfxTint(0xBDDF);
  if(c==Condition::Unknown){textAt("?",x+14,y+9,3,muted(),bg);return;}
  if(c==Condition::Clear) {
    d->fillCircle(x+20,y+19,9,sun);
    for(int i=0;i<8;++i) {
      static const int8_t dx[]={0,1,1,1,0,-1,-1,-1};
      static const int8_t dy[]={-1,-1,0,1,1,1,0,-1};
      d->drawLine(x+20+dx[i]*13,y+19+dy[i]*13,
                  x+20+dx[i]*17,y+19+dy[i]*17,sun);
    }
    return;
  }
  if(c==Condition::Snow){snowflakeIcon(x,y,cloud);return;}
  if(c==Condition::Cloud && code==1)d->fillCircle(x+27,y+11,9,sun);
  d->fillCircle(x+12,y+16,8,cloud);
  d->fillCircle(x+23,y+12,10,cloud);
  d->fillCircle(x+31,y+18,7,cloud);
  d->fillRoundRect(x+5,y+16,33,11,5,cloud);
  if(c==Condition::Fog) {
    for(int i=0;i<2;++i)d->drawFastHLine(x+7,y+31+i*5,28,muted());
  } else if(c==Condition::Rain || c==Condition::Drizzle) {
    for(int i=0;i<3;++i)d->drawLine(x+12+i*9,y+29,x+9+i*9,y+36,accent());
  } else if(c==Condition::Storm) {
    d->fillTriangle(x+22,y+27,x+15,y+34,x+23,y+34,sun);
    d->fillTriangle(x+19,y+32,x+28,y+32,x+18,y+39,sun);
  }
}
// Simple original pictograms for UI identification, no image allocation.
void threatIcon(int x,int y,uint8_t bits,uint16_t fg,uint16_t bg) {
  auto* d=gfxDev();
  using uspmini::ThreatColor;
  switch(uspmini::threatColor(bits)) {
    case ThreatColor::Drones:
      d->drawLine(x+4,y+4,x+20,y+20,fg);
      d->drawLine(x+20,y+4,x+4,y+20,fg);
      d->fillRoundRect(x+9,y+7,6,10,2,fg);
      d->drawCircle(x+4,y+4,3,fg); d->drawCircle(x+20,y+4,3,fg);
      d->drawCircle(x+4,y+20,3,fg); d->drawCircle(x+20,y+20,3,fg);
      break;
    case ThreatColor::Missiles:
    case ThreatColor::Ballistic:
      d->fillTriangle(x+12,y+1,x+7,y+9,x+17,y+9,fg);
      d->fillRect(x+8,y+9,9,9,fg);
      d->fillTriangle(x+8,y+14,x+3,y+22,x+8,y+20,fg);
      d->fillTriangle(x+16,y+14,x+21,y+22,x+16,y+20,fg);
      d->drawFastVLine(x+12,y+20,4,fg);
      if(uspmini::threatColor(bits)==ThreatColor::Ballistic)
        d->drawLine(x+1,y+11,x+5,y+5,fg);
      break;
    default:
      d->fillTriangle(x+12,y+1,x+1,y+22,x+23,y+22,fg);
      textAt("!",x+9,y+10,1,bg,fg);
      break;
  }
}
// "NEPTUN" and the place watched: the district when one is chosen
// (its name and "р-н"), otherwise the region.
void regionText(char (&region)[72]) {
  strcpy(region,"NEPTUN ");
  if(miniClient.alertDistrict()[0])
    USP_SNPRINTF(region,sizeof(region),"NEPTUN %s р-н",miniClient.alertDistrictName());
  else if(!uspmini::regionName(miniClient.alertRegion(),region+7,sizeof(region)-7))
    USP_SNPRINTF(region,sizeof(region),"NEPTUN / %u",unsigned(miniClient.alertRegion()));
}
// The same, centred on the screen, but a long name does not start before
// `left`: the quiet footer has its dot there.
void regionalRegionLine(int y,uint16_t color,int left=0) {
  char region[72];
  regionText(region);
  const int x=(240-uspmini::centeredWidth(region,1))/2;
  miniUaText(region,x<left?left:x,y,1,color);
}
// What NEPTUN says about the region, as a flash string.
const char* regionalWarning(Language lang) {
  using uspmini::RegionalDisplay;
  const auto state=miniClient.regionalDisplay();
  if(state==RegionalDisplay::StaleWarning || state==RegionalDisplay::StaleActive)
    return pick(lang,MINI_LABEL_LITERAL("ДАНІ ЗАСТАРІЛІ"),MINI_LABEL_LITERAL("ДАННЫЕ УСТАРЕЛИ"),MINI_LABEL_LITERAL("STALE REPORT"));
  if(state==RegionalDisplay::ReportedWarning)   // "yellow": the NEPTUN map says "Тривога: жовтий рівень"
    return pick(lang,MINI_LABEL_LITERAL("ЖОВТА ТРИВОГА"),MINI_LABEL_LITERAL("ЖЁЛТАЯ ТРЕВОГА"),MINI_LABEL_LITERAL("YELLOW ALERT"));
  // "red" in the NEPTUN feed: an air alert; the feed gives no cause
  return pick(lang,MINI_LABEL_LITERAL("ТРИВОГА"),MINI_LABEL_LITERAL("ТРЕВОГА"),MINI_LABEL_LITERAL("AIR ALERT"));
}
void regionalWarningLine(Language lang,int y,uint16_t color,int scale=2) {
  const char* text=regionalWarning(lang);
  labelFlash(lang,text,text,text,y,scale,color);
}
// Name of one alert cause (one ThreatBits bit), as a flash string.
const char* causeName(Language lang,uint8_t bit) {
  switch(bit) {
    case uspmini::Ballistic:
      return pick(lang,MINI_LABEL_LITERAL("БАЛІСТИКА"),MINI_LABEL_LITERAL("БАЛЛИСТИКА"),MINI_LABEL_LITERAL("BALLISTIC"));
    case uspmini::Missile:
      return pick(lang,MINI_LABEL_LITERAL("РАКЕТИ"),MINI_LABEL_LITERAL("РАКЕТЫ"),MINI_LABEL_LITERAL("MISSILES"));
    case uspmini::Bomb:
      return pick(lang,MINI_LABEL_LITERAL("КАБ"),MINI_LABEL_LITERAL("КАБ"),MINI_LABEL_LITERAL("GUIDED BOMBS"));
    case uspmini::Mig:
      return pick(lang,MINI_LABEL_LITERAL("МІГ-31К"),MINI_LABEL_LITERAL("МИГ-31К"),MINI_LABEL_LITERAL("MIG-31K"));
    default:
      return pick(lang,MINI_LABEL_LITERAL("БПЛА"),MINI_LABEL_LITERAL("БПЛА"),MINI_LABEL_LITERAL("DRONES"));
  }
}
// All known alert causes in `bits`, most dangerous first, for the footer
// and the alert screen: "РАКЕТИ І БПЛА", "БАЛІСТИКА, РАКЕТИ І БПЛА". No
// named cause from the source is hidden. Returns how many were named
// (0: no known cause, `out` is then empty).
int threatText(Language lang,uint8_t bits,char (&out)[80]) {
  using namespace uspmini;
  static const uint8_t kOrder[]={Ballistic,Missile,Bomb,Mig,Drone};
  int total=0,count=0;
  for(uint8_t bit:kOrder)total+=(bits&bit)!=0;
  out[0]=0;
  for(uint8_t bit:kOrder) {
    char name[24];
    if(!(bits&bit)||!copyFlashLabel(name,causeName(lang,bit)))continue;
    // "A, B І C": a comma between names, "І" / "И" / "+" before the last.
    if(count)strlcat(out,count+1<total?", ":lang==Language::En?" + ":
        lang==Language::Ru?" И ":" І ",sizeof(out));
    strlcat(out,name,sizeof(out));
    ++count;
  }
  return count;
}
#if USP_MINI_NEAREST
// Sides of the horizon, clockwise from north, short as on a map:
// Ukrainian, Russian, English.
const char kSides[3][8][10] PROGMEM={
  {"ПН","ПН-СХ","СХ","ПД-СХ","ПД","ПД-ЗХ","ЗХ","ПН-ЗХ"},
  {"С","С-В","В","Ю-В","Ю","Ю-З","З","С-З"},
  {"N","NE","E","SE","S","SW","W","NW"}};
// Kind and distance of the nearest target (MiniNearest.h): "БПЛА ~23 КМ".
// The list is a minute or two old and the place is the weather town, so
// the distance is only about right: hence the "~".
void nearestDistance(Language lang,const uspmini::NearestTarget& t,char (&out)[40]) {
  char kind[24],unit[8];
  uspmini::copyFlashLabel(kind,t.kind==uspmini::Other?pick(lang,MINI_LABEL_LITERAL("ЦІЛЬ"),
      MINI_LABEL_LITERAL("ЦЕЛЬ"),MINI_LABEL_LITERAL("TARGET")):causeName(lang,t.kind));
  uspmini::copyFlashLabel(unit,pick(lang,MINI_LABEL_LITERAL("КМ"),MINI_LABEL_LITERAL("КМ"),
      MINI_LABEL_LITERAL("KM")));
  snprintf_P(out,sizeof(out),PSTR("%s ~%u %s"),kind,unsigned(t.km),unit);
}
// The side of the horizon the target is on, seen from the place: "ПН-СХ".
void nearestSide(Language lang,const uspmini::NearestTarget& t,char* out,size_t size) {
  const int row=lang==Language::Uk?0:lang==Language::Ru?1:2;
  strncpy_P(out,kSides[row][t.side&7],size);
  out[size-1]=0;
}
// The word for a target whose course leads to the place.
const char* approachWord(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("НАБЛИЖАЄТЬСЯ"),MINI_LABEL_LITERAL("ПРИБЛИЖАЕТСЯ"),
              MINI_LABEL_LITERAL("INBOUND"));
}
// Kind of the nearest target (one ThreatBits value); 0 when none is known.
uint8_t nearestKind() {
  const uspmini::NearestTarget* t=miniClient.nearestTarget();
  return t?t->kind:0;
}
// Two lines about the nearest target: "БПЛА ~23 КМ" and "НА ПН-СХ ВІД
// ВАС", or "ПН-СХ НАБЛИЖАЄТЬСЯ" when it flies towards the place. False
// when no target is known.
bool nearestTexts(Language lang,char (&distance)[40],char (&where)[48]) {
  const uspmini::NearestTarget* t=miniClient.nearestTarget();
  if(!t)return false;
  char side[10],word[28];
  nearestDistance(lang,*t,distance);
  nearestSide(lang,*t,side,sizeof(side));
  if(t->approaching) {
    uspmini::copyFlashLabel(word,approachWord(lang));
    snprintf_P(where,sizeof(where),PSTR("%s %s"),side,word);
  } else {
    snprintf_P(where,sizeof(where),pick(lang,PSTR("НА %s ВІД ВАС"),PSTR("НА %s ОТ ВАС"),
                                       PSTR("%s OF YOU")),side);
  }
  return true;
}
// The same on the alert screen, at `y` and `step` points below.
void nearestLines(Language lang,int y,int step,uint16_t color) {
  char distance[40],where[48];
  if(!nearestTexts(lang,distance,where))return;
  label(lang,distance,distance,distance,y,2,color);
  label(lang,where,where,where,y+step,2,color);
}
// The place line of the alert footer while a nearest target is known:
// "NEPTUN БПЛА ~23 КМ ПН-СХ", with "НАБЛИЖАЄТЬСЯ" in place of the side when
// the target flies towards the place. Nothing is drawn, and false is
// returned, when no target is known.
bool footerNearest(Language lang,int y,uint16_t color) {
  const uspmini::NearestTarget* t=miniClient.nearestTarget();
  if(!t)return false;
  char distance[40],tail[28],line[80];
  nearestDistance(lang,*t,distance);
  if(t->approaching)uspmini::copyFlashLabel(tail,approachWord(lang));
  else nearestSide(lang,*t,tail,sizeof(tail));
  snprintf_P(line,sizeof(line),PSTR("NEPTUN %s %s"),distance,tail);
  // The longest texts are wider than the footer: then without the source
  // name (the alert screen and the web page still name it).
  const char* shown=uspmini::centeredWidth(line,1)<=222?line:line+7;
  label(lang,shown,shown,shown,y,1,color);
  return true;
}
#else
// Built without the nearest target: none is ever known, nothing is drawn.
uint8_t nearestKind() { return 0; }
bool nearestTexts(Language,char (&)[40],char (&)[48]) { return false; }
void nearestLines(Language,int,int,uint16_t) {}
bool footerNearest(Language,int,uint16_t) { return false; }
#endif
// Rows of text in the alert footer (y 200..233, 34 points high). Letters
// of the built-in font are 7 points high (14 when doubled), so:
//  - a large first line and a small second line: 204..217 and 223..229,
//    4 points free above and below;
//  - three small lines (with the alert timer): 203, 213 and 223.
constexpr int kFooterFirstY=204;   // large first line, no timer
constexpr int kFooterLastY=223;    // last small line: place or timer
// Top of the first line: large without the timer, small with it.
int footerFirstY(bool duration,int scale){
  if(duration)return kFooterLastY-20;
  return scale==2?kFooterFirstY:kFooterFirstY+4;   // small: centred on the large line
}
// Top of the place line: last without the timer, middle with it.
int footerPlaceY(bool duration){return duration?kFooterLastY-10:kFooterLastY;}
// The cause line of the alert footer. Without the duration line it is large
// when it fits. Returns false when the text is so wide that it reaches the
// threat icon on the right (x 203): the icon is then left out.
bool footerCause(Language lang,uint8_t bits,bool duration,uint16_t color) {
  char text[80];
  if(!threatText(lang,bits,text))
    uspmini::copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("ТРИВОГА"),
        MINI_LABEL_LITERAL("ТРЕВОГА"),MINI_LABEL_LITERAL("AIR ALERT")));
  const int room=2*(203-120);   // centred text must end before the icon
  const int scale=duration||uspmini::centeredWidth(text,2)>room?1:2;
  label(lang,text,text,text,footerFirstY(duration,scale),scale,color);
  return uspmini::centeredWidth(text,scale)<=room;
}
// The digits cover the old ones, so nothing is cleared first: a cleared
// place would blink every second. A longer text covers a shorter one, and the
// timer starts again only with a newly drawn footer. So does drawDuration().
void footerDuration(uint32_t seconds,uint8_t threats) {
  const auto p=alarmPalette(threats);
  char value[16];uspmini::formatDuration(value,seconds);
  textAt(value,(240-int(strlen(value))*6)/2,kFooterLastY,1,p.fg,p.card);
}
void alertFooter(Language lang,Alert state,uint8_t bits,bool duration) {
  auto* d=gfxDev();
  const auto p=alarmPalette(bits);
  d->fillRoundRect(8,200,224,34,8,p.card);
  if(miniClient.regionalMode()) {
    // Kinds of targets in the region, when the build reads them (bits!=0).
    if(bits)footerCause(lang,bits,duration,p.fg);
    else regionalWarningLine(lang,footerFirstY(duration,duration?1:2),p.fg,duration?1:2);
    // The nearest target, when one is known, in place of the region name.
    if(!footerNearest(lang,footerPlaceY(duration),p.fg))
      regionalRegionLine(footerPlaceY(duration),p.fg);
    return;
  }
  if(footerCause(lang,bits,duration,p.fg))threatIcon(203,205,bits,p.fg,p.card);
  if(state==Alert::StaleActive)
    labelFlash(lang,MINI_LABEL_LITERAL("КИЇВ - ДАНІ ЗАСТАРІЛІ"),MINI_LABEL_LITERAL("КИЕВ - ДАННЫЕ УСТАРЕЛИ"),MINI_LABEL_LITERAL("KYIV - STALE ALERT"),footerPlaceY(duration),1,p.fg);
  else labelFlash(lang,MINI_LABEL_LITERAL("КИЇВ - В УКРИТТЯ"),MINI_LABEL_LITERAL("КИЕВ - В УКРЫТИЕ"),MINI_LABEL_LITERAL("KYIV - GO TO SHELTER"),footerPlaceY(duration),1,p.fg);
}
const char* kyivCity(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("КИЇВ"),MINI_LABEL_LITERAL("КИЕВ"),MINI_LABEL_LITERAL("KYIV CITY"));
}
// "КИЇВ", or "КИЇВ - ОСТАННЯ 2 ГОД ТОМУ" when an alert ended `agoMinutes`
// minutes ago (-1: none since start-up).
void lastAlertText(Language lang,int agoMinutes,char (&line)[72]) {
  if(agoMinutes<0) {uspmini::copyFlashLabel(line,kyivCity(lang));return;}
  const bool days=agoMinutes>=48*60,hours=agoMinutes>=60;
  const int value=days?agoMinutes/1440:hours?agoMinutes/60:agoMinutes;
  char head[40],unit[24];
  uspmini::copyFlashLabel(head,pick(lang,MINI_LABEL_LITERAL("КИЇВ - ОСТАННЯ"),
      MINI_LABEL_LITERAL("КИЕВ - ПОСЛЕДНЯЯ"),MINI_LABEL_LITERAL("KYIV - LAST")));
  if(days)uspmini::copyFlashLabel(unit,pick(lang,MINI_LABEL_LITERAL("ДН ТОМУ"),
      MINI_LABEL_LITERAL("ДН НАЗАД"),MINI_LABEL_LITERAL("D AGO")));
  else if(hours)uspmini::copyFlashLabel(unit,pick(lang,MINI_LABEL_LITERAL("ГОД ТОМУ"),
      MINI_LABEL_LITERAL("Ч НАЗАД"),MINI_LABEL_LITERAL("H AGO")));
  else uspmini::copyFlashLabel(unit,pick(lang,MINI_LABEL_LITERAL("ХВ ТОМУ"),
      MINI_LABEL_LITERAL("МИН НАЗАД"),MINI_LABEL_LITERAL("MIN AGO")));
  USP_SNPRINTF(line,sizeof(line),"%s %d %s",head,value,unit);
}
// Bottom line of the quiet footer: lastAlertText().
void footerPlace(Language lang,int agoMinutes) {
  char line[72];
  lastAlertText(lang,agoMinutes,line);
  gfxDev()->fillRect(28,kFooterLastY-1,184,9,tile());
  label(lang,line,line,line,kFooterLastY,1,muted());
}
// Changes only when the text of footerPlace() changes.
int footerPlaceKey(int agoMinutes) {
  if(agoMinutes<0)return -1;
  return agoMinutes>=48*60?200000+agoMinutes/1440:agoMinutes>=60?100000+agoMinutes/60:agoMinutes;
}
const char* allClearWord(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("ВІДБІЙ ТРИВОГИ"),MINI_LABEL_LITERAL("ОТБОЙ ТРЕВОГИ"),
              MINI_LABEL_LITERAL("ALL CLEAR"));
}
// How long the last alert was and how many there were today, for example
// "ТРИВАЛА 1:24 - СЬОГОДНІ 3" (hours:minutes).
void allClearText(Language lang,uint32_t lasted,uint8_t today,char (&line)[72]) {
  char length[8],was[24],day[24];
  uspmini::formatLasted(length,lasted);
  uspmini::copyFlashLabel(was,pick(lang,MINI_LABEL_LITERAL("ТРИВАЛА"),
      MINI_LABEL_LITERAL("ДЛИЛАСЬ"),MINI_LABEL_LITERAL("LASTED")));
  uspmini::copyFlashLabel(day,pick(lang,MINI_LABEL_LITERAL("СЬОГОДНІ"),
      MINI_LABEL_LITERAL("СЕГОДНЯ"),MINI_LABEL_LITERAL("TODAY")));
  snprintf_P(line,sizeof(line),PSTR("%s %s - %s %u"),was,length,day,unsigned(today));
}
// Footer for ten minutes after an alert ended: "ВІДБІЙ ТРИВОГИ" in green
// and below it allClearText().
void footerAllClear(Language lang,uint32_t lasted,uint8_t today) {
  auto* d=gfxDev();
  d->fillRoundRect(8,200,224,34,8,tile());
  d->fillCircle(20,kFooterLastY+3,3,C_GREEN);
  const char* title=allClearWord(lang);
  labelFlash(lang,title,title,title,kFooterFirstY,2,C_GREEN);
  char line[72];
  allClearText(lang,lasted,today,line);
  label(lang,line,line,line,kFooterLastY,1,muted());
}
// "КОМЕНДАНТСЬКА ДО 05:00". `until` is the minute of the day when the
// curfew ends.
void curfewText(Language lang,int until,char (&line)[72]) {
  char head[40];
  uspmini::copyFlashLabel(head,pick(lang,MINI_LABEL_LITERAL("КОМЕНДАНТСЬКА ДО"),
      MINI_LABEL_LITERAL("КОМЕНДАНТСКИЙ ДО"),MINI_LABEL_LITERAL("CURFEW UNTIL")));
  snprintf_P(line,sizeof(line),PSTR("%s %02d:%02d"),head,until/60,until%60);
}
// Bottom line of the quiet footer during the curfew: curfewText().
void footerCurfew(Language lang,int until) {
  char line[72];
  curfewText(lang,until,line);
  gfxDev()->fillRect(28,kFooterLastY-1,184,9,tile());
  label(lang,line,line,line,kFooterLastY,1,C_YELLOW);
}
// The words of the quiet footer: no alert is reported, or nothing is known.
const char* quietWord(Language lang,Alert state) {
  return state==Alert::Clear?
      pick(lang,MINI_LABEL_LITERAL("ТРИВОГИ НЕМАЄ"),MINI_LABEL_LITERAL("ТРЕВОГИ НЕТ"),MINI_LABEL_LITERAL("NO ALERT REPORTED")):
      pick(lang,MINI_LABEL_LITERAL("СТАН НЕВІДОМИЙ"),MINI_LABEL_LITERAL("СТАТУС НЕИЗВЕСТЕН"),MINI_LABEL_LITERAL("ALERT UNKNOWN"));
}
// `curfew`: the minute when the curfew ends, -1 when there is none now.
void footer(Language lang,Alert state,uint8_t threats,bool duration,int agoMinutes,int curfew) {
  if(uspmini::alarmVisible(state)){alertFooter(lang,state,threats,duration);return;}
  auto* d=gfxDev();
  d->fillRoundRect(8,200,224,34,8,tile());
  d->fillCircle(20,kFooterLastY+3,3,state==Alert::Clear?C_GREEN:C_YELLOW);
  const char* word=quietWord(lang,state);
  labelFlash(lang,word,word,word,kFooterFirstY,2,state==Alert::Clear?C_GREEN:C_YELLOW);
  if(curfew>=0)footerCurfew(lang,curfew);
  else if(miniClient.regionalMode())regionalRegionLine(kFooterLastY,muted(),28);
  else footerPlace(lang,agoMinutes);
}
// Week day names, Sunday first (as in tm_wday): Ukrainian, Russian, English.
const char kWeekdays[3][7][24] PROGMEM={
  {"Неділя","Понеділок","Вівторок","Середа","Четвер","П’ятниця","Субота"},
  {"Воскресенье","Понедельник","Вторник","Среда","Четверг","Пятница","Суббота"},
  {"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"}};
// Week day and date such as "Четвер, 10.12.2026" into `out` (date as set
// in the web page). With `brief` the week day is short and has no comma:
// "Чт 10.12.2026" (MiniClockWeather.h).
template <size_t N>
void dayAndDate(Language lang,const tm& now,uint8_t format,bool brief,char (&out)[N]) {
  char day[24],date[16];
  const int row=lang==Language::Uk?0:lang==Language::Ru?1:2;
  const unsigned wday=unsigned(now.tm_wday)%7;
  strncpy_P(day,brief?uspmini::kShortWeekdays[row][wday]:kWeekdays[row][wday],sizeof(day));
  day[sizeof(day)-1]=0;
  uspmini::formatDate(date,format,unsigned(now.tm_mday),
      unsigned(now.tm_mon+1),unsigned(now.tm_year+1900));
  snprintf(out,N,brief?"%s %s":"%s, %s",day,date);
}
// Small weather picture of the clock screen's date line, 16 x 16 points
// with its top-left corner at (x, y): the sun in yellow, the others in
// the cloud colour of the weather screen. Nothing for an unknown weather.
void clockWeatherIcon(int x,int y,uspmini::Condition icon) {
  using namespace uspmini;
  if(icon==Condition::Unknown)return;
  const uint16_t color=gfxTint(icon==Condition::Clear?0xFE25:0xBDDF);
  for(int row=0;row<kClockIconSize;++row) {
    const uint16_t bits=clockIconRow(icon,row);   // a safe read from flash memory
    for(int col=0;col<kClockIconSize;++col)
      if(bits&(0x8000u>>col))gfxDev()->drawPixel(x+col,y+row,color);
  }
}
// Date line with the weather of the main place, centred:
// "Чт 10.12.2026", a small weather picture, "-3°C" (MiniClockWeather.h).
void dateWeatherLine(Language lang,const tm& now,int y,uint8_t format,
                     const uspmini::ClockWeather& weather,uint16_t color,uint16_t bg) {
  using namespace uspmini;
  char date[40],degrees[12];
  dayAndDate(lang,now,format,true,date);
  clockDegreesText(degrees,weather.degrees);
  const int room=clockIconRoom(weather.icon);
  int x=(240-smoothWidth(kSmoothText,date)-room-smoothWidth(kSmoothText,degrees))/2;
  x=smoothText(kSmoothText,date,x,y,color,bg);
  // The picture stands in the middle of the rows of the letters.
  clockWeatherIcon(x+kClockIconBefore,y+(kSmoothText.lineHeight-kClockIconSize)/2,weather.icon);
  smoothText(kSmoothText,degrees,x+room,y,color,bg);
}
// Shown in place of the date while the time is not known yet.
const char* noTimeWord(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("ЧАС НЕВІДОМИЙ"),MINI_LABEL_LITERAL("ВРЕМЯ НЕИЗВЕСТНО"),MINI_LABEL_LITERAL("TIME NOT SYNCED"));
}
// "Четвер, 10.12.2026", or a warning while the time is not known yet.
// With the weather of the main place the line is shorter and shows it
// (dateWeatherLine()).
void dateLine(Language lang,const tm& now,bool valid,int y,uint8_t format,
              const uspmini::ClockWeather& weather,uint16_t color,uint16_t bg) {
  char line[48];
  if(!valid) {
    uspmini::copyFlashLabel(line,noTimeWord(lang));
    fitCentered(line,y,C_YELLOW,bg);
    return;
  }
  if(weather.shown){dateWeatherLine(lang,now,y,format,weather,color,bg);return;}
  dayAndDate(lang,now,format,false,line);
  fitCentered(line,y,color,bg);
}
void clockFace(Page page,const tm& now,bool valid,uint16_t bg,bool repaint,int previous,uint8_t format) {
  const int second=valid?now.tm_hour*3600+now.tm_min*60+now.tm_sec:-1;
  char hm[6]="--:--",ss[4]=":--";
  if(valid) {
    uspmini::writeClockParts(hm,ss,now);
  }
  int main=page==Page::Alert?3:2;
  int tail=main==3?2:1;
  const int baseline=page==Page::Alert?46:48;
  const auto p=uspmini::clockLayout(format,main,tail,baseline);
  const bool minuteChanged=repaint || previous<0 || second<0 || previous/60!=second/60;
  if(minuteChanged)textAt(hm,p.x,p.y,p.mainSize,ink(),bg);
  if(format!=0)textAt(ss,p.x+30*p.mainSize,baseline-8*p.tailSize,p.tailSize,ink(),bg);
}
// Shown instead of the weather: "stale" when the place had a forecast
// before (`seen`), "no data" when it never had one.
const char* unavailableWord(Language lang,bool seen) {
  return seen?
      pick(lang,MINI_LABEL_LITERAL("ПОГОДА ЗАСТАРІЛА"),MINI_LABEL_LITERAL("ПОГОДА УСТАРЕЛА"),MINI_LABEL_LITERAL("WEATHER STALE")):
      pick(lang,MINI_LABEL_LITERAL("ПОГОДА НЕДОСТУПНА"),MINI_LABEL_LITERAL("ПОГОДА НЕДОСТУПНА"),MINI_LABEL_LITERAL("WEATHER: NO DATA"));
}
void unavailable(Language lang,int y,bool seen) {
  const char* word=unavailableWord(lang,seen);
  labelFlash(lang,word,word,word,y,2,seen?C_YELLOW:muted());
}
// Layout of the clock screen: roomier when no second clock is set. On 1
// January the greeting takes the place of the second clock.
const uspmini::TimeLayout& timeLayout(const ClockSettings& clock,uspmini::NewYear newYear) {
  const bool second=clock.clock2Posix[0]&&newYear!=uspmini::NewYear::Day;
  return second?uspmini::kTimeWithSecondClock:uspmini::kTimeAlone;
}
// Top of a text cell that puts the letters of `font` around row `mid`.
int topFor(const SmoothFont& font,int mid) {
  return mid-(font.inkTop+font.inkBottom)/2;
}
// Colour of one part of the clock screen: the owner's colour, when one is
// set and easy to read on `bg`, otherwise the usual colour (USP-072/075).
uint16_t clockInk(const ClockSettings& clock,uspmini::ClockRole role,uint16_t bg) {
  using uspmini::ClockRole;
  const uint16_t usual=role==ClockRole::Seconds||role==ClockRole::City?muted():
                       role==ClockRole::SecondClock?accent():ink();
  const uint32_t own=clock.miniClockColors[int(role)];
  if(own==uspmini::kNoOwnColor)return usual;
  // The check uses the colours as the panel shows them (colour gains).
  const uint16_t color=gfxTint(uspmini::rgb565(own));
  return uspmini::readable(color,bg,uspmini::largeRole(role))?color:usual;
}
// Colours of the clock digits.
struct ClockInks {
  uint16_t digits,colon,seconds;
};
ClockInks clockInks(const ClockSettings& clock,uint16_t bg) {
  using uspmini::ClockRole;
  return {clockInk(clock,ClockRole::Digits,bg),clockInk(clock,ClockRole::Colon,bg),
          clockInk(clock,ClockRole::Seconds,bg)};
}
// Draw a time such as "15:47" or ":32" from x: each ":" in the colour
// `colon`, the digits in `digits`. Returns the x after the text.
int clockText(const SmoothFont& font,const char* text,int x,int top,
              uint16_t digits,uint16_t colon,uint16_t bg) {
  if(digits==colon)return uspmini::smoothText(font,text,x,top,digits,bg);   // one call is quicker
  char one[2]={0,0};
  for(;*text;text++) {
    one[0]=*text;
    x=uspmini::smoothText(font,one,x,top,*text==':'?colon:digits,bg);
  }
  return x;
}
// Large clock of the clock screen in the smooth fonts. Time format 0:
// "15:47"; 1: "15:47:32" (one size); 2: "15:47" and a smaller ":32", where
// the web page puts it (miniSecondsPosition): as before (on the right, or
// under a larger clock) or on the right, upper or lower.
// "HH:MM" is drawn only when the minute changed (or on a full repaint).
void timeFace(const tm& now,bool valid,uint16_t bg,bool minuteChanged,const ClockSettings& clock,
              const uspmini::TimeLayout& at) {
  using namespace uspmini;
  char hm[6]="--:--",ss[4]=":--";
  if(valid) {
    uspmini::writeClockParts(hm,ss,now);
  }
  const ClockInks k=clockInks(clock,bg);
  const uint8_t format=timeFormat(clock);
  if(format==1) {
    // All ten digits have the same advance, so :SS stays in its cells.
    const int width=smoothWidth(kSmoothBig,hm);
    const int x=(240-width-smoothWidth(kSmoothBig,ss))/2;
    if(minuteChanged)clockText(kSmoothBig,hm,x,at.longClockTop,k.digits,k.colon,bg);
    clockText(kSmoothBig,ss,x+width,at.longClockTop,k.seconds,k.colon,bg);
    return;
  }
  const auto where=format==2?SecondsPosition(clock.miniSecondsPosition):SecondsPosition::Usual;
  const ClockPlace p=clockPlace(at,where);
  const SmoothFont& font=p.huge?kSmoothHuge:kSmoothClock;
  const int width=smoothWidth(font,hm);
  if(p.huge) {
    // A larger HH:MM fills the width, so the seconds go under it.
    if(minuteChanged)clockText(font,hm,(240-width)/2,p.clockTop,k.digits,k.colon,bg);
    if(format==2)clockText(kSmoothMid,ss,(240-smoothWidth(kSmoothMid,ss))/2,p.secondsTop,
                           k.seconds,k.colon,bg);
    return;
  }
  const int x=(240-width-(format==2?smoothWidth(kSmoothMid,ss):0))/2;
  if(minuteChanged)clockText(font,hm,x,p.clockTop,k.digits,k.colon,bg);
  if(format==2)clockText(kSmoothMid,ss,x+width,p.secondsTop,k.seconds,k.colon,bg);
}
const SmoothFont& flipFont(uspmini::FlipDigits digits) {
  using uspmini::FlipDigits;
  return digits==FlipDigits::Huge?kSmoothHuge:digits==FlipDigits::Clock?kSmoothClock:kSmoothBig;
}
// Digits `text` in the middle of flip card number `card` (from 0), with the
// gap between the halves of the card. With `was` the card turns from those
// digits: picture `step` of the turn is drawn.
void flipDigits(const uspmini::FlipLayout& at,int card,const char* text,
                const uspmini::FlipColors& colors,const char* was=nullptr,uint8_t step=0) {
  using namespace uspmini;
  const SmoothFont& font=flipFont(at.digits);
  const int x=at.x+card*(at.width+at.gap),mid=at.top+at.height/2;
  const int textX=x+(at.width-smoothWidth(font,text))/2,top=topFor(font,mid);
  smoothFlip(font,was?was:text,text,textX,top,was?flipStep(step):kFlipStill,colors);
}
// The next picture of the cards that turn: only a card whose digits change.
// The last picture is the standing digits.
void flipTurn(const uspmini::FlipLayout& at,const char* hours,const char* minutes,
              const uspmini::FlipColors& colors,uspmini::FlipMotion& motion) {
  using namespace uspmini;
  const uint8_t step=motion.due(millis());
  if(step==FlipMotion::kNone)return;
  char was[2][3];
  writeClockPair(was[0],motion.from()/60);
  writeClockPair(was[1],motion.from()%60);
  const char* const now[2]={hours,minutes};
  for(int card=0;card<2;++card)
    if(strcmp(was[card],now[card]))
      flipDigits(at,card,now[card],colors,step<kFlipSteps?was[card]:nullptr,step);
}
// Large clock on flip cards (MiniFlipClock.h), in place of timeFace(). The
// empty cards are drawn only on a full repaint, "HH:MM" also when the
// minute changed or while the cards turn, the seconds every second.
void flipFace(const tm& now,bool valid,uint16_t bg,bool repaint,bool minuteChanged,bool secondChanged,
              const ClockSettings& clock,const uspmini::TimeLayout& place,uspmini::FlipMotion& motion) {
  using namespace uspmini;
  const uint8_t format=timeFormat(clock);
  const FlipLayout at=flipLayout(place.large,format);
  const uint16_t tile=smoothMix(ink(),bg,kFlipTileLevel);
  char hm[6]="--:--",ss[4]=":--";
  if(valid)writeClockParts(hm,ss,now);
  hm[2]=0;   // two texts: the hours and the minutes
  if(repaint) {
    const int half=(at.height-kFlipHinge)/2;
    for(int i=0;i<at.cards;++i) {
      const int x=at.x+i*(at.width+at.gap);
      gfxDev()->fillRoundRect(x,at.top,at.width,half,kFlipRadius,tile);
      gfxDev()->fillRoundRect(x,at.top+half+kFlipHinge,at.width,half,kFlipRadius,tile);
    }
  }
  const FlipColors colors={clockInk(clock,ClockRole::Digits,tile),tile,bg};
  if(motion.on())flipTurn(at,hm,hm+3,colors,motion);
  else if(minuteChanged) {
    flipDigits(at,0,hm,colors);
    flipDigits(at,1,hm+3,colors);
  }
  if(!secondChanged&&!repaint)return;
  if(at.cards==3)flipDigits(at,2,ss+1,{clockInk(clock,ClockRole::Seconds,tile),tile,bg});
  else if(format==2)smoothText(kSmoothMid,ss+1,at.secondsX,at.secondsTop,
                               clockInk(clock,ClockRole::Seconds,bg),bg);
}
// Main city name. In the larger layout it uses the largest font it fits
// in (24, 17 or 13 px), otherwise the 13 px font. A name too long even for
// the small font is cut.
void cityLine(const char* name,const uspmini::TimeLayout& at,uint16_t color,uint16_t bg) {
  using namespace uspmini;
  const int mid=at.cityMid;
  if(at.large) {
    const SmoothFont* const fonts[]={&kSmoothCity,&kSmoothText};
    for(const SmoothFont* font:fonts) {
      const int width=smoothWidth(*font,name);
      if(width>228)continue;
      smoothText(*font,name,(240-width)/2,topFor(*font,mid),color,bg);
      return;
    }
  }
  char shown[sizeof(ClockSettings::weatherName)];
  const int width=fitText(kSmoothSmall,name,shown,at.large?228:200);
  smoothText(kSmoothSmall,shown,(240-width)/2,topFor(kSmoothSmall,mid),color,bg);
}
// Weather for the date line of the clock screen right now: of the main
// place while its forecast is fresh, otherwise none (MiniClockWeather.h).
uspmini::ClockWeather clockWeatherNow() {
#if USP_MINI_CLOCK_WEATHER
  const uspmini::Weather& w=miniClient.weather();
  return uspmini::clockWeather(miniClient.weatherFresh(),w.temp,w.code);
#else
  return {};
#endif
}
// Week day and date of the clock screen, with the weather `weather`
// (see clockWeatherNow()). The row is cleared first, so a shorter line
// leaves nothing of the longer one.
void drawClockDate(Language lang,const ClockSettings& clock,const tm& now,bool valid,
                   const uspmini::ClockWeather& weather,uint16_t bg,uspmini::NewYear newYear) {
  const int top=timeLayout(clock,newYear).dateTop;
  gfxDev()->fillRect(kScreenEdge,top,240-2*kScreenEdge,kSmoothText.lineHeight,bg);
  dateLine(lang,now,valid,top,clock.miniDateFormat,weather,
           clockInk(clock,uspmini::ClockRole::Date,bg),bg);
}
// Static parts of the clock screen: main city name, line and date. The New
// Year look (MiniNewYear.h) takes the place of the city name and the line;
// with the fireworks there is no date either.
void drawTime(Language lang,const ClockSettings& clock,const tm& now,bool valid,uint16_t bg,
              uspmini::NewYear newYear) {
  const uspmini::TimeLayout& at=timeLayout(clock,newYear);
  if(USP_MINI_NEW_YEAR&&newYear!=uspmini::NewYear::Off) {
    uspmini::drawNewYear(lang,newYear,now,at,bg);
    if(newYear==uspmini::NewYear::Fireworks)return;
  } else {
    char name[sizeof(clock.weatherName)];
    placeName(lang,clock,name);
    cityLine(name,at,clockInk(clock,uspmini::ClockRole::City,bg),bg);
    gfxDev()->drawFastHLine(32,at.ruleY,176,tile());
  }
  drawClockDate(lang,clock,now,valid,clockWeatherNow(),bg,newYear);
}
// Time of the second clock, such as "21:47 +1" (see drawSecondClock()).
void secondClockTime(const ClockSettings& clock,const tm& home,bool valid,char (&time)[12]) {
  strlcpy(time,"--:--",sizeof(time));
  tm there{};
  if(!valid||!clockNowIn(clock.clock2Posix,there))return;
  const int day=uspmini::dayShift(home,there);   // -2..+2, see MiniWorldClock.h
  char mark[8]="";
  if(day)USP_SNPRINTF(mark,sizeof(mark)," %+d",day);
  USP_SNPRINTF(time,sizeof(time),"%02u:%02u%s",unsigned(there.tm_hour)%24,
           unsigned(there.tm_min)%60,mark);
}
// Second clock under the date: a small city name and its time, such as
// "ПЕКІН 21:47 +1". "+1" or "-1" means that city already has the next (or
// still has the previous) day; "+2" or "-2" two days. Drawn on a full repaint and then once a minute.
void drawSecondClock(const ClockSettings& clock,const tm& home,bool valid,uint16_t bg) {
  using namespace uspmini;
  gfxDev()->fillRect(kScreenEdge,kTimeSecondClearY,240-2*kScreenEdge,kTimeSecondClearHeight,bg);
  char name[sizeof(clock.clock2Label)],time[12];
  const int nameWidth=fitText(kSmoothSmall,clock.clock2Label,name,100);
  secondClockTime(clock,home,valid,time);
  const int gap=name[0]?8:0;
  int x=(240-nameWidth-gap-smoothWidth(kSmoothMid,time))/2;
  x=smoothText(kSmoothSmall,name,x,kTimeSecondLabelTop,clockInk(clock,ClockRole::City,bg),bg)+gap;
  smoothText(kSmoothMid,time,x,kTimeSecondTimeTop,clockInk(clock,ClockRole::SecondClock,bg),bg);
}
// Panel address, small, in the top left corner. When GitHub has a newer
// firmware of this build (`update`, such as "0.4.2"), an up arrow and that
// version follow the address: "IP: 192.168.1.50 ↑0.4.2". When a long
// address and a long version do not fit before the status dots, only the
// arrow is shown (the version is in the web page).
void drawPanelIP(uint32_t ip,const char* update,uint16_t bg) {
  using namespace uspmini;
  constexpr int kCharWidth=6;   // built-in font, size 1
  char line[20];formatPanelIP(ip,line);
  gfxDev()->fillRect(kScreenEdge,kPanelIPClearY,kPanelIPClearWidth-kScreenEdge,kPanelIPClearHeight,bg);
  textAt(line,kPanelIPX,kPanelIPY,1,muted(),bg);
  if(!update[0])return;
  char mark[kUpdateVersionMax+1];
  USP_SNPRINTF(mark,sizeof(mark),"\x18%s",update);   // character 0x18 is an up arrow
  const int x=kPanelIPX+kCharWidth*int(strlen(line)+1);
  if(x+kCharWidth*int(strlen(mark))>kPanelIPClearWidth)mark[1]=0;   // the arrow alone
  textAt(mark,x,kPanelIPY,1,accent(),bg);
}
// Text in the middle of a forecast card that starts at `x` and is `width`
// points wide. A text too wide for `size` gets a smaller size (each letter
// of the built-in font is 6 points wide at size 1).
void cardText(const char* text,int x,int width,int y,int size,uint16_t color) {
  const int room=width-4;   // at least 2 points free on each side
  const int letters=int(strlen(text));
  while(size>1&&letters*6*size>room)--size;
  textAt(text,x+(width-letters*6*size)/2,y,size,color,tile());
}
// Forecast in cards at y 140..196 that share the width of the screen, each
// one with the date, the day temperature (large) and the night temperature
// (smaller). In the narrow cards of 5 days both temperatures have the
// smaller size, and their colours tell them apart.
void drawForecast(const uspmini::Weather& w) {
  const int count=w.forecastDays;
  if(count==0)return;
  constexpr int kGap=4;                          // between two cards
  const int width=(224+kGap)/count-kGap;         // 110, 72 or 41 points
  const int left=(240+kGap-(width+kGap)*count)/2;
  const int highSize=count==uspmini::kForecastDaysMax?2:3;
  for(int i=0;i<count;++i) {
    const int x=left+(width+kGap)*i;
    gfxDev()->fillRoundRect(x,140,width,57,6,tile());
    cardText(w.days[i].date,x,width,144,1,muted());
    char v[16];
    USP_SNPRINTF(v,sizeof(v),"%+d",uspmini::shownDegrees(w.days[i].high));
    cardText(v,x,width,155,highSize,ink());
    USP_SNPRINTF(v,sizeof(v),"%+d",uspmini::shownDegrees(w.days[i].low));
    cardText(v,x,width,179,2,accent());
  }
}
// Rows of the weather screen: `top` of the picture and the temperature,
// the `headline` under them, the first row of the `details`, the `step`
// between their rows and the size of their letters (`scale`).
// Small numbers on purpose: the three sets then need no table in RAM.
struct WeatherRows { uint8_t top,headline,details,step,scale; };
// The screen has three looks. With the forecast cards the details are
// small. Without the cards they are large: up to three rows, or four rows
// that start higher and stand closer together (`lines` is their number).
WeatherRows weatherRows(bool forecast,int lines) {
  if(forecast)return {54,94,115,13,1};
  return lines>3?WeatherRows{54,102,122,20,2}:WeatherRows{61,112,137,22,2};
}
// Text of one line of the weather details: the word in the chosen
// language (kept in flash), then the value.
template <size_t N>
void detailText(char (&out)[N],Language lang,const char* uk,const char* ru,
                const char* en,const char* value) {
  char word[32];
  uspmini::copyFlashLabel(word,pick(lang,uk,ru,en));
  snprintf_P(out,N,PSTR("%s %s"),word,value);
}
// Word for the air on the screen, by the step of the European index.
const char* airWord(Language lang,uspmini::AirLevel level) {
  using uspmini::AirLevel;
  switch(level) {
    case AirLevel::Good:
      return pick(lang,MINI_LABEL_LITERAL("ДОБРЕ"),MINI_LABEL_LITERAL("ХОРОШИЙ"),MINI_LABEL_LITERAL("GOOD"));
    case AirLevel::Fair:
      return pick(lang,MINI_LABEL_LITERAL("НОРМАЛЬНЕ"),MINI_LABEL_LITERAL("НОРМАЛЬНЫЙ"),MINI_LABEL_LITERAL("FAIR"));
    case AirLevel::Moderate:
      return pick(lang,MINI_LABEL_LITERAL("СЕРЕДНЄ"),MINI_LABEL_LITERAL("СРЕДНИЙ"),MINI_LABEL_LITERAL("MODERATE"));
    case AirLevel::Poor:
      return pick(lang,MINI_LABEL_LITERAL("ПОГАНЕ"),MINI_LABEL_LITERAL("ПЛОХОЙ"),MINI_LABEL_LITERAL("POOR"));
    case AirLevel::VeryPoor:
      return pick(lang,MINI_LABEL_LITERAL("ШКІДЛИВЕ"),MINI_LABEL_LITERAL("ВРЕДНЫЙ"),MINI_LABEL_LITERAL("VERY POOR"));
    default:
      return pick(lang,MINI_LABEL_LITERAL("НЕБЕЗПЕЧНЕ"),MINI_LABEL_LITERAL("ОПАСНЫЙ"),MINI_LABEL_LITERAL("HAZARDOUS"));
  }
}
// Colour of the air word: the colour of the other details while the air is
// good or fair (and on an alert background, where another colour would be
// hard to read), then yellow, orange and red.
uint16_t airInk(uspmini::AirLevel level,uint16_t usual) {
  using uspmini::AirLevel;
  if(s_alarmScreen||level<=AirLevel::Fair)return usual;
  if(level==AirLevel::Moderate)return gfxTint(0xFE40);
  return level==AirLevel::Poor?gfxTint(0xFC60):C_RED;
}
// Air quality on one centred line: `before` (the start of the line, may be
// empty) and "ПОВІТРЯ:" in `color`, then the word for the air in its own
// colour. Old values (MiniClient::airOld()) stay on the line: the word then
// has the colour of the line and a question mark after it.
void airDetail(Language lang,const uspmini::Air& air,const char* before,
               int y,int scale,uint16_t color) {
  const auto level=uspmini::airLevel(air.index);
  char label[24],left[72],word[24];
  uspmini::copyFlashLabel(label,pick(lang,MINI_LABEL_LITERAL("ПОВІТРЯ:"),
      MINI_LABEL_LITERAL("ВОЗДУХ:"),MINI_LABEL_LITERAL("AIR:")));
  snprintf_P(left,sizeof(left),PSTR("%s%s "),before,label);
  uspmini::copyFlashLabel(word,airWord(lang,level));
  const bool old=miniClient.airOld();
  if(old)strlcat(word,"?",sizeof(word));
  const int leftWide=int(uspmini::glyphCount(left))*6*scale;
  const int x=(240-leftWide-uspmini::centeredWidth(word,scale))/2;
  miniUaText(left,x,y,scale,color);
  miniUaText(word,x+leftWide,y,scale,old?color:airInk(level,color));
}
// Texts of the lines under the weather: "ВІДЧУВАЄТЬСЯ +2°C", "ВОЛОГІСТЬ:
// 78%" and "ВІТЕР: 5 М/С" (each one stands on its own, so the word is in
// its base form). A line stays empty when the owner switched it off
// (`lines`, bits uspmini::kWeatherFeels and so on) or its value is not known.
struct WeatherTexts { char feels[48],humidity[40],wind[32]; };
void weatherTexts(Language lang,const uspmini::Weather& w,uint8_t lines,WeatherTexts& out) {
  char value[16],unit[8];
  out.feels[0]=out.humidity[0]=out.wind[0]=0;
  if(lines&uspmini::kWeatherFeels) {
    snprintf_P(value,sizeof(value),PSTR("%+d°C"),uspmini::shownDegrees(w.feels));
    detailText(out.feels,lang,MINI_LABEL_LITERAL("ВІДЧУВАЄТЬСЯ"),MINI_LABEL_LITERAL("ОЩУЩАЕТСЯ"),
        MINI_LABEL_LITERAL("FEELS LIKE"),value);
  }
  if(lines&uspmini::kWeatherHumidity) {
    snprintf_P(value,sizeof(value),PSTR("%d%%"),uspmini::wholeNumber(w.humidity));
    detailText(out.humidity,lang,MINI_LABEL_LITERAL("ВОЛОГІСТЬ:"),MINI_LABEL_LITERAL("ВЛАЖНОСТЬ:"),
        MINI_LABEL_LITERAL("HUMIDITY:"),value);
  }
  if((lines&uspmini::kWeatherWind)&&w.wind>=0) {
    uspmini::copyFlashLabel(unit,lang==Language::En?MINI_LABEL_LITERAL("M/S"):MINI_LABEL_LITERAL("М/С"));
    snprintf_P(value,sizeof(value),PSTR("%d %s"),uspmini::wholeNumber(w.wind),unit);
    detailText(out.wind,lang,MINI_LABEL_LITERAL("ВІТЕР:"),MINI_LABEL_LITERAL("ВЕТЕР:"),
        MINI_LABEL_LITERAL("WIND:"),value);
  }
}
// How many lines the details take when each one stands on its own.
int weatherLineCount(const WeatherTexts& t,bool air) {
  return (t.feels[0]!=0)+(t.humidity[0]!=0)+(t.wind[0]!=0)+(air?1:0);
}
// Small letters above the forecast cards: two lines. The air follows the
// feels-like temperature, the wind follows the humidity. A line with
// nothing to show is left out and the next one moves up.
void weatherDetailsSmall(Language lang,const WeatherTexts& t,const uspmini::Air* air,
                         const WeatherRows& rows,uint16_t color) {
  int y=rows.details;
  char line[84];
  if(air) {
    // Two spaces between the temperature and the air, none without it.
    snprintf_P(line,sizeof(line),PSTR("%s%*s"),t.feels,t.feels[0]?2:0,"");
    airDetail(lang,*air,line,y,rows.scale,color);
  } else if(t.feels[0]) {
    miniUaCentered(t.feels,y,rows.scale,color);
  }
  if(air||t.feels[0])y+=rows.step;
  snprintf_P(line,sizeof(line),PSTR("%s%*s%s"),t.humidity,t.humidity[0]&&t.wind[0]?2:0,"",t.wind);
  if(line[0])miniUaCentered(line,y,rows.scale,color);
}
// Large letters: every line on its own. `count` lines (fewer than three)
// stand in the middle of the room that three lines take.
void weatherDetailsLarge(Language lang,const WeatherTexts& t,const uspmini::Air* air,
                         const WeatherRows& rows,int count,uint16_t color) {
  int y=rows.details+(count<3?(3-count)*rows.step/2:0);
  for(const char* line:{t.feels,t.humidity,t.wind}) {
    if(!line[0])continue;
    miniUaCentered(line,y,rows.scale,color);
    y+=rows.step;
  }
  if(air)airDetail(lang,*air,"",y,rows.scale,color);
}
// Roads and pavements can be icy.
const char* icyWord(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("ОЖЕЛЕДИЦЯ"),MINI_LABEL_LITERAL("ГОЛОЛЕДИЦА"),MINI_LABEL_LITERAL("ICY ROADS"));
}
// The weather in one word ("ДОЩ"), or a warning in yellow when roads and
// pavements can be icy and the owner left the warning on (`warnIce`).
// Weather that is old (`stale`) keeps its numbers on the screen; this line
// then says "ПОГОДА ЗАСТАРІЛА" in yellow instead.
void weatherHeadline(Language lang,const uspmini::Weather& w,bool warnIce,int y,
                     bool stale) {
  if(stale){unavailable(lang,y,true);return;}
  if(!warnIce||!uspmini::iceRisk(w)){conditionLine(lang,w.code,y);return;}
  const char* word=icyWord(lang);
  labelFlash(lang,word,word,word,y,2,gfxTint(0xFE40));
}
// A place without a name is shown by its coordinates, such as "50.450, 30.523".
void coordinatesText(char* out,size_t size,float lat,float lon) {
  char north[uspmini::kCoordinateSize],east[uspmini::kCoordinateSize];
  uspmini::formatDecimal(north,sizeof(north),lat,3);
  uspmini::formatDecimal(east,sizeof(east),lon,3);
  USP_SNPRINTF(out,size,"%s, %s",north,east);
}
// Place name at the top left of a weather screen (the coordinates `lat`,
// `lon` when the place has no name), leaving room for the status dots on
// the right. `name` may be changed.
void weatherTitle(char (&name)[sizeof(ClockSettings::weatherName)],float lat,float lon,uint16_t bg) {
  using namespace uspmini;
  if(!name[0])coordinatesText(name,sizeof(name),lat,lon);
  fitText(kSmoothText,name,name,kStatusDotX-kStatusDotR-16);
  smoothText(kSmoothText,name,kPanelIPX,2,ink(),bg);
}
// A small sun on the horizon, 22 x 12 pixels: half a disc with five rays
// above a line. `x` is its left edge, `horizon` the row of the line.
void sunHorizonIcon(int x,int horizon,uint16_t bg) {
  auto* d=gfxDev();
  const uint16_t sun=gfxTint(0xFE25);    // the same yellow as the weather sun
  const int cx=x+11;
  d->fillCircle(cx,horizon,5,sun);
  d->fillRect(x,horizon+1,22,6,bg);      // hide the half below the horizon
  // Rays from the left to the right: low, high, up, high, low. Each is
  // {x, y} of its inner end and of its outer end, from the disc's centre.
  static const int8_t rays[5][4]={{-7,-2,-10,-3},{-5,-5,-7,-7},{0,-7,0,-10},
                                  {5,-5,7,-7},{7,-2,10,-3}};
  for(const auto& r:rays)d->drawLine(cx+r[0],horizon+r[1],cx+r[2],horizon+r[3],sun);
  d->drawFastHLine(x,horizon,22,sun);
}
// Today's sunrise and sunset under the place name: a sun on the horizon,
// then "↑07:49", and again for "↓15:55" (the built-in font has both
// arrows, 0x18 and 0x19). Worked out on the panel from the place's
// coordinates, so it needs no download. Not shown without a place, before
// the clock is set, or on a polar day or night.
void drawSunTimes(const ClockSettings& place,uint16_t bg) {
  SunTimes sun;
  if(!clockSunToday(place,sun)||sun.kind!=SUN_NORMAL)return;
  constexpr int kScale=2,kTop=30;          // text row between title and temperature
  constexpr int kIcon=24,kText=6*6*kScale,kGap=16;   // icon, "↑07:49", space between
  const int16_t times[]={sun.rise,sun.set};
  int x=(240-2*(kIcon+kText)-kGap)/2;
  for(int i=0;i<2;++i) {
    char part[12];   // 6 characters; room so the compiler sees no cut
    USP_SNPRINTF(part,sizeof(part),"%c%02d:%02d",i?0x19:0x18,times[i]/60,times[i]%60);
    sunHorizonIcon(x,kTop+13,bg);
    textAt(part,x+kIcon,kTop,kScale,accent(),bg);
    x+=kIcon+kText+kGap;
  }
}
// The weather itself, under the title: picture, temperature, the chosen
// `lines` (ClockSettings::miniWeatherLines), the air quality line when
// `air` is given, and the forecast. Both weather screens draw it. Old
// weather (`stale`) is drawn too, with a grey temperature and the words
// "ПОГОДА ЗАСТАРІЛА".
void drawWeatherBody(Language lang,const uspmini::Weather& w,const uspmini::Air* air,
                     uint8_t lines,bool stale,uint16_t bg) {
  const bool forecast=w.forecastDays!=0;
  WeatherTexts texts;
  weatherTexts(lang,w,lines,texts);
  const int count=weatherLineCount(texts,air!=nullptr);
  const WeatherRows rows=weatherRows(forecast,count);
  weatherIcon(20,rows.top,w.code,!stale,bg);
  // "+5°C": the built-in font has no degree sign, the small table has one.
  char line[24];
  snprintf_P(line,sizeof(line),PSTR("%+d°C"),uspmini::shownDegrees(w.temp));
  miniUaText(line,76,rows.top,forecast?4:5,stale?muted():ink());
  weatherHeadline(lang,w,lines&uspmini::kWeatherIce,rows.headline,stale);
  const uint16_t color=s_alarmScreen?ink():muted();
  if(!forecast){weatherDetailsLarge(lang,texts,air,rows,count,color);return;}
  weatherDetailsSmall(lang,texts,air,rows,color);
  drawForecast(w);
}
// Weather screen of the main place.
void drawWeather(Language lang,const ClockSettings& place,bool fresh,uint16_t bg) {
  char name[sizeof(place.weatherName)];
  placeName(lang,place,name);
  weatherTitle(name,place.lat,place.lon,bg);
  drawSunTimes(place,bg);
  if(!miniClient.weatherSeen()){unavailable(lang,97,false);return;}
  drawWeatherBody(lang,miniClient.weather(),miniClient.air(),place.miniWeatherLines,
                  !fresh,bg);
}
// Weather screen of the second place: the same look and the same chosen
// lines. It has no sunrise and sunset (the panel's clock runs in the time
// zone of the main place) and no air quality line.
void drawWeather2(Language lang,const ClockSettings& place,bool fresh,uint16_t bg) {
  char name[sizeof(place.weather2Name)];
  shownName(lang,-1,place.weather2Name,name);
  weatherTitle(name,place.weather2Lat,place.weather2Lon,bg);
  const uspmini::SecondWeather* second=miniClient.weather2();
  if(!second||!second->seen){unavailable(lang,97,false);return;}
  drawWeatherBody(lang,second->data,nullptr,place.miniWeatherLines,!fresh,bg);
}
// Compact weather picture (40 x 40, left edge `x`, top `y`) with the
// temperature to its right in letters of `scale` (3 or 2), or the
// "no data" text when this city has no weather yet. Old weather (not
// `fresh`) stays, with a grey temperature. Each city shows its own state.
void compactWeather(Language lang,const uspmini::Weather* w,bool fresh,bool seen,
                    int x,int y,int scale,uint16_t bg) {
  if(!seen||!w){unavailable(lang,y+12,false);return;}
  weatherIcon(x,y,w->code,fresh,bg);
  char value[24];
  snprintf_P(value,sizeof(value),PSTR("%+d°C"),uspmini::shownDegrees(w->temp));
  miniUaText(value,x+(scale==3?56:46),y+(scale==3?4:12),scale,fresh?ink():muted());
}
// Place name of the second city, cut to `room` pixels, 21 rows high.
void compactPlaceName(const char* name,int y,int room,uint16_t bg) {
  char fitted[sizeof(ClockSettings::weatherName)];
  fitText(kSmoothText,name,fitted,room);
  uspmini::smoothText(kSmoothText,fitted,8,y,ink(),bg);
}
// Feels-like, humidity and wind of one city on one row at `y`, in letters
// of `scale` (2: 16 rows high, 1: 8 rows), each only when the owner left
// its line on. One short text at a time, so the stack stays small.
void compactWeatherDetails(Language lang,const uspmini::Weather& w,uint8_t lines,
                           int y,int scale) {
  char value[36];
  if(lines&uspmini::kWeatherFeels) {
    snprintf_P(value,sizeof(value),PSTR("~%+d°C"),uspmini::shownDegrees(w.feels));
    miniUaText(value,8,y,scale,ink());
  }
  if(lines&uspmini::kWeatherHumidity) {
    snprintf_P(value,sizeof(value),PSTR("%d%%"),uspmini::wholeNumber(w.humidity));
    miniUaText(value,88,y,scale,ink());
  }
  if((lines&uspmini::kWeatherWind)&&w.wind>=0) {
    // The same unit as on the separate weather screen.
    snprintf_P(value,sizeof(value),lang==Language::En?PSTR("%d M/S"):PSTR("%d М/С"),uspmini::wholeNumber(w.wind));
    miniUaText(value,156,y,scale,ink());
  }
}
// One-line high/low forecast for the primary summary. Five days need more
// width: "-12/-20" takes 42 points, so they start nearer to the edge.
void compactForecast(const uspmini::Weather& w,int y,uint16_t bg) {
  const int n=w.forecastDays;
  if(n==0)return;
  const int left=n==uspmini::kForecastDaysMax?6:8;
  const int step=n==uspmini::kForecastDaysMax?46:224/n;
  for(int i=0;i<n;++i) {
    char value[24];
    snprintf_P(value,sizeof(value),PSTR("%+d/%+d"),uspmini::shownDegrees(w.days[i].high),uspmini::shownDegrees(w.days[i].low));
    const int x=left+i*step;
    textAt(value,x,y,1,ink(),bg);
  }
}
// Second city of the "main city + summary" layout, one row under the
// divider at `top`: name on the left, picture and temperature on the right.
// Without any weather the "no data" text goes under the name instead; old
// weather stays, with a grey temperature and the yellow word "old" under
// the name (the name then moves up to make room).
//   name    y top+16..top+37 (old: top+8..top+29), x 8..119
//   "old"   y top+34..top+41, x 8, only for old weather
//   picture y top+6..top+46,  x 124..164; temperature x 170, 16 rows high
void secondSummaryRow(Language lang,const char* name,const uspmini::SecondWeather* second,
                      bool fresh,int top,uint16_t bg) {
  const bool shown=second&&second->seen,old=shown&&!fresh;
  compactPlaceName(name,old?top+8:shown?top+16:top+3,shown?112:224,bg);
  if(old) {
    char mark[24];
    uspmini::copyFlashLabel(mark,pick(lang,MINI_LABEL_LITERAL("ЗАСТАРІЛО"),
        MINI_LABEL_LITERAL("УСТАРЕЛО"),MINI_LABEL_LITERAL("OLD")));
    miniUaText(mark,8,top+34,1,C_YELLOW);
  }
  compactWeather(lang,second?&second->data:nullptr,fresh,second&&second->seen,
                 124,shown?top+6:top+16,2,bg);
}
// Both cities on one weather screen, 240 x 240; rows from y 200 down belong
// to the alert footer. Nothing here may share rows with its neighbour.
// Layout 1, two equal blocks:
//   y   2..23  name of city 1        y 101..122  name of city 2
//   y  24..64  picture, temperature  y 122..162  picture, temperature
//   y  66..82  weather in one word   y 164..180  weather in one word
//   y  86..94  feels, humidity, wind y 186..194  feels, humidity, wind
//   y  98      divider
// Layout 2, city 1 in full and city 2 in one row:
//   y   2..23  name of city 1        y 129..137  air quality
//   y  30..49  sunrise and sunset    y 139..147  forecast, high/low
//   y  50..90  picture, temperature  y 150       divider
//   y  92..108 weather in one word   y 156..196  city 2 (secondSummaryRow)
//   y 110..126 feels, humidity, wind (larger letters than in layout 1)
void drawCombinedWeather(Language lang,const ClockSettings& place,bool fresh,
                         bool fresh2,uint16_t bg) {
  char name[sizeof(place.weatherName)];
  placeName(lang,place,name);
  weatherTitle(name,place.lat,place.lon,bg);
  const bool mainLarge=place.miniWeatherLayout==2;
  const bool warnIce=place.miniWeatherLines&uspmini::kWeatherIce;
  const auto& w=miniClient.weather();
  const int top=mainLarge?50:24;       // picture of city 1
  compactWeather(lang,&w,fresh,miniClient.weatherSeen(),20,top,3,bg);
  if(miniClient.weatherSeen()) {
    weatherHeadline(lang,w,warnIce,top+42,!fresh);
    compactWeatherDetails(lang,w,place.miniWeatherLines,mainLarge?110:86,mainLarge?2:1);
    if(mainLarge) {
      if(const auto* air=miniClient.air())airDetail(lang,*air,"",129,1,ink());
      compactForecast(w,139,bg);
    }
  }
  if(mainLarge)drawSunTimes(place,bg);
  const int divider=mainLarge?150:98;
  gfxDev()->drawFastHLine(8,divider,224,muted());
  shownName(lang,-1,place.weather2Name,name);
  const auto* second=miniClient.weather2();
  if(mainLarge){secondSummaryRow(lang,name,second,fresh2,divider,bg);return;}
  compactPlaceName(name,divider+3,224,bg);
  compactWeather(lang,second?&second->data:nullptr,fresh2,second&&second->seen,
                 20,divider+24,3,bg);
  if(!second||!second->seen)return;
  weatherHeadline(lang,second->data,warnIce,divider+66,!fresh2);
  compactWeatherDetails(lang,second->data,place.miniWeatherLines,divider+88,1);
}
// ---------------------------------------------------------------------------
// Power page, 240 x 240. The area from y=200 down belongs to the shared
// air alert footer, so everything here stays above it.
//   y   4..18   title and selected group
//   y  26..96   card: what happens next, countdown, Kyiv clock, progress bar
//   y 102..138  band 1: today 00:00-12:00 (kPowerBandY)
//   y 142..178  band 2: today 12:00-24:00 (kPowerBandY + kPowerBandStep)
//   y 183..197  tomorrow's plan in one thin band, when it is published;
//               otherwise a note that this is a plan, not a measurement
// The Grid layout with "large cells" has a lower card and larger cells
// (uspmini::powerGeometry in MiniPowerLayout.h).
// ---------------------------------------------------------------------------
constexpr int kPowerCardY=uspmini::kPowerCardTop;
constexpr int kPowerBandY=102,kPowerBandStep=40; // two 12-hour bands
constexpr int kPowerBandBar=16,kPowerBandH=20;   // bar offset and height
constexpr uint16_t kPowerHalfDay=720;            // minutes in one band
constexpr int kPowerTomorrowY=uspmini::kPowerBottomLineY,kPowerTomorrowH=15; // tomorrow band or note
// Area of the plan bands: from 2 points above the cells down to y 198.
// Clears stay inside x 7..232, so they never cut the rounded corners of
// the dark card drawn under the bands in an alert.
int powerChartY(const uspmini::PowerGeometry& g){return g.cellY-2;}
constexpr int kPowerClearX=7,kPowerClearW=226;

uint16_t powerGold(){return gfxTint(0xFE40);}
// Background under the plan bands. During an alert the screen is red,
// yellow or purple, so the bands get a dark card to stay easy to see.
uint16_t powerChartBg(uint16_t bg){return bg==base()?bg:tile();}
// Bar colors: planned off = orange, maybe off = gray, planned on = green,
// no information = dark gray. Gaps never turn green.
uint16_t powerColor(uspmini::PowerSlot kind){
  using uspmini::PowerSlot;
  return gfxTint(kind==PowerSlot::Off?0xFC60:kind==PowerSlot::Possible?0x8410:
      kind==PowerSlot::NotPlanned?0x2CA5:0x4208);
}
// Bounded text region, using the existing Flash glyph table, not a new font.
// The text is centered inside [x, x+w); a too wide text gets a smaller scale.
void powerText(const char* text,int x,int y,int w,int scale,uint16_t fg,uint16_t bg){
  using namespace uspmini;
  if(!placeGlyphsFit(text))return;
  while(scale>1&&int(glyphCount(text))*6*scale>w)--scale;
  const int width=int(glyphCount(text))*6*scale;
  if(width>w)return;
  int pos=x+(w-width)/2;
  auto* d=gfxDev();
  d->setTextSize(scale);
  for(const char* p=text;*p;pos+=6*scale){
    const uint16_t cp=capitalGlyph(nextGlyph(p));
    if(cp==' ')continue;
    if(cp>=32&&cp<=126){d->drawChar(pos,y,uint8_t(cp),fg,bg);continue;}
    Glyph glyph;
    if(findGlyph(cp,glyph)){
      for(unsigned r=0;r<7;++r)
        for(unsigned c=0;c<5;++c)
          if(glyph.rows[r]&(16u>>c))d->fillRect(pos+int(c)*scale,y+int(r)*scale,scale,scale,fg);
    }
  }
}
// The same for one of three texts kept in flash, chosen by the language.
void powerLabel(Language lang,const char* uk,const char* ru,const char* en,
    int x,int y,int w,int scale,uint16_t fg,uint16_t bg){
  char text[32];
  if(uspmini::copyFlashLabel(text,lang==Language::Uk?uk:lang==Language::Ru?ru:en))
    powerText(text,x,y,w,scale,fg,bg);
}
// Screen title in the top left. It starts at x=8 and keeps a 5-point gap
// before the first status dot, so "Електрика · 10.1" (165 points) still fits
// in the 17 px font. A longer title ("Напряжение · Ф2", or a group such as
// "123.45") switches to the 13 px font and is shown in full.
void screenTitle(const char* line,uint16_t color,uint16_t bg){
  using namespace uspmini;
  char shown[48];
  const int room=kStatusDotX-kStatusDotR-8-5;
  const bool big=smoothWidth(kSmoothText,line)<=room;
  const SmoothFont& font=big?kSmoothText:kSmoothSmall;
  fitText(font,line,shown,room);
  smoothText(font,shown,8,big?2:4,color,bg);
}
// Static parts, drawn once per full repaint: the title "Електрика · 1.1"
// (with the selected group) and the empty card. Without the note "plan,
// not live" (large cells) the title says "План · 1.1" instead, so it is
// still clear that the screen shows a plan. A plan of the backup source has
// its own title, so nobody takes it for the usual one.
void powerFrame(Language lang,const ClockSettings& settings,
    const uspmini::PowerGeometry& g,uint16_t bg,bool backup){
  using namespace uspmini;
  char title[32],line[48];
  if(backup)copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("Запасний план"),
      MINI_LABEL_LITERAL("Запасной план"),MINI_LABEL_LITERAL("Backup plan")));
  else if(g.note)copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("Електрика"),
      MINI_LABEL_LITERAL("Электрика"),MINI_LABEL_LITERAL("Power")));
  else copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("План"),
      MINI_LABEL_LITERAL("План"),MINI_LABEL_LITERAL("Plan")));
  USP_SNPRINTF(line,sizeof(line),"%s · %s",title,settings.miniPowerGroup[0]?settings.miniPowerGroup:"--");
  screenTitle(line,powerGold(),bg);
  gfxDev()->fillRoundRect(8,kPowerCardY,224,g.cardH,8,tile());
  if(powerChartBg(bg)!=bg){   // alert colours: dark card under the bands
    const int y=powerChartY(g);
    gfxDev()->fillRoundRect(kScreenEdge,y,240-2*kScreenEdge,uspmini::kPowerAreaEnd-y,6,tile());
  }
}
// One message in three languages, with its color.
struct PowerTitleText { const char* uk;const char* ru;const char* en;uint16_t color; };

/** Text for a running or coming outage: what the countdown counts to. */
PowerTitleText powerCountdownText(const uspmini::PowerBoundary& b){
  using uspmini::PowerSlot;
  const bool off=b.kind==PowerSlot::Off;
  if(b.active)return {
      off?MINI_LABEL_LITERAL("ДО КІНЦЯ ВІДКЛ."):MINI_LABEL_LITERAL("ДО КІНЦЯ МОЖЛ."),
      off?MINI_LABEL_LITERAL("ДО КОНЦА ОТКЛ."):MINI_LABEL_LITERAL("ДО КОНЦА ВОЗМ."),
      off?MINI_LABEL_LITERAL("OFF ENDS IN"):MINI_LABEL_LITERAL("MAYBE ENDS IN"),powerColor(b.kind)};
  return {
      off?MINI_LABEL_LITERAL("ВІДКЛ. ЧЕРЕЗ"):MINI_LABEL_LITERAL("МОЖЛИВО ЧЕРЕЗ"),
      off?MINI_LABEL_LITERAL("ОТКЛ. ЧЕРЕЗ"):MINI_LABEL_LITERAL("ВОЗМОЖНО ЧЕРЕЗ"),
      off?MINI_LABEL_LITERAL("OFF IN"):MINI_LABEL_LITERAL("MAYBE IN"),off?powerGold():muted()};
}

/**
 * Text for a countdown the plan cannot fully back (gray, like "plan
 * incomplete"): a gap comes before the outage, so another one may come
 * first; or nothing is known after a running outage, so only the end of
 * the known plan is counted to.
 */
PowerTitleText powerUnsureCountdownText(uspmini::PowerTitle title,const uspmini::PowerBoundary& b){
  if(title==uspmini::PowerTitle::CountdownPlanEnd)
    return {MINI_LABEL_LITERAL("ДО КІНЦЯ ПЛАНУ"),MINI_LABEL_LITERAL("ДО КОНЦА ПЛАНА"),
            MINI_LABEL_LITERAL("PLAN ENDS IN"),muted()};
  const bool off=b.kind==uspmini::PowerSlot::Off;
  return {off?MINI_LABEL_LITERAL("ВІДОМЕ ВІДКЛ. ЧЕРЕЗ"):MINI_LABEL_LITERAL("ВІДОМЕ МОЖЛ. ЧЕРЕЗ"),
          off?MINI_LABEL_LITERAL("ИЗВЕСТНОЕ ОТКЛ. ЧЕРЕЗ"):MINI_LABEL_LITERAL("ИЗВЕСТНОЕ ВОЗМ. ЧЕРЕЗ"),
          off?MINI_LABEL_LITERAL("KNOWN OFF IN"):MINI_LABEL_LITERAL("KNOWN MAYBE IN"),muted()};
}

/** Text shown when there is nothing to count down to. */
PowerTitleText powerStatusText(uspmini::PowerTitle title){
  using uspmini::PowerTitle;
  if(title==PowerTitle::Stale)
    return {MINI_LABEL_LITERAL("ДАНІ ЗАСТАРІЛІ"),MINI_LABEL_LITERAL("ДАННЫЕ УСТАРЕЛИ"),MINI_LABEL_LITERAL("STALE DATA"),C_YELLOW};
  if(title==PowerTitle::NoOutages)
    return {MINI_LABEL_LITERAL("БЕЗ ВІДКЛЮЧЕНЬ"),MINI_LABEL_LITERAL("БЕЗ ОТКЛЮЧЕНИЙ"),MINI_LABEL_LITERAL("NO OUTAGES"),C_GREEN};
  // Neutral color: tomorrow's plan is not known yet, so nothing is promised.
  if(title==PowerTitle::DoneToday)
    return {MINI_LABEL_LITERAL("СЬОГОДНІ ВСЕ"),MINI_LABEL_LITERAL("СЕГОДНЯ ВСЁ"),MINI_LABEL_LITERAL("NO MORE TODAY"),ink()};
  // Emergency outages: the plan is off. With a known return time the big
  // digits show that time, so the title says "until".
  if(title==PowerTitle::EmergencyUntil)
    return {MINI_LABEL_LITERAL("АВАРІЙНЕ ДО"),MINI_LABEL_LITERAL("АВАРИЙНОЕ ДО"),MINI_LABEL_LITERAL("EMERGENCY UNTIL"),C_RED};
  if(title==PowerTitle::Emergency)
    return {MINI_LABEL_LITERAL("АВАРІЙНІ ВІДКЛ."),MINI_LABEL_LITERAL("АВАРИЙНЫЕ ОТКЛ."),MINI_LABEL_LITERAL("EMERGENCY OUTAGES"),C_RED};
  // Some time ahead is not in the plan: nothing is promised, gray like "no data".
  if(title==PowerTitle::Incomplete)
    return {MINI_LABEL_LITERAL("ПЛАН НЕПОВНИЙ"),MINI_LABEL_LITERAL("ПЛАН НЕПОЛНЫЙ"),MINI_LABEL_LITERAL("PLAN INCOMPLETE"),muted()};
  if(title==PowerTitle::Unsure)
    return {MINI_LABEL_LITERAL("ПЛАН НЕЯСНИЙ"),MINI_LABEL_LITERAL("ПЛАН НЕЯСЕН"),MINI_LABEL_LITERAL("UNCERTAIN"),muted()};
  if(title==PowerTitle::Waiting)
    return {MINI_LABEL_LITERAL("ЧЕКАЄМО ГРАФІК"),MINI_LABEL_LITERAL("ЖДЁМ ГРАФИК"),MINI_LABEL_LITERAL("NO PLAN YET"),muted()};
  return {MINI_LABEL_LITERAL("НЕМАЄ ДАНИХ"),MINI_LABEL_LITERAL("НЕТ ДАННЫХ"),MINI_LABEL_LITERAL("NO DATA"),muted()};
}

/** Text for the top line of the card. */
PowerTitleText powerTitleText(uspmini::PowerTitle title,const uspmini::PowerBoundary& b){
  using uspmini::PowerTitle;
  if(title==PowerTitle::Countdown)return powerCountdownText(b);
  if(title==PowerTitle::CountdownGap||title==PowerTitle::CountdownPlanEnd)
    return powerUnsureCountdownText(title,b);
  return powerStatusText(title);
}

/** Draw the top line of the card; its color tells the state at a glance. */
void powerCardTitle(Language lang,uspmini::PowerTitle title,const uspmini::PowerBoundary& b){
  const auto text=powerTitleText(title,b);
  char line[48];
  uspmini::copyFlashLabel(line,pick(lang,text.uk,text.ru,text.en));
  gfxDev()->fillRect(16,kPowerCardY+3,208,20,tile());
  // A long line ("ВІДОМЕ ВІДКЛ. ЧЕРЕЗ") takes the smaller font.
  fitCentered(line,kPowerCardY+3,text.color,tile(),208);
}
// Top of the big countdown "HH:MM": a little higher in the low card.
int powerDigitsY(const uspmini::PowerGeometry& g){return kPowerCardY+(g.progress?20:16);}
#if USP_MINI_POWER
// Under the Kyiv clock, only while the plan is a backup one: when its file
// last changed, "ЗМІНЕНО 13:41" (or "ЗМІНЕНО 24.12" on another day).
void powerChanged(Language lang,const uspmini::PowerSnapshot& s,int64_t epoch,
    const uspmini::PowerGeometry& g){
  using namespace uspmini;
  char when[6],word[20],line[32];
  if(!powerChangedText(s,epoch,when))return;
  // Without "Ё" in Russian: the small font has no capital one.
  copyFlashLabel(word,pick(lang,MINI_LABEL_LITERAL("ЗМІНЕНО"),
      MINI_LABEL_LITERAL("ИЗМЕНЕН"),MINI_LABEL_LITERAL("CHANGED")));
  USP_SNPRINTF(line,sizeof(line),"%s %s",word,when);
  powerText(line,150,powerDigitsY(g)+31,78,1,muted(),tile());
}
#endif
// Card body, redrawn once a minute: title, countdown "HH:MM" and, in the
// tall card, the progress bar.
void powerCountdown(Language lang,const uspmini::PowerSnapshot* s,
    uspmini::PowerViewState state,int64_t epoch,const uspmini::PowerGeometry& g){
  using namespace uspmini;
  auto* d=gfxDev();
  const auto b=s&&state==PowerViewState::Reported?nextDisplayPowerBoundary(*s,epoch,true):PowerBoundary{};
  const auto title=powerTitle(s,state,epoch,b);
  powerCardTitle(lang,title,b);
  // The big digits: time left to the next change of the plan, or the
  // expected return of power during an emergency outage.
  const int restore=title==PowerTitle::EmergencyUntil?powerRestoreMinute(*s,epoch):-1;
  const bool digits=b.valid||restore>=0;
  char cd[6]="--:--";
  if(digits)writePowerTime(cd,restore>=0?unsigned(restore):b.left);
  // "--:--" is narrower than digits, so the old text is cleared first.
  const int top=powerDigitsY(g);
  d->fillRect(16,top+7,140,30,tile());
  smoothText(kSmoothBig,cd,16,top,digits?ink():muted(),tile());
#if USP_MINI_POWER
  if(s)powerChanged(lang,*s,epoch,g);
#endif
  if(!g.progress)return;
  // Progress of the outage that is going on now; empty otherwise.
  const int y=kPowerCardY+g.cardH-12;
  d->fillRoundRect(16,y,208,6,3,base());
  const int w=208*int(powerProgressPercent(b,kyivPowerMinute(epoch)))/100;
  if(w>0)d->fillRoundRect(16,y,w,6,3,powerColor(b.kind));
}
// Kyiv time "HH:MM" on the right side of the card, level with the
// countdown; the colon blinks.
void powerClock(const tm& now,bool valid,bool minute,bool colon,const uspmini::PowerGeometry& g){
  const int x=164,y=powerDigitsY(g)+13;
  if(minute){
    char hh[3]="--",mm[3]="--";
    if(valid){
      uspmini::writeClockPair(hh,unsigned(now.tm_hour)%24);
      uspmini::writeClockPair(mm,unsigned(now.tm_min)%60);
    }
    textAt(hh,x,y,2,muted(),tile());
    textAt(mm,x+36,y,2,muted(),tile());
  }
  if(colon)textAt(!valid||now.tm_sec%2==0?":":" ",x+24,y,2,muted(),tile());
}
// X position of `minute` on a timeline that shows `span` minutes from
// `from`, drawn `width` points wide starting at `x0`.
int timelineX(int minute,int from,int span,int x0,int width){
  const int m=minute<from?0:minute-from>span?span:minute-from;
  return x0+width*m/span;
}
// X position of a minute inside a 12-hour band that starts at `from`.
int powerBandX(int minute,int from){ return timelineX(minute,from,kPowerHalfDay,8,224); }
// Paint the planned slots of `day` onto a timeline (see timelineX).
void paintSlots(const uspmini::PowerDay& day,int from,int span,int x0,int y,int width,int h){
  for(unsigned i=0;i<day.count;++i){
    const auto& v=day.slots[i];
    if(v.kind==uspmini::PowerSlot::Unknown)continue;
    const int x=timelineX(v.start,from,span,x0,width);
    const int w=timelineX(v.end,from,span,x0,width)-x;
    if(w>0)gfxDev()->fillRect(x,y,w,h,powerColor(v.kind));
  }
}
// Hour labels 00 03 06 09 12 (or 12 ... 24) above a band.
void powerBandHours(int half,int y,uint16_t bg){
  for(int i=0;i<=4;++i){
    char t[4];
    uspmini::writeClockPair(t,half*12+i*3);
    const int x=powerBandX(half*kPowerHalfDay+i*180,half*kPowerHalfDay)-12;
    textAt(t,x<8?8:x>208?208:x,y,2,muted(),bg);
  }
}
// True when the plan of today (or of tomorrow) may be drawn: it came from
// a checked server answer for that date. An old plan of the same date, or
// one that emergency outages have put off, stays on the screen; the card
// title then says so. Without the time `epoch` is 0: nothing is drawn.
bool powerDayKnown(const uspmini::PowerSnapshot* s,int64_t epoch,bool tomorrow){
  return s&&uspmini::powerDayKept(*s,tomorrow,epoch);
}
// One 12-hour band of today's plan: half 0 is 00-12, half 1 is 12-24.
void powerBand(const uspmini::PowerSnapshot* s,int64_t epoch,int half,uint16_t bg){
  using namespace uspmini;
  auto* d=gfxDev();
  const int y=kPowerBandY+half*kPowerBandStep,bar=y+kPowerBandBar,from=half*kPowerHalfDay;
  d->fillRect(kPowerClearX,y,kPowerClearW,kPowerBandBar+kPowerBandH+4,bg);
  powerBandHours(half,y,bg);
  d->fillRect(8,bar,224,kPowerBandH,powerColor(PowerSlot::Unknown));
  const bool reported=powerDayKnown(s,epoch,false);
  // The day was validated above; slots are ordered and do not overlap.
  if(reported)paintSlots(s->today,from,kPowerHalfDay,8,bar,224,kPowerBandH);
  d->drawRect(7,bar-1,226,kPowerBandH+2,ink());
  const int minute=reported?kyivPowerMinute(epoch):-1;
  if(minute>=from&&minute<from+kPowerHalfDay){   // "now" marker
    const int x=powerBandX(minute,from);
    d->fillRect(x>229?229:x-1,bar-2,3,kPowerBandH+4,C_WHITE);
  }
}
#if USP_MINI_POWER
// Two pairs of aligned 12-hour rows. Reserve y=183..198 for the live comparison.
constexpr int compareX=48,compareWidth=184;
void compareBand(Language lang,const uspmini::PowerDay* plan,uint32_t date,int minute,
                 int half,uint16_t bg,bool host){
  using namespace uspmini;
  auto* d=gfxDev();
  const int from=half*kPowerHalfDay,y=kPowerBandY+half*kPowerBandStep;
  const int upper=y+15,lower=y+27;
  d->fillRect(7,y,226,40,bg);
  for(int i=0;i<5;++i){
    char hour[4];
    uspmini::writeClockPair(hour,12*half+3*i);
    const int x=compareX+i*compareWidth/4;
    textAt(hour,i==4?208:i==0?compareX:x-12,y,2,muted(),bg);
  }
  powerLabel(lang,MINI_LABEL_LITERAL("ПЛАН"),MINI_LABEL_LITERAL("ПЛАН"),
             MINI_LABEL_LITERAL("PLAN"),7,upper+1,40,1,muted(),bg);
  if(host)textAt("IP",15,lower,1,ink(),bg);
  else powerLabel(lang,MINI_LABEL_LITERAL("ФАКТ"),MINI_LABEL_LITERAL("ФАКТ"),
             MINI_LABEL_LITERAL("LIVE"),7,lower+1,40,1,ink(),bg);
  d->fillRect(compareX,upper,compareWidth,10,powerColor(PowerSlot::Unknown));
  if(plan)paintSlots(*plan,from,kPowerHalfDay,compareX,upper,compareWidth,10);
  d->fillRect(compareX,lower,compareWidth,10,gfxTint(0x2104));
  const auto& history=miniClient.meterHistory();
  for(int t=from;t<from+kPowerHalfDay&&t<=minute;t+=PowerHistory::minutes){
    const auto sample=history.at(date,t/PowerHistory::minutes);
    if(sample==MeterSample::Empty)continue;
    const int x=timelineX(t,from,kPowerHalfDay,compareX,compareWidth);
    const int end=timelineX(t+PowerHistory::minutes,from,kPowerHalfDay,compareX,compareWidth);
    if(sample==MeterSample::NoReply)d->fillRect(x,lower+3,end-x,4,powerGold());
    else d->fillRect(x,lower,end-x,10,powerColor(sample==MeterSample::On?
                    PowerSlot::NotPlanned:PowerSlot::Off));
  }
  if(minute>=from&&minute<from+kPowerHalfDay){
    const int x=timelineX(minute,from,kPowerHalfDay,compareX,compareWidth);
    d->fillRect(x,upper-1,1,12,C_WHITE);
    d->fillRect(x,lower+10,1,2,C_WHITE);
  }
}

#if USP_MINI_POWER_TOTALS
// Bottom line with today's estimated totals: one small line in the middle
// of the 16-point row (MiniPowerDayStats.h). `which` is Totals, for example
// "Є ~9:10 НЕМАЄ ~3:05 НЕВІДОМО ~2:00", or Plan, for example
// "ПОЗА ПЛАНОМ ~0:40  ДАНІ 89%". `host`: the "Plan and IP estimate"
// layout, where "off" is only an estimate.
void compareToday(Language lang,const uspmini::PowerDay* plan,uint32_t date,int minute,
                  uint16_t bg,bool host,uspmini::CompareLine which){
  using namespace uspmini;
  const int y=kPowerBottomLineY;
  gfxDev()->fillRect(7,y,226,16,bg);
  const auto stats=powerDayStats(miniClient.meterHistory(),date,minute,plan);
  char line[64];
  if(which==CompareLine::Totals){
    formatDayTotals(line,sizeof(line),stats,lang);
    powerText(line,7,y+4,226,1,ink(),bg);
    return;
  }
  formatDayPlan(line,sizeof(line),stats,lang,host);
  powerText(line,7,y+4,226,1,stats.offPlan?powerGold():muted(),bg);
}
#endif  // USP_MINI_POWER_TOTALS

// Bottom line, one 8-second turn in three: the reading now and whether it
// agrees with the plan.
void compareNow(Language lang,const uspmini::PowerDay* plan,int minute,
                const ClockSettings& settings,uint16_t bg){
  using namespace uspmini;
  const int y=kPowerBottomLineY;
  gfxDev()->fillRect(7,y,226,16,bg);
  const bool host=settings.miniPowerLayout==uint8_t(PowerLayout::CompareHost);
  MeterSample fact=MeterSample::Empty;
  char value[12]="";
  if(host&&miniClient.svitlobotMode()==SvitlobotMode::Host&&miniClient.hostChecked()&&
     !miniClient.hostStartError()){
    fact=hostEstimate(miniClient.hostReply(),miniClient.svitlobotMains(),netConnected());
    USP_SNPRINTF(value,sizeof(value),"%s",fact==MeterSample::On?"IP ON":"IP OFF");
  }
#if USP_MINI_SHELLY
  if(!host&&miniClient.shellyView()==ShellyView::Reported&&uspmini::textEmpty(miniClient.shellyError())){
    const auto& s=miniClient.shelly();
    const float volts=s.volts[s.count==3?settings.miniShellyPhase:0];
    fact=measuredPower(true,volts);
    USP_SNPRINTF(value,sizeof(value),"%ld V",lroundf(volts));
  }
#endif
  if(fact==MeterSample::Empty||fact==MeterSample::NoReply){
    powerLabel(lang,MINI_LABEL_LITERAL("НЕМАЄ ДАНИХ"),MINI_LABEL_LITERAL("НЕТ ДАННЫХ"),
               MINI_LABEL_LITERAL("NO DATA"),7,y,226,2,muted(),bg);
    return;
  }
  const auto result=comparePower(plannedAt(plan,minute),fact);
  textAt(value,8,y,2,ink(),bg);
  if(result==PlanMatch::Different)
    powerLabel(lang,MINI_LABEL_LITERAL("ПОЗА ПЛАНОМ"),MINI_LABEL_LITERAL("ВНЕ ПЛАНА"),
               MINI_LABEL_LITERAL("DIFFERS"),80,y,152,2,powerGold(),bg);
  else if(result==PlanMatch::Same)
    powerLabel(lang,MINI_LABEL_LITERAL("ЗА ПЛАНОМ"),MINI_LABEL_LITERAL("ПО ПЛАНУ"),
               MINI_LABEL_LITERAL("AS PLANNED"),80,y,152,2,ink(),bg);
  else
    powerLabel(lang,MINI_LABEL_LITERAL("ПЛАН НЕЯСНИЙ"),MINI_LABEL_LITERAL("ПЛАН НЕЯСЕН"),
               MINI_LABEL_LITERAL("UNCERTAIN"),80,y,152,2,muted(),bg);
}
#endif

#if USP_MINI_POWER||USP_MINI_DIAG_SCREEN||USP_MINI_OWN_SCREENS||(USP_MINI_HOME_DIAG&&USP_MINI_SHELLY)||USP_MINI_SPORTS
// Short words for seconds, minutes, hours and days in the screen language,
// in the order uspmini::formatShortAge() takes them: "с", "хв", "год", "дн".
void ageWords(Language lang,char (&words)[4][8]) {
  using uspmini::copyFlashLabel;
  copyFlashLabel(words[0],pick(lang,MINI_LABEL_LITERAL("с"),MINI_LABEL_LITERAL("с"),MINI_LABEL_LITERAL("s")));
  copyFlashLabel(words[1],pick(lang,MINI_LABEL_LITERAL("хв"),MINI_LABEL_LITERAL("мин"),MINI_LABEL_LITERAL("min")));
  copyFlashLabel(words[2],pick(lang,MINI_LABEL_LITERAL("год"),MINI_LABEL_LITERAL("ч"),MINI_LABEL_LITERAL("h")));
  copyFlashLabel(words[3],pick(lang,MINI_LABEL_LITERAL("дн"),MINI_LABEL_LITERAL("дн"),MINI_LABEL_LITERAL("d")));
}
#endif
#if USP_MINI_POWER || USP_MINI_FUEL || USP_MINI_SPORTS
// A moment (Unix seconds) by the panel's clock as "14.12 10:05".
void dayAndTime(uint32_t at,char (&out)[16]) {
  const time_t when=time_t(at);
  struct tm local;
  localtime_r(&when,&local);
  USP_SNPRINTF(out,sizeof(out),"%02d.%02d %02d:%02d",local.tm_mday,local.tm_mon+1,
               local.tm_hour,local.tm_min);
}
#endif
// ---------------------------------------------------------------------------
#if USP_MINI_POWER
// SvitloBot page: is the power on, and for how long. Layout:
//   y 30..71    a colour band with "СВІТЛО Є" (green), "СВІТЛА НЕМАЄ"
//               (gold) or "НЕВІДОМО" (grey) in large letters
//   y 78..195   one card: the length in large digits ("3 год 12 хв"),
//               below it since when ("з 11:14"), or why nothing is known;
//               under a thin line, one line about the service: the last
//               report, or what is wrong with the source or the service
// No credentials, host address or raw response text are drawn here.
// ---------------------------------------------------------------------------
#define SV_TEXT(uk,ru,en) pick(lang,MINI_LABEL_LITERAL(uk),MINI_LABEL_LITERAL(ru),MINI_LABEL_LITERAL(en))
constexpr int kSvitloBandTop=30;      // the colour band with the state
constexpr int kSvitloBandHeight=42;
constexpr int kSvitloCardTop=78;      // the card below it
constexpr int kSvitloCardHeight=118;
constexpr int kSvitloLengthTop=88;    // large digits of the length
constexpr int kSvitloWordDrop=17;     // "год" and "хв" stand this much lower
constexpr int kSvitloSinceTop=134;    // "з 11:14"
constexpr int kSvitloProblemTop=112;  // why the state is not known
constexpr int kSvitloRuleY=164;       // thin line above the service line
constexpr int kSvitloNoteTop=172;     // the line about the service
constexpr int kSvitloRoom=212;        // widest text inside the card
// Why the mains state is not known, or nullptr when it is known.
const char* svitlobotProblem(Language lang){
  using namespace uspmini;
  const auto mode=miniClient.svitlobotMode();
  if(mode==SvitlobotMode::Off)return SV_TEXT("ВИМКНЕНО","ВЫКЛЮЧЕНО","DISABLED");
  if(!netConnected())return SV_TEXT("НЕМАЄ WI FI","НЕТ WI FI","NO WI FI");
  if(mode==SvitlobotMode::Host&&miniClient.hostStartError())
    return SV_TEXT("ПОМИЛКА PING","ОШИБКА PING","PING ERROR");
#if USP_MINI_SHELLY
  if(mode==SvitlobotMode::Shelly&&!uspmini::textEmpty(miniClient.shellyError())&&
     miniClient.svitlobotMains()==Mains::Unknown)
    return SV_TEXT("SHELLY МОВЧИТЬ","SHELLY МОЛЧИТ","SHELLY SILENT");
#endif
  if(miniClient.svitlobotMains()==Mains::Unknown)
    return SV_TEXT("ОЧІКУВАННЯ","ОЖИДАНИЕ","WAITING");
  return nullptr;
}
// The colour band: the mains state in large letters. `known` is false
// when the state is not known, `on` tells whether the power is on.
void svitlobotBand(Language lang,bool known,bool on){
  const uint16_t band=!known?C_DGRAY:on?gfxTint(0x0520):powerGold();
  gfxDev()->fillRoundRect(8,kSvitloBandTop,224,kSvitloBandHeight,8,band);
  char line[48];
  const char* text=!known?SV_TEXT("НЕВІДОМО","НЕИЗВЕСТНО","UNKNOWN"):
      on?SV_TEXT("СВІТЛО Є","СВЕТ ЕСТЬ","POWER ON"):SV_TEXT("СВІТЛА НЕМАЄ","СВЕТА НЕТ","POWER OFF");
  if(uspmini::copyFlashLabel(line,text))
    powerText(line,10,kSvitloBandTop+11,220,3,!known?ink():on?C_WHITE:C_BLACK,band);
}
// One part of the length: large digits and a small word after them,
// from `x` on. With `draw` false nothing is drawn, only the place is
// counted. Returns the x after the part.
int svitlobotLengthPart(unsigned long value,const char* word,int x,bool draw){
  using namespace uspmini;
  char digits[12];
  USP_SNPRINTF(digits,sizeof(digits),"%lu",value);
  if(!draw)return x+smoothWidth(kSmoothBig,digits)+4+smoothWidth(kSmoothText,word);
  x=smoothText(kSmoothBig,digits,x,kSvitloLengthTop,ink(),tile())+4;
  return smoothText(kSmoothText,word,x,kSvitloLengthTop+kSvitloWordDrop,muted(),tile());
}
// The length of the present state from `x` on (uspmini::mainsLength()):
// "3 год 12 хв", "47 хв", "126 год" or "417 дн". With `draw` false it is
// only measured. Returns the x after it.
int svitlobotLengthRow(Language lang,int x,bool draw){
  const auto length=uspmini::mainsLength(miniClient.mainsSince().minutes());
  char words[4][8];
  ageWords(lang,words);
  if(length.showDays)x=svitlobotLengthPart(length.days,words[3],x,draw);
  if(length.showHours)x=svitlobotLengthPart(length.hours,words[2],x,draw);
  if(length.showHours&&length.showMinutes)x+=10;   // room between the two
  if(length.showMinutes)x=svitlobotLengthPart(length.minutes,words[1],x,draw);
  return x;
}
// The line under the length. Since when the present state lasts:
// "з 11:14", with the date from a day on ("з 21.12 11:14"), and "або
// раніше" when the state began before the panel could see it. When the
// start cannot be told (`clock` false: the time is not known), a state
// that began before the panel could see it still says "або більше".
void svitlobotSince(Language lang,bool clock){
  using namespace uspmini;
  const auto& since=miniClient.mainsSince();
  const time_t start=time_t(mainsStartEpoch(clock,int64_t(time(nullptr)),since.minutes()));
  char when[16],word[8],tail[32]="",line[64]="";
  if(!since.exact())
    copyFlashLabel(tail,start?SV_TEXT(" або раніше"," или раньше"," or earlier"):
        SV_TEXT("або більше","или больше","or more"));
  if(!start){
    fitCentered(tail,kSvitloSinceTop,ink(),tile(),kSvitloRoom);
    return;
  }
  if(since.minutes()>=kMainsStartDateMin)dayAndTime(uint32_t(start),when);
  else{
    struct tm local;
    localtime_r(&start,&local);
    USP_SNPRINTF(when,sizeof(when),"%02d:%02d",local.tm_hour,local.tm_min);
  }
  copyFlashLabel(word,SV_TEXT("з","с","since"));
  USP_SNPRINTF(line,sizeof(line),"%s %s%s",word,when,tail);
  fitCentered(line,kSvitloSinceTop,ink(),tile(),kSvitloRoom);
}
// "5 хв" style: whole minutes, hours from one hour on, days from two days on.
void svitlobotAge(Language lang,uint32_t sec,char* out,size_t size){
  char words[4][8];
  ageWords(lang,words);
  // Under a minute it says "0 хв": the screen is drawn once a minute.
  const char* const units[4]={words[1],words[1],words[2],words[3]};
  uspmini::formatShortAge(out,size,sec<60?0:sec,units);
}
// The words of the line about the service for `note`, as a format. In
// the lines about the source the first "%s" is its name ("Shelly") and
// the second the age of its last check ("5 хв"); in the line about a
// report taken "%s" is the age of that report.
const char* svitlobotNoteFormat(Language lang,uspmini::ServiceNote note){
  using uspmini::ServiceNote;
  switch(note){
    case ServiceNote::SourceWaiting:
      return SV_TEXT("%s: чекає","%s: ждет","%s: waiting");
    case ServiceNote::SourceLate:
      return SV_TEXT("%s: %s тому","%s: %s назад","%s: %s ago");
    case ServiceNote::NotSent:
      return SV_TEXT("Звітів ще не було","Отчетов еще не было","No report sent yet");
    case ServiceNote::WaitingToSend:
      return SV_TEXT("Чекає надсилання","Ждет отправки","Waiting to send");
    case ServiceNote::Accepted:
      return SV_TEXT("Прийнято %s тому","Принято %s назад","Accepted %s ago");
    case ServiceNote::RateLimited:
      return SV_TEXT("Ліміт запитів","Лимит запросов","Rate limited");
    case ServiceNote::CheckKey:
      return SV_TEXT("Перевірте ключ каналу","Проверьте ключ канала","Check the channel key");
    case ServiceNote::Unreachable:
      return SV_TEXT("Сервіс не відповідає","Сервис не отвечает","Service unreachable");
    default:
      return SV_TEXT("Помилка сервісу","Ошибка сервиса","Service error");
  }
}
// Write the line about the service for `note` into `out`.
void svitlobotNoteText(Language lang,uspmini::ServiceNote note,char* out,size_t size){
  using namespace uspmini;
  const char* format=svitlobotNoteFormat(lang,note);
  char age[16];
  const bool source=note==ServiceNote::SourceWaiting||note==ServiceNote::SourceLate;
  const uint32_t at=source?miniClient.mainsWatch().checkAt():miniClient.lastSendAt();
  svitlobotAge(lang,uint32_t(millis()-at)/1000,age,sizeof(age));
  if(source)
    snprintf_P(out,size,format,miniClient.svitlobotMode()==SvitlobotMode::Host?"IP ping":"Shelly",age);
  else snprintf_P(out,size,format,age);
}
// The line about the service under a thin rule: a dot (green when all is
// well) and the words, cut where the card ends.
void svitlobotNote(Language lang){
  using namespace uspmini;
  const auto note=serviceNote(miniClient.svitlobotMode(),miniClient.mainsWatch(),
      miniClient.svitlobotSender(),miniClient.svitlobotStatus(),millis());
  if(note==ServiceNote::None)return;
  char line[64],shown[64];
  svitlobotNoteText(lang,note,line,sizeof(line));
  const int dot=12;   // room for the dot before the words
  const int width=fitText(kSmoothSmall,line,shown,kSvitloRoom-dot);
  const auto tone=noteTone(note);
  const uint16_t color=tone==NoteTone::Problem?powerGold():muted();
  const int x=(240-width-dot)/2;
  gfxDev()->fillRect(20,kSvitloRuleY,200,1,C_DGRAY);
  gfxDev()->fillCircle(x+3,kSvitloNoteTop+9,3,tone==NoteTone::Good?C_GREEN:color);
  smoothText(kSmoothSmall,shown,x+dot,kSvitloNoteTop,color,tile());
}
#undef SV_TEXT
// A number that changes when the screen has to be drawn again: the mains
// state and its length in minutes.
uint32_t svitlobotKey(){
  return (uint32_t(miniClient.svitlobotMains())<<30)|
         (miniClient.mainsSince().minutes()&0x3FFFFFFFu);
}
// The whole page. `clock` is false while the panel does not know the
// time: then the start of the state is not shown.
void drawSvitlobot(Language lang,uint16_t bg,bool clock){
  using namespace uspmini;
  gfxDev()->fillRect(7,28,226,171,bg);
  const char* problem=svitlobotProblem(lang);
  svitlobotBand(lang,!problem,miniClient.svitlobotMains()==Mains::On);
  gfxDev()->fillRoundRect(8,kSvitloCardTop,224,kSvitloCardHeight,8,tile());
  char line[48];
  if(problem){
    if(copyFlashLabel(line,problem))powerText(line,10,kSvitloProblemTop,220,2,powerGold(),tile());
  }else{
    svitlobotLengthRow(lang,(240-svitlobotLengthRow(lang,0,false))/2,true);
    svitlobotSince(lang,clock);
  }
  svitlobotNote(lang);
}

#endif  // USP_MINI_POWER
// The note "this is a plan, not a measurement" in the bottom line.
void powerPlanNote(Language lang,uint16_t bg){
  powerLabel(lang,MINI_LABEL_LITERAL("ПЛАН, НЕ ФАКТ"),MINI_LABEL_LITERAL("ПЛАН, НЕ ФАКТ"),
      MINI_LABEL_LITERAL("PLAN, NOT LIVE"),0,kPowerTomorrowY+1,240,2,muted(),bg);
}
// Bottom of the power page: tomorrow's plan as one thin 24-hour band when
// it is published, otherwise the note that this is a plan, not a measurement.
void powerTomorrow(Language lang,const uspmini::PowerSnapshot* s,
    int64_t epoch,uint16_t bg){
  using namespace uspmini;
  auto* d=gfxDev();
  d->fillRect(kPowerClearX,kPowerTomorrowY,kPowerClearW,kPowerTomorrowH,bg);
  const bool known=powerDayKnown(s,epoch,true)&&s->tomorrow.count>0;
  if(!known){powerPlanNote(lang,bg);return;}
  char text[24];
  copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("завтра"),
      MINI_LABEL_LITERAL("завтра"),MINI_LABEL_LITERAL("tomorrow")));
  const int x=smoothText(kSmoothSmall,text,8,kPowerTomorrowY-1,muted(),bg)+6;
  const int y=kPowerTomorrowY+3,h=10;
  d->fillRect(x,y,232-x,h,powerColor(PowerSlot::Unknown));
  paintSlots(s->tomorrow,0,1440,x,y,232-x,h);
}
// ---------------------------------------------------------------------------
// Two more looks of the plan area (Power settings -> "Screen layout",
// MiniPowerLayout.h). They keep the title, the card with the countdown and
// the alert footer of the band screen; only the area y 101..197 differs.
//
// List: y 102..180  up to 3 rows with the next outages, today's first,
//                   then tomorrow's; with 4 or more outages the last row
//                   says how many more there are
//       y 184..197  today's whole plan as a thin 24-hour band, "now" marked
// Grid: y 102..178  24 hour cells, 3 rows of 8; each cell is coloured by its
//                   exact minutes (an outage from 16:30 fills half a cell);
//                   the current hour has a white frame
//       y 183..197  tomorrow's band or the note, as on the band screen
// Grid with "large cells": a lower card without the progress bar, then
//       y  88..196  cells 35 points high, when tomorrow's plan is not known
//       y  88..178  cells 29 points high, and tomorrow's band at y 183..197
// ---------------------------------------------------------------------------
constexpr int kPowerAreaY=101,kPowerAreaH=97;      // cleared before drawing
constexpr int kPowerRowY=102,kPowerRowH=24,kPowerRowStep=27;
constexpr int kPowerStripY=186,kPowerStripH=10;
constexpr int kPowerCellW=26;   // the height comes from uspmini::powerGeometry

/** Length of an outage: "4 год", "45 хв", "1 год 30 хв" (ru: ч, мин; en: h, min). */
template <size_t N>
void powerDuration(Language lang,unsigned minutes,char (&out)[N]){
  using uspmini::copyFlashLabel;
  char h[8],m[8];
  copyFlashLabel(h,pick(lang,MINI_LABEL_LITERAL("год"),MINI_LABEL_LITERAL("ч"),MINI_LABEL_LITERAL("h")));
  copyFlashLabel(m,pick(lang,MINI_LABEL_LITERAL("хв"),MINI_LABEL_LITERAL("мин"),MINI_LABEL_LITERAL("min")));
  if(minutes<60)USP_SNPRINTF(out,N,"%u %s",minutes,m);
  else if(minutes%60==0)USP_SNPRINTF(out,N,"%u %s",minutes/60,h);
  else USP_SNPRINTF(out,N,"%u %s %u %s",minutes/60,h,minutes%60,m);
}

/**
 * One row of the list: a mark in the outage colour (orange planned, gray
 * possible), the time "16:00-20:00" ("завтра" before it for tomorrow) and
 * the length on the right. The length is left out when it does not fit.
 */
void powerEventRow(Language lang,const uspmini::PowerEvent& e,int y,uint16_t card){
  using namespace uspmini;
  auto* d=gfxDev();
  d->fillRoundRect(8,y,224,kPowerRowH,5,card);
  d->fillRoundRect(13,y+4,5,kPowerRowH-8,2,powerColor(e.kind));
  int x=26;
  if(e.tomorrow){
    char day[16];
    copyFlashLabel(day,pick(lang,MINI_LABEL_LITERAL("завтра"),
        MINI_LABEL_LITERAL("завтра"),MINI_LABEL_LITERAL("tomorrow")));
    x=smoothText(kSmoothSmall,day,x,y+4,muted(),card)+6;
  }
  char span[12],length[32];
  // An outage that goes on after midnight ends at a time of the next day.
  const unsigned end=e.end>1440?e.end-1440:e.end;
  writePowerTime(span,e.start);
  span[5]='-';
  writePowerTime(span+6,end);
  // A possible outage is written in gray, a planned one in white.
  x=smoothText(kSmoothText,span,x,y+2,e.kind==PowerSlot::Off?ink():muted(),card);
  powerDuration(lang,e.end-e.start,length);
  const int left=226-smoothWidth(kSmoothSmall,length);
  if(left>=x+6)smoothText(kSmoothSmall,length,left,y+4,muted(),card);
}

/** A row with one gray line of text, e.g. "more outages: 2". */
void powerNoteRow(const char* text,int y,uint16_t card){
  gfxDev()->fillRoundRect(8,y,224,kPowerRowH,5,card);
  // Centred in the row, so a long note keeps a margin on both sides.
  const int width=uspmini::smoothWidth(kSmoothSmall,text);
  uspmini::smoothText(kSmoothSmall,text,width<224?8+(224-width)/2:8,y+4,muted(),card);
}

/** Today's whole plan, 00-24, as one thin band with the "now" marker. */
void powerDayStrip(const uspmini::PowerDay& day,int minute){
  auto* d=gfxDev();
  d->fillRect(8,kPowerStripY,224,kPowerStripH,powerColor(uspmini::PowerSlot::Unknown));
  paintSlots(day,0,1440,8,kPowerStripY,224,kPowerStripH);
  const int x=timelineX(minute,0,1440,8,224);
  d->fillRect(x>229?229:x-1,kPowerStripY-2,3,kPowerStripH+4,C_WHITE);
}

/** The rows of the list: the coming outages, or a note that none is planned. */
void powerListRows(Language lang,const uspmini::PowerEventList& list,uint16_t card){
  using uspmini::copyFlashLabel;
  char word[48],text[56];
  if(!list.shown){
    // With a gap in the plan only "no known outages" is true.
    if(list.complete)
      copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("Більше відключень у плані немає"),
          MINI_LABEL_LITERAL("Больше отключений в плане нет"),MINI_LABEL_LITERAL("No more outages in the plan")));
    else
      copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("Відомих відключень немає"),
          MINI_LABEL_LITERAL("Известных отключений нет"),MINI_LABEL_LITERAL("No known outages")));
    powerNoteRow(text,kPowerRowY,card);
    return;
  }
  for(unsigned i=0;i<list.shown;++i)
    powerEventRow(lang,list.items[i],kPowerRowY+int(i)*kPowerRowStep,card);
  if(!list.more)return;
  copyFlashLabel(word,pick(lang,MINI_LABEL_LITERAL("ще відключень:"),
      MINI_LABEL_LITERAL("ещё отключений:"),MINI_LABEL_LITERAL("more outages:")));
  USP_SNPRINTF(text,sizeof(text),"%s %u",word,unsigned(list.more));
  powerNoteRow(text,kPowerRowY+int(list.shown)*kPowerRowStep,card);
}

/** "List" layout: the next outages and today's 24-hour band. */
void powerList(Language lang,const uspmini::PowerSnapshot* s,
    int64_t epoch,uint16_t bg){
  using namespace uspmini;
  gfxDev()->fillRect(kPowerClearX,kPowerAreaY,kPowerClearW,kPowerAreaH,bg);
  // No reliable plan for today: nothing is listed, only the note.
  if(!powerDayKnown(s,epoch,false)){powerPlanNote(lang,bg);return;}
  const int minute=kyivPowerMinute(epoch);
  const bool tomorrow=powerDayKnown(s,epoch,true);
  const auto list=powerEvents(&s->today,tomorrow?&s->tomorrow:nullptr,minute);
  // Rows stand out from the background: dark rows on the dark alert card.
  powerListRows(lang,list,bg==tile()?base():tile());
  powerDayStrip(s->today,minute);
}

/** Left (x) and top (y) of the cell of `hour` in the grid. */
struct PowerCellAt { int x,y; };
PowerCellAt powerCellAt(const uspmini::PowerGeometry& g,int hour){
  return {8+hour%8*(kPowerCellW+uspmini::kPowerCellGap),
          g.cellY+hour/8*(g.cellH+uspmini::kPowerCellGap)};
}

/** One hour cell of the grid, its number on top; `now` frames it in white. */
void powerGridCell(const uspmini::PowerDay* day,int hour,bool now,
    const uspmini::PowerGeometry& g){
  auto* d=gfxDev();
  const auto at=powerCellAt(g,hour);
  d->fillRect(at.x,at.y,kPowerCellW,g.cellH,powerColor(uspmini::PowerSlot::Unknown));
  if(day)paintSlots(*day,hour*60,60,at.x,at.y,kPowerCellW,g.cellH);
  char number[4];
  uspmini::writeClockPair(number,hour);
  // One colour only: the number is drawn over the cell colours, no box.
  // The digits are 14 points high; they stay in the middle of the cell.
  d->setTextSize(2);
  d->setTextColor(C_WHITE);
  d->setCursor(at.x+2,at.y+(g.cellH-14)/2);
  d->print(number);
  d->setTextColor(ink());
  if(!now)return;
  d->drawRect(at.x-1,at.y-1,kPowerCellW+2,g.cellH+2,C_WHITE);
  d->drawRect(at.x,at.y,kPowerCellW,g.cellH,C_WHITE);
}

/**
 * "Grid" layout: today's 24 hours. Clears everything from the card down
 * to tomorrow's band (or to the footer when there is no band), so a change
 * of the cell size leaves no old pixels. Tomorrow's band is drawn after it.
 */
void powerGrid(const uspmini::PowerSnapshot* s,int64_t epoch,
    const uspmini::PowerGeometry& g,uint16_t bg){
  const int top=g.cellY-1,end=g.bottomLine?kPowerTomorrowY:uspmini::kPowerAreaEnd-1;
  gfxDev()->fillRect(kPowerClearX,top,kPowerClearW,end-top,bg);
  const bool known=powerDayKnown(s,epoch,false);
  const int hour=known?uspmini::kyivPowerMinute(epoch)/60:-1;
  for(int h=0;h<24;++h)powerGridCell(known?&s->today:nullptr,h,h==hour,g);
}

/**
 * Move the white frame of the grid to the new hour: only the cell of the
 * hour before and the cell of this hour are drawn again, not all 24.
 * Gives false when the whole grid has to be drawn instead (no plan, or a
 * new day began).
 *
 * @param oldMinute  minute of the day of the last drawn marker, -1 for none.
 * @param minute     minute of the day now, -1 for none.
 */
bool powerGridHour(const uspmini::PowerSnapshot* s,int64_t epoch,
    int oldMinute,int minute,const uspmini::PowerGeometry& g,uint16_t bg){
  if(oldMinute<0||minute<0||minute<oldMinute)return false;
  const int before=oldMinute/60,hour=minute/60;
  if(before==hour)return true;   // same hour: nothing on the grid changed
  if(!powerDayKnown(s,epoch,false))return false;
  // The frame is drawn 1 pixel outside the cell: clear it with the background.
  const auto at=powerCellAt(g,before);
  gfxDev()->drawRect(at.x-1,at.y-1,kPowerCellW+2,g.cellH+2,bg);
  powerGridCell(&s->today,before,false,g);
  powerGridCell(&s->today,hour,true,g);
  return true;
}
#if USP_MINI_SHELLY
// ---------------------------------------------------------------------------
// Voltage page, 240 x 240 (Shelly meter, MiniShelly.h):
//   y   2..22   title "Напруга · Ф2" (left) and status dots (right)
//   y  32..48   small clock, as on the weather page
//   y  66..109  the voltage, large, with "В"
//   y 122..142  how it compares with the norm, in colour
//   y 162..178  all three phases (Pro 3EM only), the shown one brighter
//   y 181..196  diagnostics: age of the last good reading and the failed
//               readings in a row ("12 с тому · збоїв 2")
// ---------------------------------------------------------------------------
constexpr int kVoltageTop=56,kVoltageLevelTop=122,kVoltagePhasesTop=161,kVoltageAgeTop=180;

// Title, drawn once per full repaint. Phases are "Ф1".."Ф3" (L1..L3 in
// English); one-phase meters show no phase.
void voltageTitle(Language lang,const ClockSettings& clock,uint16_t bg) {
  using namespace uspmini;
  char title[24],line[40];
  copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("Напруга"),
      MINI_LABEL_LITERAL("Напряжение"),MINI_LABEL_LITERAL("Voltage")));
  if(ShellyType(clock.miniShellyType)==ShellyType::ThreePhase)
    USP_SNPRINTF(line,sizeof(line),"%s · %s%u",title,lang==Language::En?"L":"Ф",
             unsigned(clock.miniShellyPhase%3)+1);
  else strlcpy(line,title,sizeof(line));
  screenTitle(line,ink(),bg);
}
// What the level means, in its colour.
struct LevelText { const char* uk;const char* ru;const char* en;uint16_t color; };
LevelText levelText(uspmini::VoltageLevel level) {
  using uspmini::VoltageLevel;
  switch(level) {
    case VoltageLevel::Normal:return {MINI_LABEL_LITERAL("норма"),MINI_LABEL_LITERAL("норма"),MINI_LABEL_LITERAL("normal"),C_GREEN};
    case VoltageLevel::Low:return {MINI_LABEL_LITERAL("знижена"),MINI_LABEL_LITERAL("пониженное"),MINI_LABEL_LITERAL("low"),C_YELLOW};
    case VoltageLevel::High:return {MINI_LABEL_LITERAL("підвищена"),MINI_LABEL_LITERAL("повышенное"),MINI_LABEL_LITERAL("high"),C_YELLOW};
    case VoltageLevel::VeryLow:return {MINI_LABEL_LITERAL("дуже низька"),MINI_LABEL_LITERAL("очень низкое"),MINI_LABEL_LITERAL("very low"),C_RED};
    case VoltageLevel::VeryHigh:return {MINI_LABEL_LITERAL("дуже висока"),MINI_LABEL_LITERAL("очень высокое"),MINI_LABEL_LITERAL("very high"),C_RED};
    default:return {MINI_LABEL_LITERAL("немає напруги"),MINI_LABEL_LITERAL("нет напряжения"),MINI_LABEL_LITERAL("no voltage"),C_RED};
  }
}
// The large value "231 В". Only the points beside the text are cleared:
// the text covers its own place, so the number does not blink.
void voltageValue(Language lang,const char* number,uint16_t color,uint16_t bg) {
  using namespace uspmini;
  const char* unit=lang==Language::En?" V":" В";
  const int w=smoothWidth(kSmoothClock,number)+smoothWidth(kSmoothText,unit);
  const int x=(240-w)/2;
  smoothClearBeside(kSmoothClock,x,x+w,kScreenEdge,240-kScreenEdge,kVoltageTop,bg);
  const int after=smoothText(kSmoothClock,number,x,kVoltageTop,color,bg);
  // The unit sits on the same bottom line as the digits.
  smoothText(kSmoothText,unit,after,kVoltageTop+kSmoothClock.inkBottom-kSmoothText.inkBottom,muted(),bg);
}
// "A 229   B 231   C 233" for a Pro 3EM, the shown phase brighter.
void voltagePhases(const uspmini::ShellyStatus& s,uint8_t shown,bool fresh,uint16_t bg) {
  using namespace uspmini;
  char part[3][12];
  int width=0;
  for(unsigned i=0;i<3;++i) {
    USP_SNPRINTF(part[i],sizeof(part[i]),"%c %ld%s",char('A'+i),lroundf(s.volts[i]),i<2?"   ":"");
    width+=smoothWidth(kSmoothSmall,part[i]);
  }
  int x=(240-width)/2;
  smoothClearBeside(kSmoothSmall,x,x+width,kScreenEdge,240-kScreenEdge,kVoltagePhasesTop,bg);
  for(unsigned i=0;i<3;++i)
    x=smoothText(kSmoothSmall,part[i],x,kVoltagePhasesTop,fresh&&i==shown?ink():muted(),bg);
}
// Value, level line and phases; redrawn when a new reading comes in.
void drawVoltage(Language lang,const ClockSettings& clock,uspmini::ShellyView view,uint16_t bg) {
  using namespace uspmini;
  const auto& s=miniClient.shelly();
  const bool three=ShellyType(clock.miniShellyType)==ShellyType::ThreePhase;
  const uint8_t phase=three?clock.miniShellyPhase%3:0;
  const bool fresh=view==ShellyView::Reported;
  char number[8]="---",line[48];
  if(s.count)USP_SNPRINTF(number,sizeof(number),"%ld",lroundf(s.volts[phase]));
  const auto level=levelText(voltageLevel(s.volts[phase]));
  voltageValue(lang,number,fresh?ink():muted(),bg);
  if(fresh)copyFlashLabel(line,pick(lang,level.uk,level.ru,level.en));
  else if(view==ShellyView::Stale)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("Shelly не відповідає"),
      MINI_LABEL_LITERAL("Shelly не отвечает"),MINI_LABEL_LITERAL("Shelly not answering")));
  else copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("чекаю на Shelly"),
      MINI_LABEL_LITERAL("жду Shelly"),MINI_LABEL_LITERAL("waiting for Shelly")));
  smoothRow(kSmoothText,line,(240-smoothWidth(kSmoothText,line))/2,kScreenEdge,240-kScreenEdge,
            kVoltageLevelTop,fresh?level.color:muted(),bg);
  if(three&&s.count==3)voltagePhases(s,phase,fresh,bg);
  else smoothClearBeside(kSmoothSmall,120,120,kScreenEdge,240-kScreenEdge,kVoltagePhasesTop,bg);
}
#if USP_MINI_HOME_DIAG
/**
 * Diagnostics line of the voltage page: how long ago the last good reading
 * came ("12 с тому") and, after failures, how many failed in a row
 * ("збоїв 3"). Drawn every 10 seconds, so the age keeps moving.
 */
void voltageAge(Language lang,uint16_t bg) {
  using namespace uspmini;
  const auto& s=miniClient.shelly();
  const unsigned fails=miniClient.shellyFails();
  char words[4][8],ago[12],failWord[12],age[24]="",line[56]="";
  const char* const units[4]={words[0],words[1],words[2],words[3]};
  ageWords(lang,words);
  copyFlashLabel(ago,pick(lang,MINI_LABEL_LITERAL("тому"),MINI_LABEL_LITERAL("назад"),MINI_LABEL_LITERAL("ago")));
  copyFlashLabel(failWord,pick(lang,MINI_LABEL_LITERAL("збоїв"),MINI_LABEL_LITERAL("сбоев"),MINI_LABEL_LITERAL("fails")));
  // Only after the first good reading there is an age to show.
  if(s.count)formatShortAge(age,sizeof(age),uint32_t(millis()-s.goodAt)/1000,units);
  if(s.count&&fails)USP_SNPRINTF(line,sizeof(line),"%s %s · %s %u",age,ago,failWord,fails);
  else if(s.count)USP_SNPRINTF(line,sizeof(line),"%s %s",age,ago);
  else if(fails)USP_SNPRINTF(line,sizeof(line),"%s %u",failWord,fails);
  smoothRow(kSmoothSmall,line,(240-smoothWidth(kSmoothSmall,line))/2,kScreenEdge,240-kScreenEdge,
            kVoltageAgeTop,fails?powerGold():muted(),bg);
}
#else
// Built without the diagnostics (NM-TV): no age line.
void voltageAge(Language,uint16_t) {}
#endif  // USP_MINI_HOME_DIAG
#else
// Built without Shelly support: the voltage page is never in the rotation.
void voltageTitle(Language,const ClockSettings&,uint16_t) {}
void drawVoltage(Language,const ClockSettings&,uspmini::ShellyView,uint16_t) {}
void voltageAge(Language,uint16_t) {}
#endif  // USP_MINI_SHELLY
// ---------------------------------------------------------------------------
// Currency page, 240 x 240 (exchange rates, MiniCurrency.h):
//   y   2..22   title "Курси валют" (left) and status dots (right)
//   y  32..48   small clock, as on the voltage page
//   y  55..70   the source: "ПриватБанк · картка", "monobank", "НБУ · офіційний"
//   y  73..88   column names: "купівля", "продаж" (or "курс")
//   y  92..181  one row per chosen currency: "USD   45.05   45.45"
//   y 184..199  when the rates came: "оновлено 16:15", or that they are old
// ---------------------------------------------------------------------------
constexpr int kRateSourceTop=54,kRateHeadTop=72,kRateRowTop=92,kRateRowStep=30;
constexpr int kRateAgeTop=183;
constexpr int kRateBuyRight=128,kRateSellRight=228;   // right edges of the columns
constexpr int kRateCodeX=12,kRateValueLeft=64;        // currency letters; values start

#if USP_MINI_CURRENCY
// Title and the source name, drawn once per full repaint.
void currencyTitle(Language lang,const ClockSettings& clock,uint16_t bg) {
  using namespace uspmini;
  char line[40];
  copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("Курси валют"),
      MINI_LABEL_LITERAL("Курсы валют"),MINI_LABEL_LITERAL("Exchange rates")));
  screenTitle(line,ink(),bg);
  const auto source=CurrencySource(clock.miniCurrencySource);
  if(source==CurrencySource::Mono)strlcpy(line,"monobank",sizeof(line));
  else if(source==CurrencySource::Nbu)copyFlashLabel(line,pick(lang,
      MINI_LABEL_LITERAL("НБУ · офіційний"),MINI_LABEL_LITERAL("НБУ · официальный"),
      MINI_LABEL_LITERAL("NBU · official")));
  else copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("ПриватБанк · картка"),
      MINI_LABEL_LITERAL("ПриватБанк · карта"),MINI_LABEL_LITERAL("PrivatBank · card")));
  smoothCentered(kSmoothSmall,line,kRateSourceTop,muted(),bg);
}
#endif  // USP_MINI_CURRENCY
// Text drawn with its right edge at `right`.
void textRightAt(const SmoothFont& font,const char* text,int right,int top,uint16_t color,uint16_t bg) {
  uspmini::smoothText(font,text,right-uspmini::smoothWidth(font,text),top,color,bg);
}
#if USP_MINI_CURRENCY
// Column names: "купівля" and "продаж" for bank rates, "курс" for the
// National Bank's rate.
void currencyHeads(Language lang,bool official,uint16_t bg) {
  using namespace uspmini;
  char text[24];
  gfxDev()->fillRect(kScreenEdge,kRateHeadTop,240-2*kScreenEdge,kSmoothSmall.inkBottom,bg);
  if(official) {
    copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("курс"),MINI_LABEL_LITERAL("курс"),
        MINI_LABEL_LITERAL("rate")));
    textRightAt(kSmoothSmall,text,kRateSellRight,kRateHeadTop,muted(),bg);
    return;
  }
  copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("купівля"),MINI_LABEL_LITERAL("покупка"),
      MINI_LABEL_LITERAL("buy")));
  textRightAt(kSmoothSmall,text,kRateBuyRight,kRateHeadTop,muted(),bg);
  copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("продаж"),MINI_LABEL_LITERAL("продажа"),
      MINI_LABEL_LITERAL("sell")));
  textRightAt(kSmoothSmall,text,kRateSellRight,kRateHeadTop,muted(),bg);
}
// A value with an optional small mark before it ("крос 11.0196"), centred
// between the currency letters and the right edge: a cross rate or a
// missing rate ("-") does not stand under the buy or sell column.
void rateCentered(const char* mark,const char* value,int top,uint16_t color,uint16_t bg) {
  using namespace uspmini;
  const int gap=mark[0]?6:0;
  const int width=smoothWidth(kSmoothSmall,mark)+gap+smoothWidth(kSmoothCity,value);
  int x=(kRateValueLeft+kRateSellRight-width)/2;
  x=smoothText(kSmoothSmall,mark,x,top+9,muted(),bg)+gap;
  smoothText(kSmoothCity,value,x,top,color,bg);
}
// One row: currency letters, then its rates. Old rates are grey.
void currencyRow(Language lang,int index,const uspmini::CurrencyRow& row,int top,
                 bool fresh,uint16_t bg) {
  using namespace uspmini;
  const uint16_t color=fresh?ink():muted();
  smoothText(kSmoothText,kCurrencyCodes[index],kRateCodeX,top+5,accent(),bg);
  char buy[12],sell[12],mark[16]="";
  switch(row.kind) {
    case RateKind::BuySell:
      // Two large values do not fit side by side: the sell rate (what a
      // card payment costs) is large, the buy rate smaller.
      formatRate(row.buy,2,buy);formatRate(row.sell,2,sell);
      textRightAt(kSmoothText,buy,kRateBuyRight,top+5,color,bg);
      textRightAt(kSmoothCity,sell,kRateSellRight,top,color,bg);
      return;
    case RateKind::Official:
      formatRate(row.buy,4,buy);
      textRightAt(kSmoothCity,buy,kRateSellRight,top,color,bg);
      return;
    case RateKind::Cross:
      copyFlashLabel(mark,pick(lang,MINI_LABEL_LITERAL("крос"),MINI_LABEL_LITERAL("кросс"),
          MINI_LABEL_LITERAL("cross")));
      formatRate(row.buy,4,buy);
      rateCentered(mark,buy,top,color,bg);
      return;
    default:
      rateCentered("","-",top,muted(),bg);
  }
}
// Shown in place of the rows when the source gives none of the chosen
// currencies (only PLN with PrivatBank, or monobank on the ESP8266).
// The user then picks another source or currency in the web page.
void currencyNotGiven(Language lang,uint16_t bg) {
  using namespace uspmini;
  char line[40];
  copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("Джерело не дає"),
      MINI_LABEL_LITERAL("Источник не дает"),MINI_LABEL_LITERAL("This source has no")));
  smoothCentered(kSmoothSmall,line,kRateRowTop+kRateRowStep/2,muted(),bg);
  copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("вибраних валют"),
      MINI_LABEL_LITERAL("выбранных валют"),MINI_LABEL_LITERAL("chosen currency")));
  smoothCentered(kSmoothSmall,line,kRateRowTop+kRateRowStep*3/2,muted(),bg);
}
#endif  // USP_MINI_CURRENCY
// The word of the bottom line before a known date (rateAgeLine()): "курс
// на" for a rate, "ціни на" for fuel prices, "розклад від" for the sports
// calendar, "дані від" for sports tables.
enum class AgeWord : uint8_t { Rate, Prices, Schedule, Tables };
// When data of the age `ageSec` came: "16:15", or "2 д" when it is older than
// a day (a time of day alone would look like today's). Empty while the panel
// does not know the time (`secondOfDay` below 0).
void ageTime(Language lang,uint32_t ageSec,int secondOfDay,char (&when)[16]) {
  when[0]=0;
  if(ageSec>=86400) {
    const unsigned long days=ageSec/86400;
    if(lang==Language::En)USP_SNPRINTF(when,sizeof(when),"%lu d",days);
    else USP_SNPRINTF(when,sizeof(when),"%lu д",days);
  }
  else if(secondOfDay>=0) {
    const int came=int((secondOfDay-int32_t(ageSec)+86400)%86400);
    USP_SNPRINTF(when,sizeof(when),"%02d:%02d",came/3600,came/60%60);
  }
}
// Bottom line: when the rates came ("оновлено 16:15"; the National Bank:
// the day of the rate; fuel: "ціни на" and the day of the prices; sports:
// "розклад від" and the day of the calendar), that they are old (yellow),
// or that there are none.
void rateAgeLine(Language lang,bool known,const char* date,uspmini::RatesAge age,
                 uint32_t ageSec,int secondOfDay,uint16_t bg,AgeWord word=AgeWord::Rate) {
  using namespace uspmini;
  char when[16]="",line[56];
  const bool official=known&&date&&date[0];
  if(official)strlcpy(when,date,sizeof(when));
  else if(known)ageTime(lang,ageSec,secondOfDay,when);
  if(!known)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("немає даних"),
      MINI_LABEL_LITERAL("нет данных"),MINI_LABEL_LITERAL("no data")));
  else if(age!=RatesAge::Fresh)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("застаріло: "),
      MINI_LABEL_LITERAL("устарело: "),MINI_LABEL_LITERAL("old: ")));
  else if(word==AgeWord::Prices)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("ціни на "),
      MINI_LABEL_LITERAL("цены на "),MINI_LABEL_LITERAL("prices of ")));
#if USP_MINI_SPORTS
  // Only a build with the sports screen keeps these words.
  else if(word==AgeWord::Schedule)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("розклад від "),
      MINI_LABEL_LITERAL("расписание от "),MINI_LABEL_LITERAL("schedule of ")));
  else if(word==AgeWord::Tables)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("дані від "),
      MINI_LABEL_LITERAL("данные от "),MINI_LABEL_LITERAL("data of ")));
#endif
  else if(official)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("курс на "),
      MINI_LABEL_LITERAL("курс на "),MINI_LABEL_LITERAL("rate for ")));
  else copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("оновлено "),
      MINI_LABEL_LITERAL("обновлено "),MINI_LABEL_LITERAL("updated ")));
  if(when[0])strlcat(line,when,sizeof(line));
  gfxDev()->fillRect(kScreenEdge,kRateAgeTop,240-2*kScreenEdge,kSmoothSmall.inkBottom,bg);
  smoothCentered(kSmoothSmall,line,kRateAgeTop,known&&age!=RatesAge::Fresh?C_YELLOW:muted(),bg);
}
#if USP_MINI_CURRENCY
// Column names, rows and the bottom line; redrawn when new rates come or
// they become old.
void drawCurrency(Language lang,const ClockSettings& clock,int secondOfDay,uint16_t bg) {
  using namespace uspmini;
  const CurrencyRates* rates=miniClient.currency();
  const bool fresh=rates&&miniClient.currencyAge()==RatesAge::Fresh;
  currencyHeads(lang,CurrencySource(clock.miniCurrencySource)==CurrencySource::Nbu,bg);
  gfxDev()->fillRect(kScreenEdge,kRateRowTop,240-2*kScreenEdge,3*kRateRowStep,bg);
  // Only the chosen currencies that the source gives (review CUR-01):
  // PrivatBank has no PLN, so a chosen PLN gets no empty row there.
  const uint8_t shown=currencyShown(CurrencySource(clock.miniCurrencySource),
                                    clock.miniCurrencyList);
  if(!shown)currencyNotGiven(lang,bg);
  int top=kRateRowTop;
  for(int i=0;i<kCurrencyCount;i++) {
    if(!(shown&(1u<<i)))continue;
    currencyRow(lang,i,rates?rates->rows[i]:CurrencyRow{},top,fresh,bg);
    top+=kRateRowStep;
  }
  rateAgeLine(lang,rates,rates?rates->date:nullptr,miniClient.currencyAge(),
              miniClient.currencyAgeSec(),secondOfDay,bg);
}
#endif  // USP_MINI_CURRENCY

#if USP_MINI_CRYPTO
void cryptoTitle(Language lang,uint16_t bg) {
  using namespace uspmini;
  char title[40];
  copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("Криптовалюти"),
      MINI_LABEL_LITERAL("Криптовалюты"),MINI_LABEL_LITERAL("Crypto")));
  screenTitle(title,ink(),bg);
  smoothCentered(kSmoothSmall,"Kraken · USD",kRateSourceTop,muted(),bg);
}

void drawCrypto(Language lang,uint32_t mask,int secondOfDay,uint16_t bg) {
  using namespace uspmini;
  const CryptoRates* rates=miniClient.crypto();
  const auto age=miniClient.cryptoAge();
  const auto color=age==RatesAge::Fresh?ink():muted();
  gfxDev()->fillRect(kScreenEdge,kRateHeadTop,240-2*kScreenEdge,kRateAgeTop-kRateHeadTop,bg);
  int top=kRateRowTop;
  uint8_t slot=0;
  for(uint8_t i=0;i<kCoinCount&&slot<kCoinSlots;++i) {
    if(!(mask&(1UL<<i)))continue;
    char price[12]="-";
    if(rates&&rates->mask==mask)formatCoinUsd(*rates,slot,price);
    char code[sizeof(CoinEntry::code)];
    memcpy_P(code,&kCoinCatalog[i].code[0],sizeof(code));
    smoothText(kSmoothText,code,kRateCodeX,top+5,accent(),bg);
    const int codeWidth=smoothWidth(kSmoothText,code);
    const auto& font=cryptoLargeFont(codeWidth,smoothWidth(kSmoothCity,price),
                                    kRateCodeX,kRateSellRight)?kSmoothCity:kSmoothText;
    textRightAt(font,price,kRateSellRight,top,color,bg);
    ++slot;
    top+=kRateRowStep;
  }
  rateAgeLine(lang,rates,nullptr,age,miniClient.cryptoAgeSec(),secondOfDay,bg);
}
#endif  // USP_MINI_CRYPTO
#if USP_MINI_FUEL
// ---------------------------------------------------------------------------
// Fuel page, 240 x 240 (prices of filling station chains, MiniFuel.h):
//   y   2..22   title "Пальне" (left) and status dots (right)
//   y  32..48   small clock, as on the voltage page
//   y  56..71   column names: "А-95", "ДП", "Газ"
//   y  76..176  one row per chosen chain (up to four): "WOG 81.90 94.90 59.90",
//               the kopecks in small digits
//   y 184..199  the day of the prices: "ціни на 14.12", or that they are old
// ---------------------------------------------------------------------------
constexpr int kFuelHeadTop=56,kFuelRowTop=76,kFuelRowStep=27;
constexpr int kFuelNameX=6;
// Right edges of the columns, 57 points apart: room for "100.90" too.
constexpr int kFuelRight[uspmini::kFuelKinds]={120,177,234};

// How old the prices on the screen are; Expired also when there are none.
uspmini::RatesAge fuelShownAge() {
  const uspmini::FuelPrices* fuel=miniClient.fuel();
  return fuel?uspmini::fuelAge(int64_t(time(nullptr)),fuel->at):uspmini::RatesAge::Expired;
}
// How old the prices of one chain on the screen are; Expired when none.
uspmini::RatesAge fuelRowAge(int chain) {
  const uspmini::FuelPrices* fuel=miniClient.fuel();
  return fuel?uspmini::fuelChainAge(*fuel,chain,int64_t(time(nullptr))):
      uspmini::RatesAge::Expired;
}
// Changes whenever the fuel rows have to be drawn again: new prices,
// another age class of the file or of one chosen chain, or another choice
// of rows. Bits: 0-6 the choice, 7-20 two bits of age per row, 21-22 the
// age of the newest file, from 23 up the number of the download.
uint32_t fuelDrawKey(const ClockSettings& clock) {
  const uint8_t list=uspmini::shownFuelList(clock.miniFuelList);
  uint32_t rows=0;
  for(int chain=0;chain<uspmini::kFuelChains;chain++)
    if(list&(1u<<chain))rows|=uint32_t(fuelRowAge(chain))<<(2*chain);
  return (miniClient.fuelRevision()<<23)|(uint32_t(fuelShownAge())<<21)|(rows<<7)|list;
}
void fuelTitle(Language lang,uint16_t bg) {
  char title[24];
  uspmini::copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("Пальне"),
      MINI_LABEL_LITERAL("Топливо"),MINI_LABEL_LITERAL("Fuel")));
  screenTitle(title,ink(),bg);
}
// Column names above the prices.
void fuelHeads(Language lang,uint16_t bg) {
  using namespace uspmini;
  char text[16];
  copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("А-95"),MINI_LABEL_LITERAL("А-95"),
      MINI_LABEL_LITERAL("A-95")));
  textRightAt(kSmoothSmall,text,kFuelRight[0],kFuelHeadTop,muted(),bg);
  copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("ДП"),MINI_LABEL_LITERAL("ДТ"),
      MINI_LABEL_LITERAL("diesel")));
  textRightAt(kSmoothSmall,text,kFuelRight[1],kFuelHeadTop,muted(),bg);
  copyFlashLabel(text,pick(lang,MINI_LABEL_LITERAL("Газ"),MINI_LABEL_LITERAL("Газ"),
      MINI_LABEL_LITERAL("LPG")));
  textRightAt(kSmoothSmall,text,kFuelRight[2],kFuelHeadTop,muted(),bg);
}
// A price written as on the board of a filling station: large hryvnias and
// small kopecks ("81" and ".90"), or "-" when there is none. Its right
// edge is at `right`; returns its left edge.
int fuelPrice(uint16_t kopecks,int right,int top,uint16_t color,uint16_t bg) {
  using namespace uspmini;
  char whole[8]="-",part[8]="";
  if(kopecks) {
    USP_SNPRINTF(whole,sizeof(whole),"%u",unsigned(kopecks/100));
    USP_SNPRINTF(part,sizeof(part),".%02u",unsigned(kopecks%100));
  }
  const int partX=right-smoothWidth(kSmoothSmall,part);
  const int x=partX-smoothWidth(kSmoothText,whole);
  smoothText(kSmoothText,whole,x,top,kopecks?color:muted(),bg);
  smoothText(kSmoothSmall,part,partX,top+4,color,bg);
  return x;
}
// One row: the chain, then its three prices. A long chain name is cut
// where the first price begins. The row of the average of Ukraine has a
// translated name, in grey: it is not a chain. The name is short so that it
// fits before the prices whole (the full word would be cut).
void fuelRow(Language lang,int chain,const uint16_t* prices,int top,uint16_t color,
             uint16_t bg) {
  using namespace uspmini;
  int left=240;
  for(int kind=kFuelKinds-1;kind>=0;kind--)
    left=fuelPrice(prices?prices[kind]:0,kFuelRight[kind],top,color,bg);
  // Always false in a build without the average: the compiler drops it.
  const bool average=USP_MINI_FUEL_AVERAGE&&chain==kFuelAverage;
  char title[24]="";
#if USP_MINI_FUEL_AVERAGE
  if(average)copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("Серед."),
      MINI_LABEL_LITERAL("Средн."),MINI_LABEL_LITERAL("Average")));
#endif
  char name[24];
  fitText(kSmoothSmall,average?title:kFuelChainList[chain].title,name,left-kFuelNameX-4);
  smoothText(kSmoothSmall,name,kFuelNameX,top+3,average?muted():accent(),bg);
}
// Column names, rows and the bottom line; redrawn when fuelDrawKey() changes.
// Each row has the colour of its own age: a chain the collector could not
// read lately is grey beside fresh ones, and a chain older than a week
// shows dashes. The bottom line tells when the file was made.
void drawFuel(Language lang,const ClockSettings& clock,uint16_t bg) {
  using namespace uspmini;
  const RatesAge age=fuelShownAge();
  const FuelPrices* fuel=age==RatesAge::Expired?nullptr:miniClient.fuel();
  gfxDev()->fillRect(kScreenEdge,kFuelHeadTop,240-2*kScreenEdge,kRateAgeTop-kFuelHeadTop,bg);
  fuelHeads(lang,bg);
  int top=kFuelRowTop;
  const uint8_t list=shownFuelList(clock.miniFuelList);
  for(int chain=0;chain<kFuelChains;chain++) {
    if(!(list&(1u<<chain)))continue;
    const RatesAge rowAge=fuel?fuelRowAge(chain):RatesAge::Expired;
    fuelRow(lang,chain,rowAge==RatesAge::Expired?nullptr:fuel->price[chain],top,
            rowAge==RatesAge::Fresh?ink():muted(),bg);
    top+=kFuelRowStep;
  }
  // The day and time the prices were collected, by the panel's clock.
  char when[16]="";
  if(fuel)dayAndTime(fuel->at,when);
  rateAgeLine(lang,fuel,when,age,0,-1,bg,AgeWord::Prices);
}
#else
// Built without the fuel screen: it is never in the rotation.
uint32_t fuelDrawKey(const ClockSettings&) { return 0; }
void fuelTitle(Language,uint16_t) {}
void drawFuel(Language,const ClockSettings&,uint16_t) {}
#endif  // USP_MINI_FUEL
#if USP_MINI_SPORTS
// ---------------------------------------------------------------------------
// Sports page, 240 x 240. It has several views (MiniSportsTables.h), one
// for each turn of the screen; the title, the clock and the bottom line are
// in the same places in all of them. The race calendar, the next Formula 1
// weekend (MiniSports.h):
//   y   2..22   title "Формула 1" (left) and status dots (right)
//   y  32..48   small clock, as on the voltage page
//   y  56..72   the weekend: "Australian GP"
//   y  78..94   time left until the next session: "через 2 дн 5 год"
//   y 102..181  one row per session (up to five): "Пт 13:30  Тренування 1";
//               started sessions grey, the next one in the accent colour
//   y 183..198  the day of the calendar: "розклад від 14.12 10:00", or that
//               it is old
// The screen says only when a session is planned to start; it never says
// that a session is running or over.
// ---------------------------------------------------------------------------
constexpr int kSportsNameTop=56,kSportsCountTop=78,kSportsRowTop=102,kSportsRowStep=16;
constexpr int kSportsDayX=8,kSportsSessionX=86;

// The view (MiniSportsTables.h) that the sports screen shows; the clock
// settings say which views the owner chose.
uint8_t chosenSportsViews(const ClockSettings& clock) {
  return uspmini::shownSportsViews(clock.miniSportsViews,clock.miniFootball);
}
// When the file behind `view` was made; 0 when there is none yet.
uint32_t sportsMadeAt(uspmini::SportsView view) {
  using namespace uspmini;
  if(view==SportsView::Calendar)return miniClient.sports()?miniClient.sports()->at:0;
  if(sportsViewBit(view)&kSportsF1Views)
    return miniClient.f1Tables()?miniClient.f1Tables()->at:0;
  return miniClient.football()?miniClient.football()->at:0;
}
uspmini::RatesAge sportsShownAge(uspmini::SportsView view) {
  const uint32_t at=sportsMadeAt(view);
  return at?uspmini::sportsAge(int64_t(time(nullptr)),at):uspmini::RatesAge::Expired;
}
// Changes whenever the view has to be drawn again apart from the minute: a
// new file, or another age class of it. Bits: 0-1 the age, from 2 up the
// number of the download.
uint32_t sportsDrawKey(uspmini::SportsView view) {
  return (miniClient.sportsRevision()<<2)|uint32_t(sportsShownAge(view));
}
// The football competitions (uspmini::Football) in Ukrainian, Russian and
// English. A table in flash: a switch() over them would take RAM.
const char kFootballNames[uspmini::kFootballCount][3][33] PROGMEM={
  {"Ліга чемпіонів","Лига чемпионов","Champions League"},
  {"Єврокубки","Еврокубки","Ukraine in Europe"},
  {"Ліга Європи","Лига Европы","Europa League"},
  {"Ліга конференцій","Лига конференций","Conference League"},
  {"Premier League","Premier League","Premier League"},
  {"Bundesliga","Bundesliga","Bundesliga"},
};
// Name of a football competition in the screen's language, in flash.
const char* footballName(Language lang,uint8_t football) {
  const auto& names=kFootballNames[football<uspmini::kFootballCount?football:0];
  return pick(lang,names[0],names[1],names[2]);
}
void sportsTitle(Language lang,uspmini::SportsView view,uint8_t football,uint16_t bg) {
  char title[40];
  const bool ball=uspmini::sportsViewBit(view)&uspmini::kSportsFootballViews;
  uspmini::copyFlashLabel(title,view==uspmini::SportsView::Events?
      pick(lang,MINI_LABEL_LITERAL("Події"),MINI_LABEL_LITERAL("События"),
           MINI_LABEL_LITERAL("Events")):view==uspmini::SportsView::Meds?
      pick(lang,MINI_LABEL_LITERAL("Ліки"),MINI_LABEL_LITERAL("Лекарства"),
           MINI_LABEL_LITERAL("Medicines")):ball?footballName(lang,football):
      pick(lang,MINI_LABEL_LITERAL("Формула 1"),MINI_LABEL_LITERAL("Формула 1"),
           MINI_LABEL_LITERAL("Formula 1")));
  screenTitle(title,ink(),bg);
}
// Name of a session kind in the screen's language. The three practice
// sessions share one name; sportsRow() adds their number.
const char* sportsSessionName(Language lang,uint8_t kind) {
  switch(uspmini::SportsSession(kind)) {
    case uspmini::SportsSession::Practice1:
    case uspmini::SportsSession::Practice2:
    case uspmini::SportsSession::Practice3:return pick(lang,MINI_LABEL_LITERAL("Тренування"),
        MINI_LABEL_LITERAL("Тренировка"),MINI_LABEL_LITERAL("Practice"));
    case uspmini::SportsSession::SprintQualifying:return pick(lang,
        MINI_LABEL_LITERAL("Спринт-кваліф."),MINI_LABEL_LITERAL("Спринт-квалиф."),
        MINI_LABEL_LITERAL("Sprint qualifying"));
    case uspmini::SportsSession::Sprint:return pick(lang,MINI_LABEL_LITERAL("Спринт"),
        MINI_LABEL_LITERAL("Спринт"),MINI_LABEL_LITERAL("Sprint"));
    case uspmini::SportsSession::Qualifying:return pick(lang,MINI_LABEL_LITERAL("Кваліфікація"),
        MINI_LABEL_LITERAL("Квалификация"),MINI_LABEL_LITERAL("Qualifying"));
    default:return pick(lang,MINI_LABEL_LITERAL("Гонка"),MINI_LABEL_LITERAL("Гонка"),
        MINI_LABEL_LITERAL("Race"));
  }
}
// One session row: week day and time by the panel's clock, then the
// session name, cut where the screen ends.
void sportsRow(Language lang,uint8_t kind,uint32_t start,int top,uint16_t color,uint16_t bg) {
  using namespace uspmini;
  {
    const time_t at=time_t(start);
    struct tm local;
    localtime_r(&at,&local);
    char day[8],line[16];
    // The same short week day names as the clock screen's date line.
    strncpy_P(day,kShortWeekdays[lang==Language::Uk?0:lang==Language::Ru?1:2][unsigned(local.tm_wday)%7],
              sizeof(day));
    day[sizeof(day)-1]=0;
    USP_SNPRINTF(line,sizeof(line),"%s %02d:%02d",day,local.tm_hour,local.tm_min);
    smoothText(kSmoothSmall,line,kSportsDayX,top,color,bg);
  }
  char name[40];
  copyFlashLabel(name,sportsSessionName(lang,kind));
  // Practice 1, 2 or 3: the number after the name.
  if(kind<=uint8_t(SportsSession::Practice3)) {
    const size_t used=strlen(name);   // the longest name is far below 37 bytes
    name[used]=' ';
    name[used+1]=char('1'+kind);
    name[used+2]=0;
  }
  fitText(kSmoothSmall,name,name,240-kScreenEdge-kSportsSessionX);
  smoothText(kSmoothSmall,name,kSportsSessionX,top,color,bg);
}
// The line under the weekend name: time left until the next session
// ("через 2 дн 5 год"), that the time is not known yet, or that no
// session of this weekend is left.
void sportsCountdown(Language lang,const uspmini::SportsWeekend& weekend,int next,
                     bool valid,int64_t now,uint16_t bg) {
  using namespace uspmini;
  char line[48];
  uint16_t color=ink();
  if(!valid) {
    copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("час невідомий"),
        MINI_LABEL_LITERAL("время неизвестно"),MINI_LABEL_LITERAL("time not synced")));
    color=C_YELLOW;
  } else if(next<0) {
    copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("сесій більше немає"),
        MINI_LABEL_LITERAL("сессий больше нет"),MINI_LABEL_LITERAL("no sessions left")));
    color=muted();
  } else {
    // The same short words for days, hours and minutes as the ages on the
    // diagnostics screen: "дн", "год", "хв".
    char words[4][8];
    ageWords(lang,words);
    const char* const units[3]={words[3],words[2],words[1]};
    copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("через "),
        MINI_LABEL_LITERAL("через "),MINI_LABEL_LITERAL("in ")));
    const size_t used=strlen(line);
    formatSportsCountdown(int64_t(weekend.start[next])-now,units,line+used,sizeof(line)-used);
  }
  smoothCentered(kSmoothText,line,kSportsCountTop,color,bg);
}
// The weekend: its name, the countdown and one row per session.
void sportsWeekend(Language lang,const uspmini::SportsWeekend& weekend,bool valid,
                   int64_t now,uint16_t bg) {
  using namespace uspmini;
  {
    char name[kSportsNameBytes];
    fitText(kSmoothText,weekend.name,name,240-2*kScreenEdge);
    smoothCentered(kSmoothText,name,kSportsNameTop,accent(),bg);
  }
  const int next=valid?sportsNextSession(weekend,now):-1;
  sportsCountdown(lang,weekend,next,valid,now,bg);
  for(int i=0;i<weekend.count;i++) {
    const bool started=valid&&(next<0||i<next);
    const uint16_t color=i==next?accent():started?muted():ink();
    sportsRow(lang,weekend.kind[i],weekend.start[i],kSportsRowTop+i*kSportsRowStep,color,bg);
  }
}
// The race calendar: the weekend to show, or that none is planned.
void drawSportsCalendar(Language lang,bool valid,uint16_t bg) {
  using namespace uspmini;
  const int64_t now=int64_t(time(nullptr));
  const SportsSchedule* sports=miniClient.sports();
  const SportsWeekend* weekend=sports?sportsShownWeekend(*sports,now):nullptr;
  if(weekend)sportsWeekend(lang,*weekend,valid,now,bg);
  else if(sports) {
    char line[48];
    copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("гонок поки немає"),
        MINI_LABEL_LITERAL("гонок пока нет"),MINI_LABEL_LITERAL("no races planned")));
    smoothCentered(kSmoothText,line,kSportsCountTop,muted(),bg);
  }
}
// A table (race result, standings, league table):
//   y  56..76   its heading: "Abu Dhabi GP", "Гонщики 2026"
//   y  80..180  up to five rows: "1  Verstappen      395"
constexpr int kTableHeadTop=56,kTableRowTop=80,kTableRowStep=20;
constexpr int kTablePlaceX=8,kTableNameX=28,kTableRight=234;
void drawSportsTable(const char* head,const uspmini::SportsTable& table,uint16_t bg) {
  using namespace uspmini;
  smoothCentered(kSmoothText,head,kTableHeadTop,accent(),bg);
  for(int i=0;i<table.count;i++) {
    const SportsTable::Row& row=table.rows[i];
    const int top=kTableRowTop+i*kTableRowStep;
    const char place[2]={char('1'+i),0};
    smoothText(kSmoothText,place,kTablePlaceX,top,muted(),bg);
    const int left=kTableRight-smoothWidth(kSmoothText,row.value);
    smoothText(kSmoothText,row.value,left,top,ink(),bg);
    char name[kTableNameBytes];
    fitText(kSmoothText,row.name,name,left-kTableNameX-6);
    smoothText(kSmoothText,name,kTableNameX,top,ink(),bg);
  }
}
// The heading of a table and the table itself. The result of a race is
// headed by the race alone; the others say what they are.
void drawSportsStandings(Language lang,uspmini::SportsView view,uint16_t bg) {
  using namespace uspmini;
  char head[24+kTableTitleBytes]="";
  const F1Tables* f1=miniClient.f1Tables();
  const FootballBoard* football=miniClient.football();
  const SportsTable* table=nullptr;
  if(view==SportsView::League) {
    if(football)table=&football->table;
    copyFlashLabel(head,pick(lang,MINI_LABEL_LITERAL("Таблиця "),MINI_LABEL_LITERAL("Таблица "),
        MINI_LABEL_LITERAL("Table ")));
  } else if(view==SportsView::Drivers) {
    if(f1)table=&f1->drivers;
    copyFlashLabel(head,pick(lang,MINI_LABEL_LITERAL("Гонщики "),MINI_LABEL_LITERAL("Гонщики "),
        MINI_LABEL_LITERAL("Drivers ")));
  } else if(view==SportsView::Teams) {
    if(f1)table=&f1->teams;
    copyFlashLabel(head,pick(lang,MINI_LABEL_LITERAL("Команди "),MINI_LABEL_LITERAL("Команды "),
        MINI_LABEL_LITERAL("Teams ")));
  } else if(f1)table=&f1->race;
  if(!table)return;
  strlcat(head,table->title,sizeof(head));
  drawSportsTable(head,*table,bg);
}
// Football matches, two lines each and up to four of them from y 56:
//   "Сб 19.12 21:00"          muted
//   "Shakhtar - Milan    2:1" the result once the match is over
// A match that should have started and has no result yet is grey: the panel
// does not know if it is still played.
constexpr int kMatchTop=56,kMatchStep=31,kMatchLine=15;
// "Сб 19.12 21:00" by the panel's clock, without the time for a whole day.
void weekDayAndDate(Language lang,const struct tm& local,bool withTime,char (&out)[40]) {
  char day[8];
  strncpy_P(day,uspmini::kShortWeekdays[lang==Language::Uk?0:lang==Language::Ru?1:2]
                                       [unsigned(local.tm_wday)%7],sizeof(day));
  day[sizeof(day)-1]=0;
  USP_SNPRINTF(out,sizeof(out),"%s %02d.%02d",day,local.tm_mday,local.tm_mon+1);
  if(!withTime)return;
  const size_t used=strlen(out);
  USP_SNPRINTF(out+used,sizeof(out)-used," %02d:%02d",local.tm_hour,local.tm_min);
}
void drawFootballMatch(Language lang,const uspmini::FootballMatch& match,int top,
                       bool started,uint16_t bg) {
  using namespace uspmini;
  {
    const time_t at=time_t(match.start);
    struct tm local;
    localtime_r(&at,&local);
    char line[40];
    weekDayAndDate(lang,local,true,line);
    smoothText(kSmoothSmall,line,kSportsDayX,top,muted(),bg);
  }
  int right=240-kScreenEdge;
  if(match.over) {
    char goals[8];
    USP_SNPRINTF(goals,sizeof(goals),"%u:%u",unsigned(match.goals[0]),unsigned(match.goals[1]));
    right-=smoothWidth(kSmoothText,goals);
    smoothText(kSmoothText,goals,right,top+kMatchLine-5,accent(),bg);
    right-=6;
  }
  char teams[2*kTeamBytes+3];
  USP_SNPRINTF(teams,sizeof(teams),"%s - %s",match.home,match.away);
  fitText(kSmoothSmall,teams,teams,right-kSportsDayX);
  smoothText(kSmoothSmall,teams,kSportsDayX,top+kMatchLine,
             started&&!match.over?muted():ink(),bg);
}
void drawFootballMatches(Language lang,bool valid,uint16_t bg) {
  using namespace uspmini;
  const FootballBoard* board=miniClient.football();
  if(!board)return;
  const int64_t now=int64_t(time(nullptr));
  for(int i=0;i<board->count;i++) {
    const FootballMatch& match=board->matches[i];
    drawFootballMatch(lang,match,kMatchTop+i*kMatchStep,valid&&int64_t(match.start)<=now,bg);
  }
  if(board->count)return;
  char line[48];
  copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("матчів поки немає"),
      MINI_LABEL_LITERAL("матчей пока нет"),MINI_LABEL_LITERAL("no matches planned")));
  smoothCentered(kSmoothText,line,kSportsCountTop,muted(),bg);
}
#if USP_MINI_EVENTS
// The owner's next events, in the places of the football matches:
//   "Сб 19.12 18:30 · завтра"
//   "Стоматолог"
// The days are counted by the date: "tomorrow" may be ten minutes away.
void drawEventRow(Language lang,const uspmini::NextEvent& event,time_t now,int top,uint16_t bg) {
  using namespace uspmini;
  struct tm local,today;
  localtime_r(&event.start,&local);
  localtime_r(&now,&today);
  char line[40];
  weekDayAndDate(lang,local,!event.wholeDay,line);
  int x=smoothText(kSmoothSmall,line,kSportsDayX,top,muted(),bg);
  const long days=long(localSeconds(local)/86400-localSeconds(today)/86400);
  if(days==0)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL(" · сьогодні"),
      MINI_LABEL_LITERAL(" · сегодня"),MINI_LABEL_LITERAL(" · today")));
  else if(days==1)copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL(" · завтра"),
      MINI_LABEL_LITERAL(" · завтра"),MINI_LABEL_LITERAL(" · tomorrow")));
  else if(lang==Language::En)USP_SNPRINTF(line,sizeof(line)," · in %ld d",days);
  else USP_SNPRINTF(line,sizeof(line)," · через %ld дн",days);
  smoothText(kSmoothSmall,line,x,top,days<=1?accent():muted(),bg);
  char text[kEventTextBytes+1];
  fitText(kSmoothSmall,event.text,text,240-kScreenEdge-kSportsDayX);
  smoothText(kSmoothSmall,text,kSportsDayX,top+kMatchLine,ink(),bg);
}
void drawEvents(Language lang,const ClockSettings& clock,bool valid,uint16_t bg) {
  using namespace uspmini;
  const time_t now=time(nullptr);
  NextEvent events[kMatchRows];
  const int count=valid?nextEvents(clock.miniEvents.c_str(),g_miniMode.homeEvents(),now,events):0;
  for(int i=0;i<count;i++)drawEventRow(lang,events[i],now,kMatchTop+i*kMatchStep,bg);
  if(count)return;
  char line[48];
  copyFlashLabel(line,valid?pick(lang,MINI_LABEL_LITERAL("подій немає"),
      MINI_LABEL_LITERAL("событий нет"),MINI_LABEL_LITERAL("no events")):
      pick(lang,MINI_LABEL_LITERAL("час невідомий"),
      MINI_LABEL_LITERAL("время неизвестно"),MINI_LABEL_LITERAL("time not synced")));
  smoothCentered(kSmoothText,line,kSportsCountTop,muted(),bg);
}
#else
void drawEvents(Language,const ClockSettings&,bool,uint16_t) {}
#endif
#if USP_MINI_MEDS
// `text` in the 13 px font up to `right`. One that is too long ends with
// "...": a dose that is only partly on the screen must not look whole.
template <size_t N>
void wholeOrDots(const char* text,int x,int top,int right,uint16_t color,uint16_t bg,char (&room)[N]) {
  using namespace uspmini;
  char dots[4];
  copyFlashLabel(dots,MINI_LABEL_LITERAL("..."));
  if(x+smoothWidth(kSmoothSmall,text)<=right)strlcpy(room,text,N);
  else {
    fitText(kSmoothSmall,text,room,right-x-smoothWidth(kSmoothSmall,dots));
    strlcat(room,dots,N);
  }
  smoothText(kSmoothSmall,room,x,top,color,bg);
}
// What stands beside the time of a dose in the list; nullptr: nothing.
const char* doseStateLabel(Language lang,uspmini::DoseState state) {
  using uspmini::DoseState;
  if(state==DoseState::Due)return pick(lang,MINI_LABEL_LITERAL(" · час прийняти"),
      MINI_LABEL_LITERAL(" · пора принять"),MINI_LABEL_LITERAL(" · take it now"));
  if(state==DoseState::Later)return pick(lang,MINI_LABEL_LITERAL(" · відкладено"),
      MINI_LABEL_LITERAL(" · отложено"),MINI_LABEL_LITERAL(" · put off"));
  if(state==DoseState::Missed)return pick(lang,MINI_LABEL_LITERAL(" · не підтверджено"),
      MINI_LABEL_LITERAL(" · не подтверждено"),MINI_LABEL_LITERAL(" · not confirmed"));
  return nullptr;
}
// The name of a medicine; with "hide the names" only that it is one.
void doseName(Language lang,const uspmini::DoseRow& row,bool hidden,char (&out)[100]) {
  using namespace uspmini;
  if(hidden)copyFlashLabel(out,pick(lang,MINI_LABEL_LITERAL("Ліки"),
      MINI_LABEL_LITERAL("Лекарство"),MINI_LABEL_LITERAL("Medicine")));
  else USP_SNPRINTF(out,sizeof(out),"%.*s",int(row.nameBytes),row.line);
}
// "08:00" at `x`; returns where the next text begins.
int doseTime(const uspmini::DoseRow& row,int x,int top,uint16_t bg) {
  const unsigned minute=unsigned(row.dose.plan%1440);
  char line[8];
  USP_SNPRINTF(line,sizeof(line),"%02u:%02u",minute/60,minute%60);
  return uspmini::smoothText(kSmoothSmall,line,x,top,muted(),bg);
}
// One dose of the list in two lines, `top` is the upper one:
//   "08:00 · відкладено"
//   "Вітамін D, 1 таблетка"   without the dose when both do not fit
void drawDose(Language lang,const uspmini::DoseRow& row,bool hidden,int top,uint16_t bg) {
  using namespace uspmini;
  const int x=doseTime(row,kSportsDayX,top,bg),right=240-kScreenEdge;
  char line[100],room[100];
  if(const char* state=doseStateLabel(lang,row.dose.state)) {
    copyFlashLabel(line,state);
    smoothText(kSmoothSmall,line,x,top,C_YELLOW,bg);
  }
  doseName(lang,row,hidden,line);
  const int dose=row.textBytes-row.nameBytes-1;
  if(dose&&!hidden) {
    const size_t name=strlen(line);
    USP_SNPRINTF(line+name,sizeof(line)-name,", %.*s",dose,row.line+row.nameBytes+1);
    if(kSportsDayX+smoothWidth(kSmoothSmall,line)>right)line[name]=0;
  }
  wholeOrDots(line,kSportsDayX,top+kMatchLine,right,ink(),bg,room);
}
// The medicines of today on the sports screen, in the places of the events.
// An answered dose leaves the list.
void drawMeds(Language lang,const ClockSettings& clock,bool valid,uint16_t bg) {
  using namespace uspmini;
  DoseRow rows[kDoseRows];
  const DoseNotes* notes=valid?g_miniMode.doseNotes(clock):nullptr;
  const int count=notes?doseRows(clock.miniMeds.c_str(),*notes,time(nullptr),false,rows):0;
  for(int i=0;i<count&&i<kDoseRows;i++)
    drawDose(lang,rows[i],clock.miniMedsPrivate,kMatchTop+i*kMatchStep,bg);
  if(count)return;
  char line[48];
  copyFlashLabel(line,valid?pick(lang,MINI_LABEL_LITERAL("на сьогодні все"),
      MINI_LABEL_LITERAL("на сегодня всё"),MINI_LABEL_LITERAL("nothing left today")):
      pick(lang,MINI_LABEL_LITERAL("час невідомий"),
      MINI_LABEL_LITERAL("время неизвестно"),MINI_LABEL_LITERAL("time not synced")));
  smoothCentered(kSmoothText,line,kSportsCountTop,muted(),bg);
}
#else
void drawMeds(Language,const ClockSettings&,bool,uint16_t) {}
#endif
// Everything under the clock; redrawn once a minute and when
// sportsDrawKey() changes.
void drawSports(Language lang,const ClockSettings& clock,uspmini::SportsView view,bool valid,uint16_t bg) {
  using namespace uspmini;
  gfxDev()->fillRect(kScreenEdge,kSportsNameTop,240-2*kScreenEdge,kRateAgeTop-kSportsNameTop,bg);
  if(view==SportsView::Events){drawEvents(lang,clock,valid,bg);return;}
  if(view==SportsView::Meds){drawMeds(lang,clock,valid,bg);return;}
  if(view==SportsView::Calendar)drawSportsCalendar(lang,valid,bg);
  else if(view==SportsView::Matches)drawFootballMatches(lang,valid,bg);
  else drawSportsStandings(lang,view,bg);
  const uint32_t at=sportsMadeAt(view);
  char when[16]="";
  if(at)dayAndTime(at,when);
  rateAgeLine(lang,at!=0,when,sportsShownAge(view),0,-1,bg,
              view==SportsView::Calendar?AgeWord::Schedule:AgeWord::Tables);
}
#else
// Built without the sports screen: it is never in the rotation.
uint8_t chosenSportsViews(const ClockSettings&) { return uspmini::kSportsViewsDefault; }
uint32_t sportsDrawKey(uspmini::SportsView) { return 0; }
void sportsTitle(Language,uspmini::SportsView,uint8_t,uint16_t) {}
void drawSports(Language,const ClockSettings&,uspmini::SportsView,bool,uint16_t) {}
#endif  // USP_MINI_SPORTS
#if USP_MINI_ALERT_MAP
// ---------------------------------------------------------------------------
// Alert map page, 240 x 240 (MiniAlertMap.h, docs/ALERT_MAP.md):
//   y   2..22   title "Тривоги" (left), HH:MM, status dots (right)
//   y  26..179  Ukraine; every region in the colour of its alert, the
//               panel's own region with a white line around it. In the empty
//               corner below on the left: "8/26" (areas with an alert) and
//               the name of the source.
//               With "threat signs" on, small signs in the regions
//               With "occupied territory" on, dark dots on it, and what
//               they mean in the corner below on the right
//   y 183..198  when the levels came: "оновлено 14:25"; with the signs also
//               when the targets came: "рівні 14:25  цілі 14:23"
// The same page with one region (MiniMapViews.h tells which view is shown):
//   y  25..44   name of the region
//   y  48..179  left: the region; right: its level and the kinds of threats
// Without levels, or with old ones, the whole map is grey: a level that may
// have changed is not shown. Old kinds only take the signs away, and the
// bottom line then says "цілі невідомі".
// ---------------------------------------------------------------------------
constexpr int kMapTop=26,kMapLeft=kScreenEdge;
constexpr int kMapClockX=112,kMapClockY=5;
constexpr int kMapNoteX=8,kMapCountTop=140,kMapSourceTop=162;
constexpr int kOblastNameTop=25,kOblastTop=48,kOblastLeft=kScreenEdge;
constexpr int kOblastTextX=117,kOblastRow=16;   // the column on the right
constexpr int kLegendTop=163,kLegendBox=11,kLegendGap=3;

// Changes whenever the map has to be drawn again: other levels or kinds, or
// some that came or became old.
uint32_t mapDrawKey() {
  return (miniClient.alertMapRevision()+miniClient.mapKindsRevision())<<2|
         uint32_t(miniClient.mapKinds()!=nullptr)<<1|uint32_t(miniClient.alertMapFresh());
}
void mapTitle(Language lang,uint16_t bg) {
  char title[24];
  uspmini::copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("Тривоги"),
      MINI_LABEL_LITERAL("Тревоги"),MINI_LABEL_LITERAL("Alerts")));
  screenTitle(title,ink(),bg);
}
// The colours of both views: all grey without fresh levels.
uspmini::MapInks mapInks(bool fresh,uint16_t bg) {
  const uint16_t grey=gfxTint(0x2945);
  if(!fresh)return {bg,gfxTint(0x528A),muted(),{grey,grey,grey},C_BLACK};
  return {bg,gfxTint(0x6BD1),C_WHITE,
          {gfxTint(0x2A8A),gfxTint(0xF5E4),gfxTint(0xD9A8)},C_BLACK};
}
// What the dots on the occupied territory mean: a small box with the same
// dots and a word, on the right side of the screen.
void occupiedLegend(Language lang,const uspmini::MapInks& inks,uint16_t bg) {
  using namespace uspmini;
  char word[16];
  copyFlashLabel(word,pick(lang,MINI_LABEL_LITERAL("ТОТ"),MINI_LABEL_LITERAL("ВОТ"),
      MINI_LABEL_LITERAL("occ.")));
  const int text=240-kScreenEdge-smoothWidth(kSmoothSmall,word),box=text-kLegendGap-kLegendBox;
  auto* g=gfxDev();
  g->fillRect(box,kLegendTop,kLegendBox,kLegendBox,inks.level[0]);
  for(int y=0;y<kLegendBox;++y)
    for(int x=0;x<kLegendBox;++x)
      if(occupiedDot(x,y))g->drawPixel(box+x,kLegendTop+y,inks.occupied);
  g->drawRect(box,kLegendTop,kLegendBox,kLegendBox,inks.border);
  smoothText(kSmoothSmall,word,text,kLegendTop-1,muted(),bg);
}
// The map and the notes in its corners.
void drawMap(Language lang,bool occupied,uint16_t bg) {
  using namespace uspmini;
  const bool fresh=miniClient.alertMapFresh();
  const MapInks inks=mapInks(fresh,bg);
  const AlertMap* map=miniClient.alertMap();
  drawAlertMap(map?*map:AlertMap{},inks,mapArea(miniClient.alertRegion()),occupied,
               kMapLeft,kMapTop);
  if(occupied)occupiedLegend(lang,inks,bg);
  smoothText(kSmoothSmall,"NEPTUN",kMapNoteX,kMapSourceTop,muted(),bg);
  if(const AreaKinds* kinds=miniClient.mapKinds())
    for(uint8_t area=1;area<=kMapAreas;++area)drawAreaSigns(kinds->of(area),area,kMapLeft,kMapTop);
  if(!fresh)return;
  char count[8];
  USP_SNPRINTF(count,sizeof(count),"%u/%u",unsigned(map->alerts()),unsigned(kMapAreas));
  smoothText(kSmoothText,count,kMapNoteX,kMapCountTop,ink(),bg);
}
// One line of the column on the right, shortened when it is too long.
void oblastLine(const char* text,int x,int y,uint16_t color,uint16_t bg) {
  char flat[32],shown[32];
  uspmini::copyFlashLabel(flat,text);
  fitText(kSmoothSmall,flat,shown,240-kScreenEdge-x);
  uspmini::smoothText(kSmoothSmall,shown,x,y,color,bg);
}
// The level of the region: "Червона, уся область", or "Червона, у районах"
// when it is only in some districts. No record is not an all-clear.
void oblastLevel(Language lang,const uspmini::AlertMap& map,uint8_t area,uint16_t bg) {
  const uint8_t part=map.districts(area),level=part?part:map.whole(area);
  const int x=kOblastTextX,y=kOblastTop;
  if(!level) {
    oblastLine(pick(lang,MINI_LABEL_LITERAL("Тривогу"),MINI_LABEL_LITERAL("О тревоге"),
        MINI_LABEL_LITERAL("No alert")),x,y,muted(),bg);
    oblastLine(pick(lang,MINI_LABEL_LITERAL("не вказано"),MINI_LABEL_LITERAL("не сообщено"),
        MINI_LABEL_LITERAL("reported")),x,y+kOblastRow,muted(),bg);
    return;
  }
  oblastLine(level==2?pick(lang,MINI_LABEL_LITERAL("Червона"),MINI_LABEL_LITERAL("Красная"),
      MINI_LABEL_LITERAL("Red alert")):pick(lang,MINI_LABEL_LITERAL("Жовта"),
      MINI_LABEL_LITERAL("Жёлтая"),MINI_LABEL_LITERAL("Yellow alert")),
      x,y,gfxTint(level==2?0xFB2C:0xF5E4),bg);
  oblastLine(part?pick(lang,MINI_LABEL_LITERAL("у районах"),MINI_LABEL_LITERAL("в районах"),
      MINI_LABEL_LITERAL("in districts")):area==uspmini::kMapAreas?pick(lang,
      MINI_LABEL_LITERAL("усе місто"),MINI_LABEL_LITERAL("весь город"),
      MINI_LABEL_LITERAL("whole city")):pick(lang,MINI_LABEL_LITERAL("уся область"),
      MINI_LABEL_LITERAL("вся область"),MINI_LABEL_LITERAL("whole region")),
      x,y+kOblastRow,ink(),bg);
}
// The kinds of threats in the region, the most dangerous first. `kinds` is
// nullptr when they are not known.
void oblastKinds(Language lang,const uspmini::AreaKinds* kinds,uint8_t area,uint16_t bg) {
  using namespace uspmini;
  int y=kOblastTop+2*kOblastRow+6;
  const uint8_t seen=kinds?kinds->of(area):0;
  if(!seen) {
    oblastLine(kinds?pick(lang,MINI_LABEL_LITERAL("Цілі"),MINI_LABEL_LITERAL("Цели"),
        MINI_LABEL_LITERAL("No targets")):pick(lang,MINI_LABEL_LITERAL("Типи загроз"),
        MINI_LABEL_LITERAL("Типы угроз"),MINI_LABEL_LITERAL("Threats")),
        kOblastTextX,y,muted(),bg);
    oblastLine(kinds?pick(lang,MINI_LABEL_LITERAL("не вказані"),MINI_LABEL_LITERAL("не указаны"),
        MINI_LABEL_LITERAL("reported")):pick(lang,MINI_LABEL_LITERAL("невідомі"),
        MINI_LABEL_LITERAL("неизвестны"),MINI_LABEL_LITERAL("unknown")),
        kOblastTextX,y+kOblastRow,muted(),bg);
    return;
  }
  for(int rank=0;rank<kThreatKinds;++rank) {
    const uint8_t kind=threatAt(rank);
    if(!(seen&kind))continue;
    drawThreatSign(kind,kOblastTextX,y+1);
    oblastLine(kind==Other?pick(lang,MINI_LABEL_LITERAL("ІНШЕ"),MINI_LABEL_LITERAL("ДРУГОЕ"),
        MINI_LABEL_LITERAL("OTHER")):kind==Bomb&&lang==Language::En?MINI_LABEL_LITERAL("BOMBS"):
        causeName(lang,kind),kOblastTextX+kSignSize+2,y,ink(),bg);
    y+=kOblastRow;
  }
}
// The enlarged region with its name, level and threats.
void drawOblastView(Language lang,uint16_t region,bool withKinds,bool occupied,uint16_t bg) {
  using namespace uspmini;
  const uint8_t area=mapArea(region);
  const bool fresh=miniClient.alertMapFresh();
  const AlertMap* known=miniClient.alertMap();
  const AlertMap map=known?*known:AlertMap{};
  char name[64];
  oblastName(region,lang,name,sizeof(name));
  fitCentered(name,kOblastNameTop,ink(),bg);
  gfxDev()->fillRect(kOblastTextX,kOblastTop,240-kScreenEdge-kOblastTextX,kOblastHeight,bg);
  const MapInks inks=mapInks(fresh,bg);
  const bool dots=drawOblast(map,inks,area,occupied,kOblastLeft,kOblastTop);
  if(fresh)oblastLevel(lang,map,area,bg);
  const AreaKinds* kinds=withKinds?miniClient.mapKinds():nullptr;
  // All kinds at once take the whole column: no room for the legend.
  if(dots&&!(kinds&&kinds->of(area)==kAllThreats))occupiedLegend(lang,inks,bg);
  if(!withKinds)return;
  oblastKinds(lang,kinds,area,bg);
  if(kinds&&kinds->enlarged()==area)drawOblastMarks(kinds->marks,kOblastLeft,kOblastTop);
}
// Half of the bottom line with the signs on: when the levels, or the
// targets, came ("рівні 14:25"), or that they are not known.
void mapAgeText(Language lang,bool targets,bool known,uint32_t ageSec,int second,char (&out)[48]) {
  char when[32]="";
  uspmini::copyFlashLabel(out,targets?pick(lang,MINI_LABEL_LITERAL("цілі "),
      MINI_LABEL_LITERAL("цели "),MINI_LABEL_LITERAL("targets ")):pick(lang,
      MINI_LABEL_LITERAL("рівні "),MINI_LABEL_LITERAL("уровни "),MINI_LABEL_LITERAL("levels ")));
  if(known) {
    char time[16];
    ageTime(lang,ageSec,second,time);
    strlcat(out,time,sizeof(out));
    return;
  }
  // A short word: "неизвестны" would not leave room for the other half.
  uspmini::copyFlashLabel(when,pick(lang,MINI_LABEL_LITERAL("невідомі"),
      MINI_LABEL_LITERAL("неясны"),MINI_LABEL_LITERAL("unknown")));
  strlcat(out,when,sizeof(out));
}
// The bottom line. The levels and the targets come from two lists, so with
// the signs on each has its own time. Old or missing data is yellow.
void mapAgeLine(Language lang,bool withKinds,int second,uint16_t bg) {
  using namespace uspmini;
  const bool levels=miniClient.alertMap(),fresh=miniClient.alertMapFresh();
  const bool targets=withKinds&&miniClient.mapKinds();
  const uint32_t levelsAge=miniClient.alertMapAgeMs()/1000;
  if(!withKinds||(!levels&&!targets)) {
    rateAgeLine(lang,levels,nullptr,fresh?RatesAge::Fresh:RatesAge::Stale,levelsAge,second,bg);
    return;
  }
  char left[48],right[48];
  mapAgeText(lang,false,levels,levelsAge,second,left);
  mapAgeText(lang,true,targets,miniClient.mapKindsAgeMs()/1000,second,right);
  const int gap=10,width=smoothWidth(kSmoothSmall,left);
  const int x=(240-width-gap-smoothWidth(kSmoothSmall,right))/2;
  gfxDev()->fillRect(kScreenEdge,kRateAgeTop,240-2*kScreenEdge,kSmoothSmall.inkBottom,bg);
  smoothText(kSmoothSmall,left,x,kRateAgeTop,fresh?muted():C_YELLOW,bg);
  smoothText(kSmoothSmall,right,x+width+gap,kRateAgeTop,targets?muted():C_YELLOW,bg);
}
// The parts below the title. `minute` is true when the minute changed,
// `data` when mapDrawKey() did. `oblast` is the region to show enlarged, or
// 0 for the map of Ukraine.
void drawMapParts(Language lang,const ClockSettings& c,uint16_t oblast,const tm& now,int second,
                  bool minute,bool data,uint16_t bg) {
  using namespace uspmini;
  if(minute) {
    char hm[6]="--:--",ss[4];
    if(second>=0)writeClockParts(hm,ss,now);
    textAt(hm,kMapClockX,kMapClockY,2,ink(),bg);
  }
  if(data&&oblast)drawOblastView(lang,oblast,c.miniMapKinds,c.miniMapOccupied,bg);
  else if(data)drawMap(lang,c.miniMapOccupied,bg);
  if(minute||data)
    mapAgeLine(lang,c.miniMapKinds,second,bg);
}
#endif  // USP_MINI_ALERT_MAP
#if USP_MINI_WORLD_CLOCK
// ---- World clock screen (MiniWorldClock.h) ----------------------------------
void worldTitle(Language lang,uint16_t bg) {
  char title[32];
  uspmini::copyFlashLabel(title,pick(lang,MINI_LABEL_LITERAL("Світовий час"),
      MINI_LABEL_LITERAL("Мировое время"),MINI_LABEL_LITERAL("World clock")));
  screenTitle(title,ink(),bg);
}
// City name at the top of a tile: in the 17 px font when it fits, else in
// the 13 px font, cut when even that is too long.
void worldLabel(const char* label,const uspmini::WorldTile& at) {
  using namespace uspmini;
  constexpr int kRoom=kWorldTileW-8;
  const bool big=smoothWidth(kSmoothText,label)<=kRoom;
  const SmoothFont& font=big?kSmoothText:kSmoothSmall;
  char shown[sizeof(ZoneClock::label)];
  const int shownWidth=fitText(font,label,shown,kRoom);
  const int x=at.x+(kWorldTileW-shownWidth)/2;
  smoothText(font,shown,x,at.y+kWorldLabelTop+(big?0:2),accent(),tile());
}
// Fixed parts, drawn once per full repaint: the title, one tile per clock
// in use and the city names.
void drawWorldFrame(Language lang,const ClockSettings& clock,uint16_t bg) {
  using namespace uspmini;
  worldTitle(lang,bg);
  const int count=worldClockCount(clock.worldClocks);
  int index=0;
  for(const ZoneClock& w:clock.worldClocks) {
    if(!w.posix[0])continue;
    const WorldTile at=worldTile(index++,count);
    gfxDev()->fillRoundRect(at.x,at.y,kWorldTileW,kWorldTileH,6,tile());
    worldLabel(w.label,at);
  }
}
// One time in its tile, such as "12:42" and a small "-1" after it when
// that city has another date. "--:--" (grey) while the time is unknown.
void worldTime(const char* time,int day,bool known,const uspmini::WorldTile& at) {
  using namespace uspmini;
  char mark[8]="";
  if(day)USP_SNPRINTF(mark,sizeof(mark),"%+d",day);
  const int gap=mark[0]?4:0;
  const int width=smoothWidth(kSmoothMid,time)+gap+smoothWidth(kSmoothSmall,mark);
  const int top=at.y+kWorldTimeTop;
  gfxDev()->fillRect(at.x+2,top,kWorldTileW-4,kWorldTimeH,tile());
  int x=at.x+(kWorldTileW-width)/2;
  x=smoothText(kSmoothMid,time,x,top,known?ink():muted(),tile())+gap;
  if(mark[0])smoothText(kSmoothSmall,mark,x,top+8,muted(),tile());
}
// The times of all clocks in use, worked out from the panel's one clock.
// Drawn with the frame and then once a minute.
void drawWorldTimes(const ClockSettings& clock,const tm& home,bool valid) {
  using namespace uspmini;
  const int count=worldClockCount(clock.worldClocks);
  int index=0;
  for(const ZoneClock& w:clock.worldClocks) {
    if(!w.posix[0])continue;
    tm there{};
    char time[6]="--:--";
    const bool known=valid&&clockNowIn(w.posix,there);
    if(known)uspmini::writeClockHM(time,there);
    worldTime(time,known?dayShift(home,there):0,known,worldTile(index++,count));
  }
}
#else
// Built without the world clock screen: it is never in the rotation.
void drawWorldFrame(Language,const ClockSettings&,uint16_t) {}
void drawWorldTimes(const ClockSettings&,const tm&,bool) {}
#endif  // USP_MINI_WORLD_CLOCK
#if USP_MINI_AIDA64
// The colour limits of the owner's settings, set by drawAidaValues() for
// the helpers below; the limits of a new configuration until then.
const uspmini::Aida64Limits kAidaDefaultLimits;
const uspmini::Aida64Limits* s_aidaLimits = &kAidaDefaultLimits;

// Colour of `value` by the limits of `kind`: `usual`, yellow or red.
uint16_t aidaInk(uspmini::AidaLimit kind, int value, uint16_t usual) {
  const unsigned level = uspmini::aidaLevel(*s_aidaLimits, kind, value);
  return level == 2 ? C_RED : level == 1 ? C_YELLOW : usual;
}

// `text` right-aligned at `right`; the row is cleared from `left` on.
void aidaRight(const SmoothFont& font, const char* text, int left, int right, int y,
               uint16_t color, uint16_t bg) {
  uspmini::smoothRow(font, text, right - uspmini::smoothWidth(font, text), left, right, y,
                     color, bg);
}

// A temperature as "48°C" in the colour of its level between `left` and
// `right`, at the right edge; an empty row when the PC does not send it.
void aidaTemperature(const uspmini::Aida64Sample& sample, unsigned i, uspmini::AidaLimit kind,
                     int left, int right, int y, uint16_t bg) {
  using namespace uspmini;
  const bool known = sample.valid & (1u << i);
  const int value = known ? aidaWhole(sample, i) : 0;
  char text[12] = "";
  if (known) USP_SNPRINTF(text, sizeof(text), "%d\xc2\xb0" "C", value);
  aidaRight(kSmoothSmall, text, left, right, y, aidaInk(kind, value, ink()), bg);
}

// A pair of readings shown together: a load and, when `temperature` is not
// negative, a temperature with the kind of its colour limits.
struct AidaPair {
  char name[4];
  uint8_t load;
  int8_t temperature;
  uspmini::AidaLimit limit;
};
constexpr AidaPair kAidaCpu = {"CPU", 0, 1, uspmini::kAidaLimitCpu};
constexpr AidaPair kAidaGpu = {"GPU", uspmini::kAidaGpuLoad, int8_t(uspmini::kAidaGpuTemp),
                               uspmini::kAidaLimitGpu};
constexpr AidaPair kAidaRam = {"RAM", 3, -1, uspmini::kAidaLimitLoad};

// True when the PC sends the GPU load: the GPU then takes the second card
// and the memory load moves to the first line under the cards. A GPU
// temperature alone (graphics built into the CPU often has no load
// sensor) does not make a card: it would show a dash in large digits.
bool aidaHasGpu(const uspmini::Aida64Sample& sample) {
  return sample.valid & (1u << uspmini::kAidaGpuLoad);
}

// True when a pair would be drawn differently (whole numbers).
bool aidaPairChanged(const uspmini::Aida64Sample& old, const uspmini::Aida64Sample& now,
                     const AidaPair& pair) {
  return uspmini::aidaWholeChanged(old, now, pair.load) ||
         (pair.temperature >= 0 &&
          uspmini::aidaWholeChanged(old, now, unsigned(pair.temperature)));
}

// The temperature of a pair between `left` and `right`, at the right edge.
void aidaPairTemperature(const uspmini::Aida64Sample& sample, const AidaPair& pair,
                         int left, int right, int y, uint16_t bg) {
  if (pair.temperature >= 0)
    aidaTemperature(sample, unsigned(pair.temperature), pair.limit, left, right, y, bg);
}

// A load as "15%" in its level colour between `left` and `right`, at the
// right edge; a muted dash when the PC does not send it.
void aidaLoad(const uspmini::Aida64Sample& sample, unsigned i, int left, int right, int y,
              uint16_t bg) {
  using namespace uspmini;
  const bool known = sample.valid & (1u << i);
  const int value = known ? aidaWhole(sample, i) : 0;
  char text[8] = "-";
  if (known) USP_SNPRINTF(text, sizeof(text), "%d%%", value);
  const uint16_t color = aidaInk(kAidaLimitLoad, value, ink());
  aidaRight(kSmoothSmall, text, left, right, y, known ? color : muted(), bg);
}

// Game layout, top: the frame rate in large digits, the word FPS and, at
// its sides, the lowest and the average rate of the last minute.
void aidaFpsHead(Language lang, unsigned fps, uint16_t color, uint16_t bg) {
  using namespace uspmini;
  constexpr int kLeft = kScreenEdge, kRight = 240 - kScreenEdge;
  char text[16];
  USP_SNPRINTF(text, sizeof(text), "%u", fps);
  smoothRow(kSmoothBig, text, (240 - smoothWidth(kSmoothBig, text)) / 2, kLeft, kRight, 54,
            color, bg);
  const int word = smoothCentered(kSmoothSmall, "FPS", 98, muted(), bg);
  const auto* history = aida64FpsHistory();
  const Aida64FpsStats stats = history ? aidaFpsStats(*history) : Aida64FpsStats{};
  text[0] = 0;
  if (stats.known)
    USP_SNPRINTF(text, sizeof(text), "%s %u", pick(lang, "мін", "мин", "min"), unsigned(stats.low));
  smoothRow(kSmoothSmall, text, 8, kLeft, word, 98, muted(), bg);
  if (stats.known)
    USP_SNPRINTF(text, sizeof(text), "%s %u", pick(lang, "сер", "сред", "avg"), unsigned(stats.mean));
  smoothRow(kSmoothSmall, text, 232 - smoothWidth(kSmoothSmall, text), 240 - word, kRight, 98,
            muted(), bg);
}

// Game layout, middle: the frame rates of the last minute as a line, the
// newest at the right. The top of the graph is 60 FPS or the highest rate.
void aidaFpsGraph(uint16_t color, uint16_t bg) {
  using namespace uspmini;
  constexpr int kGraphRight = 228, kGraphStep = 3;
  constexpr int kGraphLeft = kGraphRight - (Aida64FpsHistory::kCount - 1) * kGraphStep;
  gfxDev()->fillRect(kGraphLeft, 115, kGraphRight - kGraphLeft + 1, 37, bg);
  const auto* history = aida64FpsHistory();
  if (!history) return;
  unsigned peak = 60;
  const uint8_t count = history->count();
  for (uint8_t i = 0; i < count; ++i) {
    const auto v = history->at(i);
    if (v != history->kMissing && v > peak) peak = v;
  }
  int x = kGraphRight - (int(count) - 1) * kGraphStep;
  int previousY = -1;
  for (uint8_t i = 0; i < count; ++i, x += kGraphStep) {
    const auto v = history->at(i);
    const int y = v == history->kMissing ? -1 : 151 - int(v * 36u / peak);
    if (previousY >= 0 && y >= 0)
      gfxDev()->drawLine(x - kGraphStep, previousY, x, y, color);
    previousY = y;
  }
}

// Game layout, bottom: one pair in the half of the screen that starts at
// `x`: its name, load and temperature.
void aidaGameCell(const uspmini::Aida64Sample& sample, const AidaPair& pair, int x,
                  uint16_t bg) {
  using namespace uspmini;
  const int left = smoothText(kSmoothSmall, pair.name, x + 6, 163, muted(), bg);
  aidaLoad(sample, pair.load, left, x + 76, 163, bg);
  aidaPairTemperature(sample, pair, x + 76, x + 116, 163, bg);
}

// What changed since the game layout was drawn last.
struct AidaGameChanges {
  bool fps, graph, first, second;
};

// The game layout in the PC slot, above the alert footer: with a GPU the
// cells show GPU and CPU, without one CPU and memory.
void drawAidaGaming(Language lang, const uspmini::Aida64Sample& sample, uint16_t bg,
                    const AidaGameChanges& changed) {
  using namespace uspmini;
  const unsigned fps = unsigned(aidaWhole(sample, kAidaFps));
  const uint16_t color = fps < 30 ? C_RED : fps < 60 ? C_YELLOW : C_GREEN;
  if (changed.fps || changed.graph) aidaFpsHead(lang, fps, color, bg);
  if (changed.graph) aidaFpsGraph(color, bg);
  const bool gpu = aidaHasGpu(sample);
  if (changed.first) aidaGameCell(sample, gpu ? kAidaGpu : kAidaCpu, 0, bg);
  if (changed.second) aidaGameCell(sample, gpu ? kAidaCpu : kAidaRam, 120, bg);
}

// The large value of a card: its text, its unit and their colour and width.
struct AidaCardValue {
  char text[8];
  const char* unit;
  int width;      // of the text
  int unitRoom;   // width kept for the unit
  uint16_t color;
};

// True when a card shows the temperature of `pair` in large digits.
bool aidaLargeTemperature(const uspmini::Aida64Sample& sample, const AidaPair& pair,
                          bool largeTemperature) {
  return largeTemperature && pair.temperature >= 0 && (sample.valid & (1u << pair.temperature));
}

// The large value of `pair`: its load, or its temperature with
// `largeTemperature`. A missing value, or one too wide for the card (no real
// sensor: below -99 or above 999), is a muted dash.
AidaCardValue aidaCardValue(const uspmini::Aida64Sample& sample, const AidaPair& pair,
                            bool largeTemperature) {
  using namespace uspmini;
  const bool degrees = aidaLargeTemperature(sample, pair, largeTemperature);
  const unsigned i = degrees ? unsigned(pair.temperature) : pair.load;
  const int value = aidaWhole(sample, i);
  AidaCardValue out = {"-", degrees ? "\xc2\xb0" "C" : "%", 0, degrees ? 26 : 14, muted()};
  if (sample.valid & (1u << i)) {
    USP_SNPRINTF(out.text, sizeof(out.text), "%d", value);
    out.color = degrees ? aidaInk(pair.limit, value, ink()) : ink();
  }
  out.width = smoothWidth(kSmoothBig, out.text);
  if (out.width + out.unitRoom > kAidaCardW - 2) {   // one free point at each side
    strlcpy(out.text, "-", sizeof(out.text));
    out.color = muted();
    out.width = smoothWidth(kSmoothBig, out.text);
  }
  return out;
}

// Draw the large value in the middle of the card at `x`. With `clear` its
// place is cleared first: the text before had another width.
void drawAidaCardValue(const AidaCardValue& value, int x, bool clear) {
  using namespace uspmini;
  constexpr int kTextTop = kAidaTop + 15, kUnitTop = kAidaTop + 33;
  const int top = kTextTop + kSmoothBig.inkTop;
  if (clear)
    gfxDev()->fillRect(x + 1, top, kAidaCardW - 2, kUnitTop + kSmoothText.inkBottom - top, tile());
  const int left = x + (kAidaCardW - value.width - value.unitRoom) / 2;
  smoothText(kSmoothBig, value.text, left, kTextTop, value.color, tile());
  smoothText(kSmoothText, value.unit, left + value.width + 2, kUnitTop, muted(), tile());
}

// What stands on the card at `x`: the name of the pair, the load in large
// digits with a bar under it and the temperature in the top right corner.
// With `largeTemperature` the load and the temperature change places; the bar
// still shows the load. A pair without a temperature keeps its load large. A
// missing load is a dash and an empty bar. New readings cover the ones of
// `old`, so the card does not blink. `repaint`: the card is empty.
void aidaCardReadings(const uspmini::Aida64Sample& old, const uspmini::Aida64Sample& now,
                      const AidaPair& pair, int x, bool largeTemperature, bool repaint) {
  using namespace uspmini;
  const AidaCardValue before = aidaCardValue(old, pair, largeTemperature);
  const AidaCardValue value = aidaCardValue(now, pair, largeTemperature);
  drawAidaCardValue(value, x, !repaint && (before.width != value.width ||
                                           before.unitRoom != value.unitRoom));
  const int right = x + kAidaCardW - 7, corner = kAidaTop + 4;
  const int left = smoothText(kSmoothSmall, pair.name, x + 7, corner, muted(), tile());
  if (aidaLargeTemperature(now, pair, largeTemperature))
    aidaLoad(now, pair.load, left, right, corner, tile());
  else
    aidaPairTemperature(now, pair, left, right, corner, tile());
  const int load = now.valid & (1u << pair.load) ? aidaWhole(now, pair.load) : 0;
  const int room = kAidaCardW - 14;
  const int filled = load <= 0 ? 0 : load >= 100 ? room : room * load / 100;
  gfxDev()->fillRect(x + 7, kAidaTop + 59, filled, 4, aidaInk(kAidaLimitLoad, load, C_GREEN));
  gfxDev()->fillRect(x + 7 + filled, kAidaTop + 59, room - filled, 4, base());
}

// One card at `x`, drawn only when it is new or its whole numbers changed.
void drawAidaCard(const uspmini::Aida64Sample& old, const uspmini::Aida64Sample& now,
                  const AidaPair& pair, int x, bool largeTemperature, bool repaint) {
  using namespace uspmini;
  if (repaint) gfxDev()->fillRoundRect(x, kAidaTop, kAidaCardW, kAidaCardH, 6, tile());
  if (repaint || aidaPairChanged(old, now, pair))
    aidaCardReadings(old, now, pair, x, largeTemperature, repaint);
}

// The two cards: CPU and, when the PC sends GPU readings, GPU; memory
// otherwise.
void drawAidaCards(const uspmini::Aida64Sample& old, const uspmini::Aida64Sample& now,
                   bool largeTemperature, bool repaint) {
  const AidaPair& second = aidaHasGpu(now) ? kAidaGpu : kAidaRam;
  drawAidaCard(old, now, kAidaCpu, 8, largeTemperature, repaint);
  drawAidaCard(old, now, second, 240 - 8 - uspmini::kAidaCardW, largeTemperature, repaint);
}

// Small arrow of the network lines: down for download, up for upload.
void aidaArrow(int x, int y, bool down, uint16_t color) {
  const int tip = down ? y + 11 : y + 3, back = down ? y + 3 : y + 11;
  gfxDev()->fillTriangle(x, back, x + 10, back, x + 5, tip, color);
}

// One reading of the lower lines: the value with its unit between `left` and
// `right`, at the right edge; a missing reading is a muted dash.
void aidaLineValue(const uspmini::Aida64Sample& sample, unsigned i, int left, int right, int y,
                   uint16_t bg) {
  using namespace uspmini;
  char value[24];
  aidaValue(sample, i, value);
  const bool known = sample.valid & (1u << i);
  aidaRight(kSmoothText, value, left, right, y, known ? ink() : muted(), bg);
}

// The first line under the cards: memory load (only when the GPU took its
// card), drive temperature and CPU power in whole watts. A PC without one
// of these sensors gets a line without it. `fresh`: another set of sensors
// than before, so the names are drawn as well.
void aidaSummaryLine(const uspmini::Aida64Sample& now, int y, uint16_t bg, bool fresh) {
  using namespace uspmini;
  if (fresh) gfxDev()->fillRect(kScreenEdge, y, 240 - 2 * kScreenEdge, kAidaStep, bg);
  int x = 8;
  if (aidaHasGpu(now)) {
    const int left = smoothText(kSmoothSmall, "RAM", x, y + 3, muted(), bg);
    aidaLoad(now, 3, left, x + 76, y + 3, bg);
    x += 84;
  }
  if (now.valid & 16) {
    const int left = smoothText(kSmoothSmall, "SSD", x, y + 3, muted(), bg);
    aidaTemperature(now, 4, kAidaLimitDrive, left, x + 76, y + 3, bg);
    x += 76;
  }
  if (!(now.valid & 4)) return;
  char text[12];
  USP_SNPRINTF(text, sizeof(text), "%d W", aidaWhole(now, 2));
  aidaRight(kSmoothText, text, x, 232, y, ink(), bg);
}

// The lines under the cards: the summary line, then download and upload.
// A line is drawn again when it changed.
void drawAidaLines(const uspmini::Aida64Sample& old, const uspmini::Aida64Sample& now,
                   uint16_t bg, bool repaint) {
  using namespace uspmini;
  const int top = kAidaLinesTop;
  if (repaint || aidaWholeChanged(old, now, 4) || aidaWholeChanged(old, now, 2) ||
      aidaWholeChanged(old, now, 3))
    aidaSummaryLine(now, top, bg, repaint || ((old.valid ^ now.valid) & (4 | 16)));
  for (unsigned i = 5; i <= 6; ++i) {
    if (!repaint && !aidaRowChanged(old, now, i)) continue;
    const int y = top + int(i - 4) * kAidaStep;
    if (repaint) aidaArrow(10, y + 3, i == 5, i == 5 ? C_GREEN : accent());
    aidaLineValue(now, i, 24, 232, y, bg);
  }
}

// True while the PC sends a frame rate above zero: the game layout.
bool aidaGaming(const uspmini::Aida64Sample& sample) {
  return (sample.valid & (1u << uspmini::kAidaFps)) && sample.values[uspmini::kAidaFps] > 0;
}

// What the game layout must draw again for `now` after `old`.
AidaGameChanges aidaGameChanges(const uspmini::Aida64Sample& old,
                                const uspmini::Aida64Sample& now, bool repaint) {
  using namespace uspmini;
  static uint32_t lastStamp = 0;
  const int oldFps = aidaWhole(old, kAidaFps), newFps = aidaWhole(now, kAidaFps);
  const bool colorChanged = (oldFps < 30) != (newFps < 30) || (oldFps < 60) != (newFps < 60);
  const auto* history = aida64FpsHistory();
  const uint32_t stamp = history ? history->lastSampleMs() : 0;
  const bool gpu = aidaHasGpu(now);
  AidaGameChanges changed;
  changed.fps = repaint || oldFps != newFps;
  changed.graph = repaint || colorChanged || stamp != lastStamp;
  changed.first = repaint || aidaPairChanged(old, now, gpu ? kAidaGpu : kAidaCpu);
  changed.second = repaint || aidaPairChanged(old, now, gpu ? kAidaCpu : kAidaRam);
  if (changed.graph) lastStamp = stamp;
  return changed;
}

// The PC page: the game layout while the PC sends a frame rate, the cards
// and lines otherwise. Only the parts whose reading changed are drawn again.
// `largeTemperature` is the owner's choice for the cards (aidaCard()).
void drawAidaValues(Language lang, const uspmini::Aida64Limits& limits,
                    bool largeTemperature, uint16_t bg, bool repaint) {
  using namespace uspmini;
  s_aidaLimits = &limits;
  static Aida64Sample previous;
  Aida64Sample sample;
  aida64Snapshot(sample);
  const bool gaming = aidaGaming(sample);
  // Another layout (game or usual, with or without a GPU): start clean.
  if (aidaGaming(previous) != gaming || aidaHasGpu(previous) != aidaHasGpu(sample)) {
    gfxDev()->fillRect(kScreenEdge, kAidaTop, 240 - 2 * kScreenEdge, 190 - kAidaTop, bg);
    repaint = true;
  }
  if (gaming) {
    drawAidaGaming(lang, sample, bg, aidaGameChanges(previous, sample, repaint));
  } else {
    drawAidaCards(previous, sample, largeTemperature, repaint);
    drawAidaLines(previous, sample, bg, repaint);
  }
  previous = sample;
}
#endif

#if USP_MINI_WIDGETS || USP_MINI_OWN_SCREENS
// True when `value` has only characters of the 38 px digits
// ("0".."9", "+", "-", ":", "." and space).
bool digitsOnly(const char* value) {
  for(;*value;++value) {
    const char c=*value;
    if(!(c>='0'&&c<='9')&&c!='+'&&c!='-'&&c!=':'&&c!='.'&&c!=' ')return false;
  }
  return true;
}
#endif
#if USP_MINI_WIDGETS
// ---------------------------------------------------------------------------
// Home server page, 240 x 240 (values sent to /api/widgets or MQTT,
// MiniWidget.h):
//   y   2..22   the title sent with the values (left) and status dots (right)
//   y  32..48   small clock, as on the voltage page
//   y  54..70   only for old values ("keep"): "Застаріло: 7 хв", grey
//   "rows" (the usual layout):
//   y  76..184  one row per value (up to four): name on the left, value and
//               unit on the right ("Батарея        92 %")
//   "single" and "status":
//   y  80..100  the name of the first value, centred
//   y 104..149  the value, large, with its unit after it. A value too wide
//               for that is drawn in smaller letters, never cut; when even
//               the smallest are too wide with the unit, the unit goes on
//               its own line (y 146..162)
//   y 166..186  "status" only: the status text, centred, in the value colour
//   "battery" (a UPS or a power station):
//   y  56..98   a battery filled up to the charge, the charge beside it
//   y 104..120  the status text, or for old values "Застаріло: 7 хв"
//   y 125..188  the other values, one row each (up to three)
//   "cards" (two to four values):
//   y  52..118 and 123..189  two cards side by side, a third value on a card
//               of the full width; two values only: one line of cards in the
//               middle. On a card: the name, the value, large, and a bar
//               under a percentage. Old values are shown as "rows"
// A yellow or red value also gets a "!" before it, so its meaning does not
// rest on the colour alone. Old values are all grey.
// ---------------------------------------------------------------------------
constexpr int kWidgetTop=52,kWidgetBottom=190;   // the part drawn again
constexpr int kWidgetOldTop=54;
constexpr int kWidgetRowTop=76,kWidgetRowStep=27;
constexpr int kWidgetNameX=8,kWidgetRight=232;
constexpr int kWidgetBigName=80,kWidgetBigValue=104,kWidgetBigUnit=146,kWidgetBigStatus=166;
constexpr int kBatteryX=12,kBatteryTop=56,kBatteryW=76,kBatteryH=42;   // without the tip
constexpr int kBatteryValueX=104,kBatteryLine=104;
constexpr int kBatteryRowTop=125,kBatteryRowStep=21;
constexpr int kCardLeft=8,kCardW=108,kCardH=67,kCardStepX=116,kCardStepY=71;
constexpr int kCardEdge=7,kCardBarTop=58,kCardBarH=4;   // inside a card

// Colour of a value. On an alert background, and for old values, only the
// usual colours: another colour would be hard to read there.
uint16_t widgetInk(uspmini::WidgetTone tone,bool known,bool old) {
  using uspmini::WidgetTone;
  if(!known||old)return muted();
  if(s_alarmScreen||tone==WidgetTone::Plain)return ink();
  return tone==WidgetTone::Ok?C_GREEN:tone==WidgetTone::Warn?gfxTint(0xFE40):C_RED;
}
// True for a value that needs a look: yellow or red.
bool widgetAlarming(uspmini::WidgetTone tone) {
  return tone==uspmini::WidgetTone::Warn||tone==uspmini::WidgetTone::Bad;
}
// One row. A value that is not known (null) is a grey dash, never zero.
// A long name is cut where the value begins.
void widgetRow(const uspmini::WidgetItem& item,int top,bool old,uint16_t bg) {
  using namespace uspmini;
  const bool known=item.value[0]!=0;
  const uint16_t color=widgetInk(item.tone,known,old);
  const int unitW=item.unit[0]?smoothWidth(kSmoothSmall,item.unit)+4:0;
  const int valueRight=kWidgetRight-unitW;
  const char* value=known?item.value:"-";
  int valueX=valueRight-smoothWidth(kSmoothText,value);
  smoothText(kSmoothText,value,valueX,top,color,bg);
  if(known&&widgetAlarming(item.tone)) {
    valueX-=smoothWidth(kSmoothText,"!")+2;
    smoothText(kSmoothText,"!",valueX,top,color,bg);
  }
  if(item.unit[0])smoothText(kSmoothSmall,item.unit,valueRight+4,top+4,muted(),bg);
  char name[sizeof(item.name)];
  fitText(kSmoothSmall,item.name,name,valueX-kWidgetNameX-6);
  smoothText(kSmoothSmall,name,kWidgetNameX,top+3,old?muted():accent(),bg);
}
// How a large value is drawn: its font, and whether its unit fits on the
// same line or goes on its own line under it.
struct WidgetBigLook { const SmoothFont* font; bool unitBeside; };
// The font of the "!" before a yellow or red value: the 38 px digits have
// no "!", so the 24 px letters stand in for them.
const SmoothFont& widgetMarkFont(const SmoothFont& font) {
  return &font==&kSmoothBig?kSmoothCity:font;
}
// Width of the line "!", value and unit with `font`; the unit is left out
// when it goes on its own line.
int widgetBigWidth(const uspmini::WidgetItem& item,const char* value,
                   const SmoothFont& font,bool mark,bool unitBeside) {
  using namespace uspmini;
  int width=smoothWidth(font,value);
  if(mark)width+=smoothWidth(widgetMarkFont(font),"!")+4;
  if(unitBeside&&item.unit[0])width+=smoothWidth(kSmoothText,item.unit)+6;
  return width;
}
// The largest font in which the whole value fits: never cut, because a
// cut number ("1234567" of "12345678") would be a wrong number. First with
// the unit beside the value, then with the unit on its own line. The
// 38 px digits only for values that have no other characters. The last
// try always fits: 16 bytes in the 13 px letters are at most 224 points.
// No table or text constants here: on the ESP8266 they would sit in RAM.
// `room` is the width the line may take.
WidgetBigLook widgetBigLook(const uspmini::WidgetItem& item,const char* value,bool mark,int room) {
  using namespace uspmini;
  for(int beside=1;beside>=0;--beside)
    for(int size=0;size<4;++size) {
      const SmoothFont& font=size==0?kSmoothBig:size==1?kSmoothCity:size==2?kSmoothText:kSmoothSmall;
      if(size==0&&!digitsOnly(value))continue;
      if(widgetBigWidth(item,value,font,mark,beside)<=room)return {&font,beside==1};
    }
  return {&kSmoothSmall,false};
}
// One line of large text from `x`: "!" (when yellow or red), the value and
// its unit when it fits beside it. All fonts end on the line `bottom`.
void widgetBigLine(const uspmini::WidgetItem& item,const char* value,bool mark,
                   const WidgetBigLook& look,uint16_t color,int x,int bottom,uint16_t bg) {
  using namespace uspmini;
  const SmoothFont& font=*look.font;
  const SmoothFont& markFont=widgetMarkFont(font);
  if(mark)x=smoothText(markFont,"!",x,bottom-markFont.inkBottom,color,bg)+4;
  x=smoothText(font,value,x,bottom-font.inkBottom,color,bg);
  if(item.unit[0]&&look.unitBeside)
    smoothText(kSmoothText,item.unit,x+6,bottom-kSmoothText.inkBottom,muted(),bg);
}
// The first value large in the middle ("single" and "status" layouts),
// centred as one line. A unit that does not fit beside the value is centred
// under it.
void widgetBigValue(const uspmini::WidgetItem& item,bool old,uint16_t bg) {
  using namespace uspmini;
  const bool known=item.value[0]!=0;
  const char* value=known?item.value:"-";
  const uint16_t color=widgetInk(item.tone,known,old);
  const bool mark=known&&widgetAlarming(item.tone);
  const WidgetBigLook look=widgetBigLook(item,value,mark,240-2*kScreenEdge);
  const int x=(240-widgetBigWidth(item,value,*look.font,mark,look.unitBeside))/2;
  widgetBigLine(item,value,mark,look,color,x,kWidgetBigValue+kSmoothBig.inkBottom,bg);
  if(item.unit[0]&&!look.unitBeside)
    smoothCentered(kSmoothSmall,item.unit,kWidgetBigUnit,muted(),bg);
}
// The "single" and "status" layouts: name, large value, status text.
void widgetSingle(const uspmini::WidgetSnapshot& w,bool old,uint16_t bg) {
  using namespace uspmini;
  const WidgetItem& item=w.items[0];
  fitCentered(item.name,kWidgetBigName,old?muted():accent(),bg);
  widgetBigValue(item,old,bg);
  if(w.layout==WidgetLayout::Status&&w.status[0])
    fitCentered(w.status,kWidgetBigStatus,widgetInk(item.tone,true,old),bg);
}
// The line over old values: "Застаріло: 7 хв" (minutes since they came).
void widgetOldLine(Language lang,uint32_t ageSec,int top,uint16_t bg) {
  using namespace uspmini;
  char word[24],unit[12],line[48];
  copyFlashLabel(word,pick(lang,MINI_LABEL_LITERAL("Застаріло"),
      MINI_LABEL_LITERAL("Устарело"),MINI_LABEL_LITERAL("Old")));
  copyFlashLabel(unit,pick(lang,MINI_LABEL_LITERAL("хв"),
      MINI_LABEL_LITERAL("мин"),MINI_LABEL_LITERAL("min")));
  USP_SNPRINTF(line,sizeof(line),"%s: %lu %s",word,(unsigned long)(ageSec/60),unit);
  smoothCentered(kSmoothSmall,line,top,muted(),bg);
}
// The battery picture, filled up to the charge of `item`. A charge that is
// not known leaves it empty. The fill is green unless the sender asked for
// yellow or red ("lo", "hi", "st").
void widgetBatteryPicture(const uspmini::WidgetItem& item,bool old,uint16_t bg) {
  using namespace uspmini;
  auto* d=gfxDev();
  const uint16_t frame=old?muted():ink();
  constexpr int tipH=16,border=3,gap=2;
  d->fillRect(kBatteryX,kBatteryTop,kBatteryW,kBatteryH,frame);
  d->fillRect(kBatteryX+kBatteryW,kBatteryTop+(kBatteryH-tipH)/2,5,tipH,frame);
  d->fillRect(kBatteryX+border,kBatteryTop+border,kBatteryW-2*border,kBatteryH-2*border,bg);
  const int charge=batteryCharge(item);
  if(charge<=0)return;
  constexpr int inside=border+gap;
  constexpr int room=kBatteryW-2*inside;
  const WidgetTone tone=item.tone==WidgetTone::Plain?WidgetTone::Ok:item.tone;
  const int width=charge*room/100;
  d->fillRect(kBatteryX+inside,kBatteryTop+inside,width?width:1,kBatteryH-2*inside,
              widgetInk(tone,true,old));
}
// The "battery" layout: the charge, the status text, the other values.
void widgetBattery(Language lang,const uspmini::WidgetSnapshot& w,bool old,uint32_t ageSec,
                   uint16_t bg) {
  using namespace uspmini;
  const WidgetItem& charge=w.items[0];
  const bool known=charge.value[0]!=0;
  const char* value=known?charge.value:"-";
  const uint16_t color=widgetInk(charge.tone,known,old);
  const bool mark=known&&widgetAlarming(charge.tone);
  widgetBatteryPicture(charge,old,bg);
  const WidgetBigLook look=widgetBigLook(charge,value,mark,kWidgetRight-kBatteryValueX);
  widgetBigLine(charge,value,mark,look,color,kBatteryValueX,
                kBatteryTop+(kBatteryH+kSmoothBig.inkBottom-kSmoothBig.inkTop)/2,bg);
  if(old)widgetOldLine(lang,ageSec,kBatteryLine,bg);
  else if(w.status[0])fitCentered(w.status,kBatteryLine,color,bg);
  for(int i=1;i<w.count;i++)
    widgetRow(w.items[i],kBatteryRowTop+(i-1)*kBatteryRowStep,old,bg);
}
// The bar of a percentage at the bottom of a card, green unless the sender
// asked for yellow or red ("lo", "hi", "st").
void widgetCardBar(const uspmini::WidgetItem& item,int x,int y,int width) {
  using namespace uspmini;
  const int percent=batteryCharge(item);
  const WidgetTone tone=item.tone==WidgetTone::Plain?WidgetTone::Ok:item.tone;
  gfxDev()->fillRect(x,y,width,kCardBarH,base());
  if(percent>0)gfxDev()->fillRect(x,y,width*percent/100,kCardBarH,widgetInk(tone,true,false));
}
// One card: the name in the corner, the value large in the middle. A unit
// that does not fit beside the value goes to the right corner.
void widgetCard(const uspmini::WidgetItem& item,int x,int y,int width) {
  using namespace uspmini;
  const uint16_t card=tile();
  const int room=width-2*kCardEdge;
  const bool known=item.value[0]!=0;
  const char* value=known?item.value:"-";
  const bool mark=known&&widgetAlarming(item.tone);
  const WidgetBigLook look=widgetBigLook(item,value,mark,room);
  gfxDev()->fillRoundRect(x,y,width,kCardH,6,card);
  int nameRoom=room;
  if(item.unit[0]&&!look.unitBeside) {
    const int unitW=smoothWidth(kSmoothSmall,item.unit);
    smoothText(kSmoothSmall,item.unit,x+width-kCardEdge-unitW,y+3,muted(),card);
    nameRoom-=unitW+4;
  }
  char name[sizeof(item.name)];
  fitText(kSmoothSmall,item.name,name,nameRoom);
  smoothText(kSmoothSmall,name,x+kCardEdge,y+3,muted(),card);
  widgetBigLine(item,value,mark,look,widgetInk(item.tone,known,false),
                x+(width-widgetBigWidth(item,value,*look.font,mark,look.unitBeside))/2,
                y+15+kSmoothBig.inkBottom,card);
  if(widgetHasBar(item))widgetCardBar(item,x+kCardEdge,y+kCardBarTop,room);
}
// The "cards" layout: two cards in a line, an odd last one across the screen.
void widgetCards(const uspmini::WidgetSnapshot& w) {
  const int top=w.count>2?kWidgetTop:kWidgetTop+kCardStepY/2;
  for(int i=0;i<w.count;i++) {
    const bool wide=i%2==0&&i==w.count-1;
    widgetCard(w.items[i],kCardLeft+i%2*kCardStepX,top+i/2*kCardStepY,
               wide?kCardStepX+kCardW:kCardW);
  }
}
// Changes whenever the screen must be drawn again: new values, and old
// values every minute (WidgetStore::drawKey).
uint32_t widgetsKey() { return g_miniMode.widgets().drawKey(millis()); }
// Seconds the screen stays in each turn, sent with its values ("sec");
// 0 = as long as the other screens.
uint16_t widgetsTurnSec() {
  const uspmini::WidgetSnapshot* w=g_miniMode.widgets().shown(millis());
  return w?w->sec:0;
}
// Title and values; drawn with the whole screen and again whenever
// widgetsKey() changes. The screen is in the rotation only while the
// values may be shown (activeScreens()).
void drawWidgets(Language lang,uint16_t bg) {
  using namespace uspmini;
  WidgetStore& store=g_miniMode.widgets();
  const uint32_t now=millis();
  const WidgetSnapshot* w=store.shown(now);
  gfxDev()->fillRect(0,0,kStatusDotX-kStatusDotR-3,26,bg);
  gfxDev()->fillRect(kScreenEdge,kWidgetTop,240-2*kScreenEdge,kWidgetBottom-kWidgetTop,bg);
  if(!w)return;
  const bool old=store.stale(now);
  screenTitle(w->title,old?muted():ink(),bg);
  if(w->layout==WidgetLayout::Battery){widgetBattery(lang,*w,old,store.ageSec(now),bg);return;}
  if(w->layout==WidgetLayout::Cards&&!old){widgetCards(*w);return;}
  if(old)widgetOldLine(lang,store.ageSec(now),kWidgetOldTop,bg);
  if(w->layout!=WidgetLayout::Rows&&w->layout!=WidgetLayout::Cards){widgetSingle(*w,old,bg);return;}
  for(int i=0;i<w->count;i++)widgetRow(w->items[i],kWidgetRowTop+i*kWidgetRowStep,old,bg);
}
#endif  // USP_MINI_WIDGETS
#if USP_MINI_DIAG_SCREEN || USP_MINI_OWN_SCREENS
// ---- How the panel itself is doing: for the diagnostics and own screens ----
// The name of one row in the screen language (a flash string).
const char* diagLabel(Language lang,uspmini::DiagRow row) {
  using uspmini::DiagRow;
  switch(row) {
    case DiagRow::Version:return pick(lang,MINI_LABEL_LITERAL("Версія"),MINI_LABEL_LITERAL("Версия"),MINI_LABEL_LITERAL("Version"));
    case DiagRow::Uptime:return pick(lang,MINI_LABEL_LITERAL("Працює"),MINI_LABEL_LITERAL("Работает"),MINI_LABEL_LITERAL("Uptime"));
    case DiagRow::Wifi:return MINI_LABEL_LITERAL("Wi-Fi");
    case DiagRow::Memory:return pick(lang,MINI_LABEL_LITERAL("Пам'ять"),MINI_LABEL_LITERAL("Память"),MINI_LABEL_LITERAL("Memory"));
    case DiagRow::Alerts:return pick(lang,MINI_LABEL_LITERAL("Тривоги"),MINI_LABEL_LITERAL("Тревоги"),MINI_LABEL_LITERAL("Alerts"));
    case DiagRow::Weather:return pick(lang,MINI_LABEL_LITERAL("Погода"),MINI_LABEL_LITERAL("Погода"),MINI_LABEL_LITERAL("Weather"));
    default:return MINI_LABEL_LITERAL("Shelly");
  }
}

// What the panel knows about the alerts, the weather and the Shelly meter
// (MiniDiagScreen.h). Only values the panel already keeps: no requests.
uspmini::DiagSource diagSource(uspmini::DiagRow row,const ClockSettings& c) {
  using namespace uspmini;
  DiagSource s;
  const uint32_t now=millis();
  if(row==DiagRow::Alerts) {
    const AlertSuccess& good=miniClient.alertSuccess();
    s.on=miniClient.alertsEnabled();
    s.known=good.known;
    s.ageSec=good.ageSec(now);
    // The same limits as the alert screen: an old answer is "unknown" or
    // "stale" there too.
    const Alert state=miniClient.alert();
    s.fresh=state!=Alert::Unknown&&state!=Alert::StaleActive;
    s.failing=!uspmini::textEmpty(miniClient.alertError());
  } else if(row==DiagRow::Weather) {
    s.on=validCity(c.weatherCity)||c.weatherName[0];
    s.known=miniClient.weatherSeen();
    s.ageSec=miniClient.weatherAgeSec();
    s.fresh=miniClient.weatherFresh();
    s.failing=!uspmini::textEmpty(miniClient.weatherError());
  }
#if USP_MINI_SHELLY
  else if(row==DiagRow::Shelly) {
    const auto& meter=miniClient.shelly();
    s.on=c.miniShellyHost[0]!=0;
    s.known=meter.count>0;
    s.ageSec=(now-meter.goodAt)/1000;
    s.fresh=miniClient.shellyView()==ShellyView::Reported;
    s.failing=miniClient.shellyFails()>0;
  }
#endif
  return s;
}
#endif  // USP_MINI_DIAG_SCREEN || USP_MINI_OWN_SCREENS

#if USP_MINI_OWN_SCREENS
// ---- Screens the owner builds (MiniOwnScreen.h) ---------------------------
// What a row shows: the text before the value, the value and its unit.
struct OwnTexts {
  const char* label;
  char name[24];    // what the row calls itself without a text of the owner
  char value[48];
  char unit[24];
  uint16_t color;
};
uint16_t ownInk(uint8_t color) {
  if(s_alarmScreen)return ink();   // another colour would be hard to read there
  switch(color) {
    case 1:return accent();
    case 2:return muted();
    case 3:return C_GREEN;
    case 4:return gfxTint(0xFE40);
    case 5:return C_RED;
    default:return ink();
  }
}
// Data younger than this came "just now": the rows are drawn once a minute.
constexpr uint32_t kOwnJustNowSec=60;
// The source whose age a row of a kind ownAgeKind() shows.
uspmini::DiagRow ownSource(char kind) {
  using uspmini::DiagRow;
  return kind=='A'?DiagRow::Alerts:kind=='W'?DiagRow::Weather:DiagRow::Shelly;
}
// What is known about it. A source that no screen uses is not asked, and the
// row does not change that: it counts as switched off.
uspmini::DiagSource ownAge(char kind,const ClockSettings& c) {
  uspmini::DiagSource s=diagSource(ownSource(kind),c);
  if(kind=='W')s.on=s.on&&miniClient.weatherEnabled();
#if USP_MINI_SHELLY
  if(kind=='S')s.on=s.on&&miniClient.shellyView()!=uspmini::ShellyView::Off;
#endif
  return s;
}
// Changes when the rows have to be drawn again: every minute, with new or
// old values of the home server, with another weather, and when the Wi-Fi
// or a source whose age is shown begins or stops to work. The key also tells
// whether that age is "just now", so a new answer after a silence is seen at once.
uint32_t ownDrawKey(const ClockSettings& c,Page page,int second) {
  uint32_t key=uint32_t(second/60+1)*2u+miniClient.weatherFresh();
  key=key*31u+miniClient.weatherViewRevision(false,false);
#if USP_MINI_WIDGETS
  key=key*8191u+widgetsKey();
#endif
  const char* at=c.miniOwn[page==Page::Own2].layout.c_str();
  uspmini::OwnRow row;
  while(uspmini::nextOwnRow(at,row)) {
    if(row.kind=='r')key=key*31u+netConnected();
    if(!uspmini::ownAgeKind(row.kind))continue;
    const uspmini::DiagSource s=ownAge(row.kind,c);
    key=key*32u+(s.ageSec<kOwnJustNowSec)*16u+s.on*8u+s.known*4u+s.fresh*2u+s.failing;
  }
  return key;
}
// A value from the home server. Without one, or while it is not known, a
// grey dash. Its own name stands before it when the owner wrote no text.
void ownHomeValue(unsigned index,OwnTexts& out) {
  strlcpy(out.value,"-",sizeof(out.value));
  const uint16_t color=out.color;
  out.color=muted();
#if USP_MINI_WIDGETS
  uspmini::WidgetStore& store=g_miniMode.widgets();
  const uspmini::WidgetSnapshot* w=store.shown(millis());
  if(!w||index>=w->count)return;
  const uspmini::WidgetItem& item=w->items[index];
  if(!out.label[0])out.label=item.name;
  if(!item.value[0])return;
  const bool old=store.stale(millis());
  strlcpy(out.value,item.value,sizeof(out.value));
  strlcpy(out.unit,item.unit,sizeof(out.unit));
  if(!old)out.color=item.tone==uspmini::WidgetTone::Plain?color:widgetInk(item.tone,true,false);
#else
  (void)index;(void)color;
#endif
}
// Days to the date of the row: "7" "дн.", "сьогодні", or how many ago.
void ownCountdown(Language lang,const uspmini::OwnRow& row,const tm& now,OwnTexts& out) {
  using namespace uspmini;
  const long left=ownDaysLeft(row,now);
  if(!left) {
    copyFlashLabel(out.unit,pick(lang,MINI_LABEL_LITERAL("сьогодні"),
        MINI_LABEL_LITERAL("сегодня"),MINI_LABEL_LITERAL("today")));
    strlcpy(out.value,out.unit,sizeof(out.value));
    out.unit[0]=0;
    return;
  }
  USP_SNPRINTF(out.value,sizeof(out.value),"%ld",left<0?-left:left);
  copyFlashLabel(out.unit,left>0?pick(lang,MINI_LABEL_LITERAL("дн."),
      MINI_LABEL_LITERAL("дн."),MINI_LABEL_LITERAL("days")):
      pick(lang,MINI_LABEL_LITERAL("дн. тому"),MINI_LABEL_LITERAL("дн. назад"),
      MINI_LABEL_LITERAL("days ago")));
}
// The Wi-Fi signal, or how long ago a source last answered well: "щойно"
// below a minute (the rows are drawn once a minute), "5 хв", "ще немає"
// before its first good answer. Yellow and grey as on the diagnostics screen.
void ownPanelState(Language lang,const ClockSettings& c,char kind,OwnTexts& out) {
  using namespace uspmini;
  const DiagRow source=kind=='r'?DiagRow::Wifi:ownSource(kind);
  if(!out.label[0]) {
    copyFlashLabel(out.name,diagLabel(lang,source));
    out.label=out.name;
  }
  DiagTone tone;
  if(kind=='r') {
    tone=formatWifi(out.value,sizeof(out.value),netConnected(),netRSSI());
    if(!netConnected())copyFlashLabel(out.value,pick(lang,MINI_LABEL_LITERAL("немає"),
        MINI_LABEL_LITERAL("нет"),MINI_LABEL_LITERAL("none")));
  } else {
    char words[4][8],off[12],none[20];
    ageWords(lang,words);
    copyFlashLabel(off,pick(lang,MINI_LABEL_LITERAL("вимк."),MINI_LABEL_LITERAL("выкл."),MINI_LABEL_LITERAL("off")));
    copyFlashLabel(none,pick(lang,MINI_LABEL_LITERAL("ще немає"),MINI_LABEL_LITERAL("ещё нет"),MINI_LABEL_LITERAL("not yet")));
    const DiagSource s=ownAge(kind,c);
    tone=formatSource(out.value,sizeof(out.value),s,{{words[0],words[1],words[2],words[3]},off,none});
    if(s.on&&s.known&&s.ageSec<kOwnJustNowSec)copyFlashLabel(out.value,pick(lang,MINI_LABEL_LITERAL("щойно"),
        MINI_LABEL_LITERAL("только что"),MINI_LABEL_LITERAL("just now")));
  }
  if(tone!=DiagTone::Good)out.color=tone==DiagTone::Off?muted():ownInk(4);
}
void ownTexts(Language lang,const ClockSettings& c,const uspmini::OwnRow& row,const tm& now,
              bool valid,OwnTexts& out) {
  using namespace uspmini;
  out.label=row.text;
  out.value[0]=out.unit[0]=0;
  out.color=ownInk(row.color);
  if(row.kind=='t')return;
  if(row.kind>='1'&&row.kind<='4'){ownHomeValue(unsigned(row.kind-'1'),out);return;}
  if(row.kind=='r'||ownAgeKind(row.kind)){ownPanelState(lang,c,row.kind,out);return;}
  const bool known=row.kind=='w'?miniClient.weatherFresh():valid;
  if(!known) {
    strlcpy(out.value,row.kind=='c'?"--:--":"-",sizeof(out.value));
    out.color=muted();
  }else if(row.kind=='c') {
    char hm[6];
    writeClockHM(hm,now);
    strlcpy(out.value,hm,sizeof(out.value));
  }else if(row.kind=='d')dayAndDate(lang,now,c.miniDateFormat,true,out.value);
  else if(row.kind=='n')ownCountdown(lang,row,now,out);
  else {
    USP_SNPRINTF(out.value,sizeof(out.value),"%+d",shownDegrees(miniClient.weather().temp));
    strlcpy(out.unit,"\xC2\xB0" "C",sizeof(out.unit));
  }
}
// The font of the value, or of the text and the unit beside it, for a size
// of 0 (the smallest) to 3. The large digits have no letters.
const SmoothFont& ownFont(int size,bool value,const char* text) {
  if(size==3&&value)return digitsOnly(text)?kSmoothBig:kSmoothCity;
  return size==0?kSmoothSmall:size==2?kSmoothCity:kSmoothText;
}
// One row, centred between `top` and `top`+`height`: text, value and unit
// on one line. A row that is too wide gets smaller letters; at the end the
// text is cut, never the value.
void drawOwnRow(const uspmini::OwnRow& row,const OwnTexts& t,int top,int height,uint16_t bg) {
  using namespace uspmini;
  constexpr int kRoom=240-2*kScreenEdge-4,kGap=6;
  const int mid=top+height/2;
  if(row.kind=='c'&&row.size==3&&!t.label[0]) {
    smoothCentered(kSmoothHuge,t.value,topFor(kSmoothHuge,mid),t.color,bg);
    return;
  }
  int size=row.size,labelW,valueW,unitW;
  for(;;--size) {
    const SmoothFont& side=ownFont(size,false,t.label);
    labelW=t.label[0]?smoothWidth(side,t.label)+(t.value[0]?kGap:0):0;
    valueW=smoothWidth(ownFont(size,true,t.value),t.value);
    unitW=t.unit[0]?smoothWidth(side,t.unit)+kGap:0;
    if(!size||labelW+valueW+unitW<=kRoom)break;
  }
  const SmoothFont& side=ownFont(size,false,t.label);
  const SmoothFont& big=ownFont(size,true,t.value);
  char label[sizeof(row.text)];
  if(labelW+valueW+unitW>kRoom)labelW=fitText(side,t.label,label,kRoom-valueW-unitW-kGap)+kGap;
  else strlcpy(label,t.label,sizeof(label));
  const SmoothFont& main=t.value[0]?big:side;
  const int bottom=topFor(main,mid)+main.inkBottom;   // all fonts end on this line
  int x=(240-labelW-valueW-unitW)/2;
  // Beside a value the text is grey, so that the value stands out.
  smoothText(side,label,x,bottom-side.inkBottom,t.value[0]?muted():t.color,bg);
  x=smoothText(big,t.value,x+labelW,bottom-big.inkBottom,t.color,bg);
  if(t.unit[0])smoothText(side,t.unit,x+kGap,bottom-side.inkBottom,muted(),bg);
}
// The rows, in the middle between the title and the footer.
void drawOwnRows(Language lang,const ClockSettings& c,Page page,const tm& now,bool valid,uint16_t bg) {
  using namespace uspmini;
  const char* at=c.miniOwn[page==Page::Own2].layout.c_str();
  int top=(kOwnTop+kOwnBottom-ownHeight(at))/2;
  OwnRow row;
  OwnTexts texts;
  while(nextOwnRow(at,row)) {
    const int height=ownRowHeight(row);
    ownTexts(lang,c,row,now,valid,texts);
    gfxDev()->fillRect(kScreenEdge,top,240-2*kScreenEdge,height,bg);
    drawOwnRow(row,texts,top,height,bg);
    top+=height;
  }
}
void drawOwnScreen(Language lang,const ClockSettings& c,Page page,const tm& now,bool valid,uint16_t bg) {
  const char* layout=c.miniOwn[page==Page::Own2].layout.c_str();
  char title[uspmini::kOwnTextBytes];
  const size_t length=uspmini::ownTitleLength(layout);   // checked: it fits
  memcpy(title,layout,length);
  title[length]=0;
  screenTitle(title,ink(),bg);
  drawOwnRows(lang,c,page,now,valid,bg);
}
#endif  // USP_MINI_OWN_SCREENS
#if USP_MINI_TIMER
// Fixed parts of the timer screen (MiniTimer.h): the title "Таймер",
// "Робота 2/4" or "Перерва 2/4", and "time is up" at the end.
void drawTimerFrame(Language lang,const uspmini::TimerView& t,uint16_t bg) {
  using namespace uspmini;
  char name[24],line[32];
  copyFlashLabel(name,t.rounds==1?pick(lang,MINI_LABEL_LITERAL("Таймер"),
      MINI_LABEL_LITERAL("Таймер"),MINI_LABEL_LITERAL("Timer")):
      t.phase==TimerPhase::Rest?pick(lang,MINI_LABEL_LITERAL("Перерва"),
      MINI_LABEL_LITERAL("Перерыв"),MINI_LABEL_LITERAL("Break")):
      pick(lang,MINI_LABEL_LITERAL("Робота"),MINI_LABEL_LITERAL("Работа"),MINI_LABEL_LITERAL("Work")));
  if(t.rounds==1)strlcpy(line,name,sizeof(line));
  else snprintf_P(line,sizeof(line),PSTR("%s %u/%u"),name,unsigned(t.round),unsigned(t.rounds));
  screenTitle(line,ink(),bg);
  if(t.phase!=TimerPhase::Done)return;
  copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("Час вийшов"),
      MINI_LABEL_LITERAL("Время вышло"),MINI_LABEL_LITERAL("Time is up")));
  smoothCentered(kSmoothCity,line,topFor(kSmoothCity,114),C_GREEN,bg);
}
// The time left and the bar that fills up, once a second. A break is green.
void drawTimerParts(const uspmini::TimerView& t,uint16_t bg) {
  using namespace uspmini;
  constexpr int kX=20,kWidth=200,kY=166,kHeight=8;   // the bar
  const uint16_t color=t.phase==TimerPhase::Work?ink():C_GREEN;
  if(t.phase!=TimerPhase::Done) {
    char text[8];
    timerText(text,t.left);
    const SmoothFont& font=t.left>=3600?kSmoothBig:kSmoothHuge;
    smoothCentered(font,text,topFor(font,114),color,bg);
  }
  const int filled=int(uint32_t(t.total-t.left)*kWidth/t.total);
  gfxDev()->fillRect(kX,kY,filled,kHeight,t.phase==TimerPhase::Work?accent():C_GREEN);
  gfxDev()->fillRect(kX+filled,kY,kWidth-filled,kHeight,tile());
}
#endif  // USP_MINI_TIMER
#if USP_MINI_DIAG_SCREEN
// ---------------------------------------------------------------------------
// Diagnostics page, 240 x 240 (MiniDiagScreen.h):
//   y   2..22   title "Діагностика" (left) and status dots (right)
//   y  32..48   small clock, as on the voltage page
//   y  54..193  seven rows: the name on the left (grey), the value on the
//               right (usual colour, yellow when it needs a look, grey
//               when switched off)
// Nothing secret is drawn: no passwords, keys or addresses.
// ---------------------------------------------------------------------------
constexpr int kDiagTop=54,kDiagStep=20;
constexpr int kDiagValueLeft=100,kDiagRight=232;   // the value column

// Top of one row.
int diagRowTop(uspmini::DiagRow row) { return kDiagTop+int(row)*kDiagStep; }

// Fixed parts, drawn once per full repaint: the title and the row names.
void drawDiagFrame(Language lang,uint16_t bg) {
  using namespace uspmini;
  char line[24];
  copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("Діагностика"),
      MINI_LABEL_LITERAL("Диагностика"),MINI_LABEL_LITERAL("Diagnostics")));
  screenTitle(line,ink(),bg);
  for(uint8_t i=0;i<kDiagRows;++i) {
    copyFlashLabel(line,diagLabel(lang,DiagRow(i)));
    smoothText(kSmoothText,line,8,diagRowTop(DiagRow(i)),muted(),bg);
  }
}

// The value of one row as text in `out`, and the colour it gets.
template <size_t N>
uspmini::DiagTone diagValue(Language lang,uspmini::DiagRow row,const ClockSettings& c,char (&out)[N]) {
  using namespace uspmini;
  char words[4][8],off[12],none[12],day[8];
  switch(row) {
    case DiagRow::Version:
      strlcpy(out,FW_VERSION_FULL,N);
      return DiagTone::Good;
    case DiagRow::Uptime:
      copyFlashLabel(day,pick(lang,MINI_LABEL_LITERAL("д"),MINI_LABEL_LITERAL("д"),MINI_LABEL_LITERAL("d")));
      formatUptime(out,N,platformUptimeSec(),day);
      return DiagTone::Good;
    case DiagRow::Wifi:
      return formatWifi(out,N,netConnected(),netRSSI());
    case DiagRow::Memory: {
      uint32_t lowest=0,block=0;
      platformLows(lowest,block);
      formatMemory(out,N,ESP.getFreeHeap(),lowest);
      return DiagTone::Good;
    }
    default:
      break;
  }
  ageWords(lang,words);
  copyFlashLabel(off,pick(lang,MINI_LABEL_LITERAL("вимк."),MINI_LABEL_LITERAL("выкл."),MINI_LABEL_LITERAL("off")));
  copyFlashLabel(none,pick(lang,MINI_LABEL_LITERAL("немає"),MINI_LABEL_LITERAL("нет"),MINI_LABEL_LITERAL("none")));
  const DiagWords w{{words[0],words[1],words[2],words[3]},off,none};
  return formatSource(out,N,diagSource(row,c),w);
}

// The values of all rows. Drawn with the frame and then every 10 seconds,
// so the ages and the uptime keep moving.
void drawDiagValues(Language lang,const ClockSettings& c,uint16_t bg) {
  using namespace uspmini;
  for(uint8_t i=0;i<kDiagRows;++i) {
    const DiagRow row=DiagRow(i);
    char value[24];
    const DiagTone tone=diagValue(lang,row,c,value);
    const int width=fitText(kSmoothText,value,value,kDiagRight-kDiagValueLeft);
    const uint16_t color=tone==DiagTone::Warn?C_YELLOW:tone==DiagTone::Off?muted():ink();
    smoothRow(kSmoothText,value,kDiagRight-width,kDiagValueLeft,kDiagRight,diagRowTop(row),color,bg);
  }
}
#else
// Built without the diagnostics screen: it is never in the rotation.
void drawDiagFrame(Language,uint16_t) {}
void drawDiagValues(Language,const ClockSettings&,uint16_t) {}
#endif  // USP_MINI_DIAG_SCREEN
// Alert screen text for a region whose report is only a warning ("yellow")
// or no longer fresh: what NEPTUN says, the region and, when one is known,
// the nearest target (the last rows of the card, which ends at y 188).
void regionalCaution(Language lang,uint16_t color) {
  regionalWarningLine(lang,111,color);
  regionalRegionLine(139,color);
  nearestLines(lang,152,18,color);
}
// The source names no cause of the alert.
const char* noTypeWord(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("ТИП НЕВІДОМИЙ"),MINI_LABEL_LITERAL("ТИП НЕИЗВЕСТЕН"),MINI_LABEL_LITERAL("TYPE UNKNOWN"));
}
// What to do now.
const char* shelterCall(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("ПРЯМУЙТЕ В УКРИТТЯ"),MINI_LABEL_LITERAL("ПРОЙДИТЕ В УКРЫТИЕ"),MINI_LABEL_LITERAL("GO TO SHELTER"));
}
// The source stopped answering.
const char* staleWord(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("ДАНІ ЗАСТАРІЛІ"),MINI_LABEL_LITERAL("ДАННЫЕ УСТАРЕЛИ"),MINI_LABEL_LITERAL("STALE DATA"));
}
// The texts of a full alert in the card: "ТРИВОГА", the causes, and the
// place. A region with a known nearest target shows its two lines and has
// the region name below the call to the shelter. The causes then get a line
// of their own only when they say more than the nearest target does; with
// four lines of text the rows stand closer.
void alarmLines(Language lang,uint8_t threats,uint16_t color) {
  const bool regional=miniClient.regionalMode();
  const uint8_t nearKind=regional?nearestKind():0;   // 0: no nearest target
  // One cause is large; several causes, or an unknown one, a size smaller.
  // A region only knows the targets NEPTUN tracks there. When it tracks none
  // the line stays empty: an empty list does not mean there is no threat.
  char causes[80];
  const int count=threatText(lang,threats,causes);
  const bool causesLine=count&&threats!=nearKind;
  const bool four=nearKind&&causesLine;
  labelFlash(lang,MINI_LABEL_LITERAL("ТРИВОГА"),MINI_LABEL_LITERAL("ТРЕВОГА"),MINI_LABEL_LITERAL("AIR ALERT"),four?107:111,3,color);
  if(causesLine)label(lang,causes,causes,causes,four?133:139,count==1&&!nearKind?3:2,color);
  else if(!regional) {
    const char* word=noTypeWord(lang);
    labelFlash(lang,word,word,word,139,2,color);
  }
  if(nearKind) {
    nearestLines(lang,four?152:141,four?18:22,color);
    regionalRegionLine(224,C_WHITE);
  } else if(regional)regionalRegionLine(169,color);
  else {
    const char* word=kyivCity(lang);
    labelFlash(lang,word,word,word,169,2,color);
  }
}
void drawAlarm(Language lang,Alert alert,uint8_t threats,bool timer) {
  auto* d=gfxDev();
  const auto p=alarmPalette(threats);
  d->fillRoundRect(8,57,224,132,10,p.card);
  if(timer) {
    threatIcon(17,71,threats,p.fg,p.card);
    labelFlash(lang,MINI_LABEL_LITERAL("З МОМЕНТУ ВИЯВЛЕННЯ"),MINI_LABEL_LITERAL("С МОМЕНТА ОБНАРУЖЕНИЯ"),MINI_LABEL_LITERAL("SINCE DETECTED"),64,1,p.fg);
  } else {
    d->fillTriangle(120,66,99,102,141,102,p.fg);
    textAt("!",115,77,2,p.card,p.fg);
  }
  // A region with a fresh "red" report looks like Kyiv; a warning or an old
  // report keeps the cautious screen.
  const bool regional=miniClient.regionalMode();
  if(regional&&miniClient.regionalDisplay()!=uspmini::RegionalDisplay::ReportedActive) {
    regionalCaution(lang,p.fg);
    return;
  }
  alarmLines(lang,threats,p.fg);
  const char *call=shelterCall(lang),*stale=staleWord(lang);
  labelFlash(lang,call,call,call,199,2,C_WHITE);
  if(alert==Alert::StaleActive)labelFlash(lang,stale,stale,stale,224,1,C_YELLOW);
}
void drawDuration(uint32_t seconds,uint8_t threats) {
  char value[16];
  uspmini::formatDuration(value,seconds);
  const auto p=alarmPalette(threats);
  textAt(value,(240-int(strlen(value))*12)/2+10,81,2,p.fg,p.card);
}

// True when the main weather place is chosen: a city or a custom place.
bool weatherPlaceSet(const ClockSettings& clock) {
  return uspmini::validCity(clock.weatherCity)||clock.weatherName[0];
}

/**
 * Screens to rotate through: the ones switched on in the web page that are
 * also set up. Weather needs a city or a custom place, the second weather
 * screen needs the second place, the power page needs
 * an operator and a group; a screen without them would only say "no data".
 */
uspmini::ScreenMask activeScreens(const ClockSettings& clock) {
  uspmini::ScreenMask mask=clock.builtScreens();
  const bool weatherSet=weatherPlaceSet(clock);
  const bool powerSet=clock.miniPowerOperator[0]&&clock.miniPowerGroup[0];
  if(!weatherSet)mask&=~uspmini::kWeatherPageMask;
#if USP_MINI_WORLD_CLOCK
  if(!uspmini::worldClockCount(clock.worldClocks))mask&=~uspmini::kWorldPageMask;
#else
  mask&=~uspmini::kWorldPageMask;
#endif
  if(!clock.weather2Name[0])mask&=~uspmini::kWeather2PageMask;
  if(!USP_MINI_POWER||!powerSet)mask&=~uspmini::kPowerPageMask;
  if(!USP_MINI_SHELLY||!clock.miniShellyHost[0])mask&=~uspmini::kVoltagePageMask;
  if(!USP_MINI_FUEL)mask&=~uspmini::kFuelPageMask;
  // The home server screen only while its values may be shown: fresh, or
  // old but within the "keep" seconds sent with them.
#if USP_MINI_WIDGETS
  // Values that no screen shows are not kept and take no memory.
  if(!clock.wantsHomeValues())g_miniMode.widgets().clear();
  // Alerts come first: when an alert check was not sent for lack of memory,
  // the values are dropped and their memory goes to the alert checks.
  if(miniClient.alertsEnabled()&&miniClient.alertStarved())g_miniMode.widgets().yieldToAlerts(millis());
  if(!g_miniMode.widgets().shown(millis()))mask&=~uspmini::kWidgetsPageMask;
#endif
  // Screens this build leaves out (Formula 1 and others): visibleScreens().
  return uspmini::visibleScreens(mask);
}
} // namespace

// True while the backlight should be raised: during an alert and its test.
bool MiniMode::alertAttention() const { return miniClient.alert()!=Alert::Clear||testAlert_; }
#if USP_SQUARE_SCREEN
uint8_t MiniMode::glassSteps(uint8_t bright,uint8_t usual) {
  const bool alert=uspmini::alarmVisible(miniClient.alert())||testAlert_;
  const uint32_t now=millis();
  alertLight_.update(now,alert,miniClient.threats());
  if(alert)return alertLight_.steps(now,bright,usual);
  // Without a connection nobody knows: that is no reason for a bright night.
  if(alertAttention())return uspmini::AlertLight::readable(usual);
  return idle_.steps(now,usual,uspmini::idleLight(usual));
}
#endif

static void configureFeeds(const Settings& settings) {
  uspmini::hubState().use(settings.hub);
  miniClient.setAlertRegion(settings.clock.miniAlertRegion);
  miniClient.setAlertDistrict(settings.clock.miniDistrictKey,
                              settings.clock.miniDistrictName);
  miniClient.setWeatherLocation(settings.clock.lat,settings.clock.lon,settings.clock.weatherId,settings.clock.miniForecastDays);
  // Data is downloaded only for screens that are shown.
  const uspmini::ScreenMask screens=activeScreens(settings.clock);
  miniClient.setWeatherEnabled((screens&uspmini::kWeatherPageMask)||
      (weatherPlaceSet(settings.clock)&&settings.clock.ownNeeds('w','w')));
  miniClient.setWeather2(screens&uspmini::kWeather2PageMask,settings.clock.weather2Lat,
                         settings.clock.weather2Lon,settings.clock.weather2Id);
  miniClient.setAir(settings.clock.miniAirOn);
  miniClient.setBetaUpdates(settings.clock.miniBetaUpdates);
  miniClient.setAlertsEnabled(settings.clock.miniAlertsOn);
#if USP_MINI_CURRENCY
  miniClient.setCurrency(screens&uspmini::kCurrencyPageMask,settings.clock.miniCurrencySource);
#endif
#if USP_MINI_CRYPTO
  miniClient.setCrypto(screens&uspmini::kCryptoPageMask,settings.clock.miniCoinList);
#endif
#if USP_MINI_FUEL
  miniClient.setFuel((screens&uspmini::kFuelPageMask)?
                     uspmini::shownFuelList(settings.clock.miniFuelList):0);
#endif
#if USP_MINI_SPORTS
  miniClient.setSports((screens&uspmini::kSportsPageMask)?chosenSportsViews(settings.clock):0,
                       settings.clock.miniFootball);
#endif
#if USP_MINI_ALERT_MAP
  miniClient.setAlertMap(screens&uspmini::kAlertMapPageMask);
  miniClient.setMapKinds((screens&uspmini::kAlertMapPageMask)&&settings.clock.miniMapKinds,
      settings.clock.miniMapViews&uspmini::kMapViewOblast?uspmini::mapArea(uspmini::mapRegion(
          settings.clock.miniMapRegion,miniClient.alertRegion())):0);
#endif
  miniClient.setPower(screens&uspmini::kPowerPageMask,settings.clock.miniPowerOperator,settings.clock.miniPowerGroup);
  // Reuse the same poll for Voltage, the comparison view and SvitloBot.
#if USP_MINI_POWER
  const bool svitloShelly=settings.clock.miniSvitlobotMode==uint8_t(uspmini::SvitlobotMode::Shelly)&&
      uspmini::validSvitlobotKey(settings.clock.miniSvitlobotKey);
  miniClient.compareHost(settings.clock.miniPowerLayout==uint8_t(uspmini::PowerLayout::CompareHost));
#else
  const bool svitloShelly=false;
#endif
  const bool compare=(screens&uspmini::kPowerPageMask)&&
      settings.clock.miniPowerLayout==uint8_t(uspmini::PowerLayout::Compare);
  // The history of events needs the meter also without its screen.
  const bool history=USP_MINI_HISTORY&&settings.clock.miniHistory;
  miniClient.setShelly((screens&uspmini::kVoltagePageMask)||svitloShelly||compare||history,settings.clock.miniShellyHost,
                       settings.clock.miniShellyType,settings.clock.miniShellyPhase);
#if USP_MINI_POWER
  miniClient.setSvitlobot(settings.clock.miniSvitlobotMode,settings.clock.miniSvitlobotKey,
                          settings.clock.miniSvitlobotOffSec,settings.clock.miniSvitlobotHost);
#endif
}

#if USP_MINI_SAVING
// Look at the night mode and at the charge of the UPS, and tell the
// downloads. The charge is the first value of a fresh "battery" layout of
// the Home server screen; old values do not count.
void MiniMode::updateSaving(const ClockSettings& clock) {
  int charge=uspmini::kNoCharge;
#if USP_MINI_WIDGETS
  const uspmini::WidgetSnapshot* values=widgets_.fresh(millis());
  if(values&&values->layout==uspmini::WidgetLayout::Battery)
    charge=uspmini::batteryCharge(values->items[0]);
#endif
  saving_.update(clock.miniSaveNight&&clockNightActive(),clock.miniSaveBattery,charge,millis());
  miniClient.setSaving(saving_.on());
}
#endif

void MiniMode::service(const Settings& settings) {
#if USP_MINI_SAVING
  updateSaving(settings.clock);
#endif
#if USP_SQUARE_SCREEN
  uspmini::amoledInputTurn(settings.rotation);
#endif
  const auto lang=settings.clock.lang=="ru"?Language::Ru:
      settings.clock.lang=="en"?Language::En:Language::Uk;
  // Both optional allocations retry on their own timers inside the setters.
  // Keep those paths live even without a settings save.
  if(feedsPending_||miniClient.weather2NoMemory()||
      (miniClient.powerEnabled()&&!miniClient.powerAllocated())) {
    configureFeeds(settings);
    feedsPending_=false;
  }
  { loopdiag::Scope timed(loopdiag::Screens); render(settings,lang); gfxShow(); }
  { loopdiag::Scope timed(loopdiag::Downloads); miniClient.service(); }
  { loopdiag::Scope timed(loopdiag::Screens); render(settings,lang); gfxShow(); }
}

/**
 * Everything one screen update needs, read once at the start of render().
 * Comparing it with the values kept from the last update tells what changed.
 */
struct MiniMode::View {
  // Group fields by alignment to keep the per-frame stack snapshot small.
  int64_t powerEpoch=0;
  const ClockSettings* clock=nullptr;
  const uspmini::PowerSnapshot* power=nullptr;
#if USP_MINI_AIDA64
  const Aida64Settings* pc=nullptr;   // colour limits and look of the PC screen
#endif
  tm now{};
  int second=-1,date=-1;               // second of the day, day number
  uint32_t nearest=0;                  // nearestKey() of the nearest target, 0: none
  uint32_t revision=0,powerRevision=0;
  uint32_t shellyRevision=0;
  uint32_t currencyRevision=0;         // data of the shown screen: currency, crypto, fuel, home server or map
  uint32_t lasted=0;                   // its length in seconds
  int powerMinute=-1;
  int agoMinutes=-1;                   // minutes since the last alert ended
  int curfew=-1;                       // minute when the curfew ends, -1: none now
  uspmini::PowerGeometry powerLook{};  // sizes of the power page parts
  uint16_t region=0;
  uint16_t oblast=0;                   // map screen: the region shown enlarged, 0: Ukraine
  uint16_t dots=0;
  uint16_t bg=0;
  uint16_t frame=0;                    // alert frame colour, 0: no frame
  Language lang=Language::Uk;
  Page page=Page::Time;
  Alert alert=Alert::Unknown;
  uspmini::RegionalDisplay regional=uspmini::RegionalDisplay::Unknown;
  uspmini::PowerViewState powerState=uspmini::PowerViewState::Unknown;
  uspmini::ShellyView shelly=uspmini::ShellyView::Off;   // voltage screen
  uint8_t threats=0;
#if USP_SQUARE_SCREEN
  bool alertRests=false;               // a long alert, see MiniAlertLight.h
  bool quiet=false;                    // no alert for minutes, and nobody touched the glass
#endif
  uint8_t alertsToday=0;               // alerts seen today
  bool valid=false;
  bool alarm=false;
  bool weather=false;                  // weather of the shown weather screen is fresh
  bool weather2=false, combined=false; // independently track second-place expiry
  bool test=false;                     // the test alert asked from the web page
  bool asked=false;                    // a screen was asked just now (web page or touch)
  bool allClear=false;                 // an alert ended in the last ten minutes
  uspmini::NewYear newYear=uspmini::NewYear::Off;   // New Year look of the clock screen
  uspmini::SportsView sports=uspmini::SportsView::Calendar;   // view of the sports screen
#if USP_MINI_TIMER
  uspmini::TimerView timer;            // the running timer (MiniTimer.h)
#endif
};

namespace {
// The power page uses Kyiv time from its own calendar code (the main clock
// may be set to another city), so its clock fields are replaced here.
void usePowerClock(MiniMode::View& v,int64_t epoch) {
  const auto fields=uspmini::powerClockFields(epoch,v.valid);
  v.second=fields.secondOfDay;
  v.valid=v.second>=0;
  v.date=v.valid?int(uspmini::dateId(fields.date)):-1;
  if(!v.valid)return;
  v.now.tm_year=fields.date.y-1900;v.now.tm_mon=fields.date.m-1;v.now.tm_mday=fields.date.d;
  v.now.tm_hour=v.second/3600;v.now.tm_min=v.second/60%60;v.now.tm_sec=v.second%60;
}
// Data of the power page: plan, its state and the "now" marker minute.
void readPower(MiniMode::View& v) {
  const int64_t epoch=v.valid?int64_t(time(nullptr)):0;
  v.powerState=miniClient.powerState();
  v.powerRevision=miniClient.powerRevision();
  usePowerClock(v,epoch);
  // The panel's own clock is good enough to place the kept plan while the
  // time servers do not answer; powerState then says it is not current.
  v.powerEpoch=v.valid?epoch:0;
  v.power=miniClient.power();
  v.powerMinute=uspmini::powerMarkerMinute(powerDayKnown(v.power,v.powerEpoch,false),v.second);
  const bool tomorrow=powerDayKnown(v.power,v.powerEpoch,true)&&
      v.power->tomorrow.count>0;
  v.powerLook=uspmini::powerGeometry(uspmini::PowerLayout(v.clock->miniPowerLayout),
      {v.clock->miniPowerLargeCells,v.clock->miniPowerShowProgress,v.clock->miniPowerShowNote},
      tomorrow);
}
uint16_t readDots(const ClockSettings& clock,Alert alert,bool weatherFresh) {
  uspmini::StatusInputs in;
  in.off=clock.miniDotsOff;
  in.wifi=netConnected();
  in.alertsOn=clock.miniAlertsOn;
  in.alert=alert;
  in.weatherOn=activeScreens(clock)&uspmini::kWeatherPageMask;
  in.weatherFresh=weatherFresh;
  in.weatherSeen=miniClient.weatherSeen();
  in.powerOn=miniClient.powerEnabled();
  in.power=miniClient.powerState();
  in.shelly=miniClient.shellyView();
  return uspmini::statusDots(in);
}
} // namespace

void MiniMode::showTestAlert(uint8_t seconds) {
  testAlert_=true;testAlertAt_=millis();testAlertMs_=uint32_t(seconds)*1000u;
}

// A message to show at once (/api/notify). It replaces the message or the
// update reminder that is on the screen. False when there was no memory
// for the text: nothing is shown then.
bool MiniMode::showNotice(const char* text,uint8_t seconds) {
  const bool shown=startNotice(text,seconds);
  noticeUpdate_=false;
#if USP_MINI_MQTT_WIDGETS
  noticeQueued_=false;
#endif
  return shown;
}

#if USP_MINI_MQTT_WIDGETS
// While an alert check cannot be sent for lack of memory, no message is
// taken: the memory is left to the alerts.
uspmini::NoticeError MiniMode::queueNotice(const uspmini::Notice& notice) {
  if(miniClient.alertsEnabled()&&miniClient.alertStarved())return uspmini::NoticeError::NoMemory;
  return notices_.add(notice,millis());
}

// Put the next waiting message on the screen when its turn has come. An
// alert, the test alert and a message shown at once come first.
void MiniMode::nextNotice(const View& v) {
  if(miniClient.alertsEnabled()&&miniClient.alertStarved())notices_.clear();
  const bool direct=notice_&&!noticeUpdate_&&!noticeQueued_;
  const auto* next=notices_.step(millis(),v.alarm||v.test||direct);
  if(!next)return;
  if(showNotice(next->text,next->sec))noticeQueued_=true;
  else notices_.step(millis(),true);   // no memory: it waits for another turn
}
#endif

// True while messages wait for their turn: the update reminder then waits too.
bool MiniMode::noticesWait() const {
#if USP_MINI_MQTT_WIDGETS
  return notices_.waiting()>0;
#else
  return false;
#endif
}

// The text is kept only while it is shown, so a panel that never gets a
// message spends no memory on it. Without free memory nothing is shown
// and false is returned.
bool MiniMode::startNotice(const char* text,uint8_t seconds) {
  notice_.reset(new(std::nothrow) char[kNoticeSize]);
  if(!notice_)return false;
  strlcpy(notice_.get(),text?text:"",kNoticeSize);
  noticeAt_=millis();noticeMs_=uint32_t(seconds)*1000u;noticeDrawn_=false;
  noticeNews_=false;   // tellNews() sets it for its own message
#if USP_MINI_MEDS
  noticeMeds_=false;   // and remindMeds() for its own
#endif
  return true;
}

// Requests from the web page: a screen to show now, or the test alert.
// A real alert comes first: the test is dropped while one is on.
void MiniMode::applyWebRequests(View& v,uspmini::ScreenMask screens) {
  if(pageWanted_&&rotation_.show(millis(),screens,wantedPage_)){v.page=wantedPage_;v.asked=true;}
  pageWanted_=false;
  if(testAlert_&&(v.alarm||uint32_t(millis()-testAlertAt_)>=testAlertMs_))testAlert_=false;
  if(!testAlert_)return;
  v.test=true;
  v.page=Page::Alert;
}

#if USP_MINI_SMART_ROTATION && USP_MINI_POWER
namespace {
// What is known about the mains: from the source of the SvitloBot reports
// when it checks a Shelly or a home device, otherwise from the Shelly of
// the voltage screen.
uspmini::Mains mainsNow() {
  const auto mode=miniClient.svitlobotMode();
  if(mode==uspmini::SvitlobotMode::Shelly||mode==uspmini::SvitlobotMode::Host)
    return miniClient.svitlobotMains();
  return miniClient.mainsWatch().state(millis(),uspmini::kSvitlobotOffDefaultSec*1000u);
}
// Minutes until the next outage of the schedule, also a possible one, and
// the minute it begins; -1 when none is known or one is on.
int outageLeft(uint32_t& start) {
  const auto* plan=miniClient.power();
  if(!plan||miniClient.powerState()!=uspmini::PowerViewState::Reported)return -1;
  const int64_t now=time(nullptr);
  const auto next=uspmini::nextDisplayPowerBoundary(*plan,now,true);
  if(!next.valid||next.active)return -1;
  start=uint32_t(now/60)+next.left;
  return next.left;
}
} // namespace

// Look for the events the owner chose (ScreenPlan::events) and remember
// the screen each one asks for. The sources are read in every mode, so a
// change from before an event was switched on does not count later.
void MiniMode::noteEvents(const ClockSettings& c,uspmini::ScreenMask screens) {
  const uint32_t now=millis();
  const uint8_t wanted=c.miniScreenPlan.events;
  Page page=Page::Power;
  if(events_.mainsChanged(mainsNow())&&(wanted&uspmini::kEventMains)&&
     uspmini::mainsPage(screens,page))events_.ask(now,page,uspmini::kEventMains);
  if(!(wanted&uspmini::kEventOutage)||!(screens&uspmini::kPowerPageMask))return;
  uint32_t start=0;
  const int left=outageLeft(start);   // sets `start`, so not inside the next call
  if(events_.outageNear(left,start))events_.ask(now,Page::Power,uspmini::kEventOutage);
}

// Show the screen an event asks for, for one turn. A screen the owner has
// just chosen stays for a while first.
void MiniMode::applyEvents(View& v,uspmini::ScreenMask screens,bool busy) {
  const uint32_t now=millis();
  if(v.asked)events_.rest(now);
  Page page;
  if(!events_.due(now,busy||v.alarm||v.test||notice_,v.clock->miniScreenPlan.events,page))return;
  if(!rotation_.show(now,screens,page))return;
  v.page=page;
  v.asked=true;
}
#endif

// Which screen is shown now: the next one of the rotation, or the one the
// web page asked for. The alert screen may join the rotation (see
// rotationScreens()).
void MiniMode::readPage(View& v, const Settings& settings) {
  const ClockSettings& c=*v.clock;
  uspmini::ScreenMask screens=uspmini::rotationScreens(uspmini::weatherRotationMask(activeScreens(c),c.miniWeatherLayout),v.alert,
      c.miniAlertPriority,c.miniAlertInRotation);
#if USP_MINI_WIDGETS
  const uint16_t widgetsSec=widgetsTurnSec();
#else
  const uint16_t widgetsSec=0;
#endif
#if USP_MINI_AIDA64
  const bool pcFresh=uspmini::aida64Fresh();
  if(settings.aida64.inRotation && pcFresh)screens|=uspmini::kAida64LiveMask;
  v.pc=&settings.aida64;
#endif
  const uspmini::ScreenPlan* plan=USP_MINI_SMART_ROTATION?&c.miniScreenPlan:nullptr;
#if USP_SQUARE_SCREEN
  menuScreens_=screens;
  uspmini::ScreenPlan held=c.miniScreenPlan;
  if(heldPage_!=uspmini::kNoPin){held.pinned=heldPage_;plan=&held;}
#endif
  v.page=rotation_.update(millis(),screens,c.miniRotateSec,
      uspmini::interruptRotation(v.alert,c.miniAlertPriority),screenAction_,c.miniScreenOrder,
      widgetsSec,plan);
  v.asked=screenAction_!=uspmini::ScreenAction::None;   // a touch
  screenAction_=uspmini::ScreenAction::None;
#if USP_MINI_AIDA64
  // The priority PC screen stays: a screen asked from the web page is not
  // shown, as during a priority alert. The test alert still comes first.
  if(settings.aida64.priority && pcFresh)pageWanted_=false;
#endif
  applyWebRequests(v,screens);
#if USP_SQUARE_SCREEN
  // While the screens are on hold, another one that was asked for stays.
  if(v.asked&&heldPage_!=uspmini::kNoPin&&uint8_t(v.page)<uspmini::kScreenIds)heldPage_=uint8_t(v.page);
#endif
#if USP_MINI_SMART_ROTATION && USP_MINI_POWER
  if(v.second!=lastSecond_)noteEvents(c,screens);   // once a second is enough
#if USP_MINI_AIDA64
  applyEvents(v,screens,settings.aida64.priority && pcFresh);
#else
  applyEvents(v,screens,false);
#endif
#endif
  // The New Year fireworks take the place of any screen but an alert (then
  // they are off) and the priority PC screen.
  v.newYear=uspmini::newYearNow(v.now,v.valid,v.alarm||v.test);
  if(v.newYear==uspmini::NewYear::Fireworks)v.page=Page::Time;
#if USP_MINI_AIDA64
  v.page=uspmini::pcScreenFirst(v.page,settings.aida64.priority,pcFresh);
#endif
  readTimer(v);
}

// A running timer takes the place of any screen but the alert screen. A
// screen asked for from the web page or by touch stays for one turn first.
void MiniMode::readTimer(View& v) {
#if USP_MINI_TIMER
  const uint32_t now=millis();
  v.timer=timer_.view(now);
  if(v.asked)timer_.giveWay(now,uspmini::screenInterval(v.clock->miniRotateSec));
  if(timer_.shown(now,v.timer)&&v.page!=Page::Alert)v.page=Page::Timer;
#endif
}

MiniMode::View MiniMode::read(const Settings& settings,Language lang) {
  View v;
  v.clock=&settings.clock;
  v.lang=lang;
  v.valid=clockNow(v.now);
  v.second=v.valid?v.now.tm_hour*3600+v.now.tm_min*60+v.now.tm_sec:-1;
  v.date=v.valid?v.now.tm_year*366+v.now.tm_yday:-1;
  v.curfew=uspmini::curfewEnd(settings.clock.miniCurfewOn,settings.clock.miniCurfewStartMin,
                              settings.clock.miniCurfewEndMin,v.valid?v.second/60:-1);
  v.alert=miniClient.alert();
  v.threats=miniClient.threats();
#if USP_SQUARE_SCREEN
  v.alertRests=alertLight_.rests();
#endif
#if USP_MINI_NEAREST
  if(const auto* target=miniClient.nearestTarget())v.nearest=uspmini::nearestKey(*target);
#endif
  v.regional=miniClient.regionalDisplay();
  v.region=miniClient.alertRegion();
  v.alarm=uspmini::alarmVisible(v.alert);
  duration_.update(v.alarm,v.region,millis());
  noteAlertEnd(v);
  readPage(v,settings);
#if USP_MINI_ALERT_MAP
  if(mapTurn_.update(millis(),v.page==Page::AlertMap,settings.clock.miniMapViews,
                     uspmini::mapViewSec(settings.clock.miniScreenPlan,
                                         settings.clock.miniRotateSec))==uspmini::kMapViewOblast)
    v.oblast=uspmini::mapRegion(settings.clock.miniMapRegion,v.region);
#endif
  v.sports=sportsTurns_.update(millis(),v.page==Page::Sports,
      uint32_t(uspmini::screenTurn(&settings.clock.miniScreenPlan,Page::Sports,
                                   settings.clock.miniRotateSec))*1000u,
      chosenSportsViews(settings.clock));
  v.weather=v.page==Page::Weather2?miniClient.weather2Fresh():miniClient.weatherFresh();
  v.combined=v.page==Page::Weather&&uspmini::combinedWeather(activeScreens(settings.clock),settings.clock.miniWeatherLayout);
  v.weather2=v.combined&&miniClient.weather2Fresh();
  v.revision=miniClient.weatherViewRevision(v.page==Page::Weather2,v.combined);
  if(v.page==Page::Power)readPower(v);
  v.shelly=miniClient.shellyView();
  v.shellyRevision=miniClient.shellyRevision();
  v.currencyRevision=
#if USP_MINI_CRYPTO
      v.page==Page::Crypto?miniClient.cryptoRevision():
#endif
      v.page==Page::Fuel?fuelDrawKey(settings.clock):
#if USP_MINI_WIDGETS
      v.page==Page::Widgets?widgetsKey():
#endif
#if USP_MINI_ALERT_MAP
      v.page==Page::AlertMap?mapDrawKey():
#endif
#if USP_MINI_OWN_SCREENS
      uspmini::ownPage(v.page)?ownDrawKey(settings.clock,v.page,v.second):
#endif
      v.page==Page::Sports?sportsDrawKey(v.sports):
#if USP_MINI_CURRENCY
      miniClient.currencyRevision();
#else
      0;
#endif
  if(v.page!=Page::Alert)v.dots=readDots(settings.clock,v.alert,miniClient.weatherFresh());
  // An alert colours the whole background, or (owner's choice) only a
  // frame round the edges. The alert screen itself is always fully coloured.
  // On an AMOLED the full colour gives way to the frame after a minute, so
  // the same bright points do not shine for hours.
  const bool rest=USP_SQUARE_SCREEN&&duration_.seconds()>=60;
  const bool frame=v.alarm&&(settings.clock.miniAlertFrame||rest)&&v.page!=Page::Alert;
  s_alarmScreen=(v.alarm&&!frame)||v.test;
  // Under the colours of an alert every theme gives way to the usual one.
  s_theme=s_alarmScreen?0:settings.clock.miniTheme;
#if USP_MINI_SAVING
  s_noSeconds=saving_.on()&&!alertAttention();   // an alert looks as always
#endif
  // The owner's background (or the usual dark one) everywhere, except when
  // an alert colours the whole screen.
  v.bg=s_alarmScreen?alarmPalette(v.threats).bg:quietBackground(settings.clock);
  // The frame has the card colour of the alert: yellow for drones, purple
  // for ballistic missiles, red for everything else.
  v.frame=!frame?0:alarmPalette(v.threats).card;
  return v;
}

namespace {
// The test alert says "ТЕСТ, НЕ ТРИВОГА" in the place of "go to shelter",
// so nobody takes it for a real alert.
const char* testWord(Language lang) {
  return pick(lang,MINI_LABEL_LITERAL("ТЕСТ, НЕ ТРИВОГА"),MINI_LABEL_LITERAL("ТЕСТ, НЕ ТРЕВОГА"),
              MINI_LABEL_LITERAL("TEST, NOT AN ALERT"));
}
void testMark(Language lang,uint16_t bg) {
  gfxDev()->fillRect(0,197,240,20,bg);
  const char* word=testWord(lang);
  labelFlash(lang,word,word,word,199,2,C_WHITE);
}
// Width in points of `text` in the 17 px font of the screen messages.
int noticeWidth(const char* text) { return uspmini::smoothWidth(kSmoothText,text); }
// A screen message (/api/notify or the update reminder): up to four
// centred lines on a dark screen.
void noticeScreen(const char* text) {
  gfxDev()->fillScreen(base());
  gfxDev()->fillRoundRect(8,40,224,160,10,tile());
  char line[MiniMode::kNoticeSize];
  for(int n=0,y=60;n<uspmini::kNoticeLines&&*text;++n,y+=30) {
    text=uspmini::noticeLine(text,line,noticeWidth);
    if(!line[0])break;   // nothing left that fits
    uspmini::smoothCentered(kSmoothText,line,y,ink(),tile());
  }
}
#if USP_MINI_MEDS
// One dose of the reminder: "08:00 · Вітамін D" and below "1 таблетка". The
// dose has a line of its own, so that a long name never cuts it.
constexpr int kMedCardX=16,kMedCardRight=226;
void remindDose(Language lang,const uspmini::DoseRow& row,bool hidden,int top) {
  using namespace uspmini;
  int x=doseTime(row,kMedCardX,top,tile());
  char line[100],room[100];
  copyFlashLabel(line,MINI_LABEL_LITERAL(" · "));
  x=smoothText(kSmoothSmall,line,x,top,muted(),tile());
  doseName(lang,row,hidden,line);
  wholeOrDots(line,x,top,kMedCardRight,ink(),tile(),room);
  if(hidden)return;
  USP_SNPRINTF(line,sizeof(line),"%.*s",row.textBytes-row.nameBytes-1,row.line+row.nameBytes+1);
  wholeOrDots(line,kMedCardX,top+kMatchLine,kMedCardRight,C_YELLOW,tile(),room);
}
// The reminder of the medicines, on the same dark card as a message: what is
// to be taken now, up to four doses, and where to answer.
void medsScreen(Language lang,const ClockSettings& clock,const uspmini::DoseNotes& notes) {
  using namespace uspmini;
  DoseRow rows[kDoseRows];
  const int count=doseRows(clock.miniMeds.c_str(),notes,time(nullptr),true,rows);
  gfxDev()->fillScreen(base());
  gfxDev()->fillRoundRect(8,8,224,224,10,tile());
  char line[48];
  copyFlashLabel(line,pick(lang,MINI_LABEL_LITERAL("Час прийняти ліки"),
      MINI_LABEL_LITERAL("Приём лекарств"),MINI_LABEL_LITERAL("Time for medicine")));
  smoothCentered(kSmoothText,line,20,C_YELLOW,tile());
  for(int i=0;i<count&&i<kDoseRows;i++)
    remindDose(lang,rows[i],clock.miniMedsPrivate,54+i*36);
  char more[8]="";
  if(count>kDoseRows)USP_SNPRINTF(more,sizeof(more),"+%d · ",count-kDoseRows);
  const uint32_t ip=netIPv4();
  USP_SNPRINTF(line,sizeof(line),"%s%u.%u.%u.%u",more,unsigned(ip>>24),unsigned(ip>>16&255),
               unsigned(ip>>8&255),unsigned(ip&255));
  smoothCentered(kSmoothSmall,line,206,muted(),tile());
}
#endif
// Alert frame: a band of the alert colour in the outer screen edge.
void drawAlertFrame(uint16_t color) {
  auto* g=gfxDev();
  g->fillRect(0,0,240,kScreenEdge,color);
  g->fillRect(0,240-kScreenEdge,240,kScreenEdge,color);
  g->fillRect(0,0,kScreenEdge,240,color);
  g->fillRect(240-kScreenEdge,0,kScreenEdge,240,color);
}
} // namespace

// Remember when the last alert ended (since start-up) and count the alerts
// of today, for the footer and the status page.
void MiniMode::noteAlertEnd(View& v) {
  // With alerts switched off nothing is known about alerts, so the last end
  // is forgotten and none is recorded (alert() just says "clear" then).
  if(!v.clock->miniAlertsOn||v.region!=lastRegion_)alertEnded_=false;
  if(!v.clock->miniAlertsOn)return;
  lastAlertDate_=v.date;
  if(v.alarm&&!uspmini::alarmVisible(lastAlert_))alertDay_.started(v.date);
  if(v.alert==Alert::Clear&&uspmini::alarmVisible(lastAlert_)) {
    alertEnded_=true;
    alertEndedAt_=millis();
    // duration_ is already reset; lastDuration_ is the value last drawn.
    endedSeconds_=lastDuration_==UINT32_MAX?0:lastDuration_;
    alertDay_.ended(v.date,endedSeconds_);
  }
  if(!alertEnded_)return;
  const uint32_t since=millis()-alertEndedAt_;
  v.allClear=v.alert==Alert::Clear&&uspmini::allClearShown(true,since);
  v.lasted=endedSeconds_;
  v.alertsToday=alertDay_.count(v.date);
  if(!miniClient.regionalMode())v.agoMinutes=int(since/60000);
}

// True when the whole screen has to be drawn again.
bool MiniMode::needsRepaint(const View& v) const {
  const auto& c=*v.clock;
  if(!drawn_||v.lang!=lastLang_||v.page!=lastPage_||timeFormat(c)!=lastTimeFormat_||
     c.miniDateFormat!=lastDateFormat_||c.miniAlertDuration!=lastShowDuration_||
     c.miniAlertFrame!=lastAlertFrame_||(c.clock2Posix[0]!=0)!=lastSecondClock_||
     uspmini::clockLookKey(c.miniClockFace,c.miniSecondsPosition,c.miniClockColors)!=lastClockLook_)return true;
  if(v.newYear!=lastNewYear_)return true;
  // A dot was taken away or put back: only a full repaint wipes the old row.
  if(uspmini::dotsOff(v.dots)!=uspmini::dotsOff(lastDots_))return true;
  if(v.allClear!=lastAllClear_||v.curfew!=lastCurfew_)return true;   // the footer changes its text
  if(v.alert!=lastAlert_||v.region!=lastRegion_||(v.alarm&&v.threats!=lastThreats_)||
     v.bg!=lastBg_||v.frame!=lastFrame_||
     (miniClient.regionalMode()&&v.regional!=lastRegional_))return true;
  if(v.valid!=(lastSecond_>=0)||(!uspmini::weatherPage(v.page)&&v.date!=lastDate_))return true;
  if(v.page==Page::AlertMap&&v.oblast!=lastOblast_)return true;
#if USP_MINI_TIMER
  if(v.page==Page::Timer&&v.timer.drawKey()!=lastTimerKey_)return true;
#endif
  if(v.page==Page::Crypto&&c.miniCoinList!=lastCoinList_)return true;
  if(v.page==Page::Sports&&v.sports!=lastSports_)return true;
  if(v.page==Page::Currency&&(c.miniCurrencySource!=lastCurrencySource_||
                               c.miniCurrencyList!=lastCurrencyList_))return true;
  if(v.page==Page::Power&&(v.powerState!=lastPowerState_||v.powerRevision!=lastPowerRevision_||
                            c.miniPowerLayout!=lastPowerLayout_||
                            v.powerLook.cellH!=lastPowerCellH_))
    return true;
  return uspmini::weatherPage(v.page)&&(c.weatherCity!=lastCity_||v.weather!=lastWeather_||
                                 c.miniWeatherLines!=lastWeatherLines_||v.combined!=lastCombined_||
                                 v.weather2!=lastWeather2_||c.miniWeatherLayout!=lastWeatherLayout_||
                                 v.revision!=lastRevision_);
}

// Full repaint: background, the page's fixed parts and the footer.
void MiniMode::drawFull(const View& v) {
  const auto& c=*v.clock;
  gfxDev()->fillScreen(v.bg);
  s_movingCount=0;
  if(v.page==Page::Alert){drawAlertParts(v);return;}
  if(v.page==Page::Time)drawTime(v.lang,c,v.now,v.valid,v.bg,v.newYear);
  else if(v.page==Page::Power)powerFrame(v.lang,c,v.powerLook,v.bg,v.power&&v.power->backup);
  else if(v.page==Page::Voltage)voltageTitle(v.lang,c,v.bg);
#if USP_MINI_CURRENCY
  else if(v.page==Page::Currency)currencyTitle(v.lang,c,v.bg);
#endif
#if USP_MINI_CRYPTO
  else if(v.page==Page::Crypto)cryptoTitle(v.lang,v.bg);
#endif
  else if(v.page==Page::Fuel)fuelTitle(v.lang,v.bg);
  else if(v.page==Page::World)drawWorldFrame(v.lang,c,v.bg);
  else if(v.page==Page::Sports)sportsTitle(v.lang,v.sports,c.miniFootball,v.bg);
#if USP_MINI_ALERT_MAP
  else if(v.page==Page::AlertMap)mapTitle(v.lang,v.bg);
#endif
#if USP_MINI_AIDA64
  else if(v.page==Page::Aida64)screenTitle(pick(v.lang,"ПК","ПК","PC"),accent(),v.bg);
#endif
  else if(v.page==Page::Diag)drawDiagFrame(v.lang,v.bg);
#if USP_MINI_TIMER
  else if(v.page==Page::Timer)drawTimerFrame(v.lang,v.timer,v.bg);
#endif
#if USP_MINI_WIDGETS
  else if(v.page==Page::Widgets)drawWidgets(v.lang,v.bg);
#endif
#if USP_MINI_POWER
  else if(v.page==Page::Svitlobot)screenTitle("SvitloBot",accent(),v.bg);
#endif
#if USP_MINI_OWN_SCREENS
  else if(uspmini::ownPage(v.page))drawOwnScreen(v.lang,c,v.page,v.now,v.valid,v.bg);
#endif
  else if(v.page==Page::Weather2)drawWeather2(v.lang,c,v.weather,v.bg);
  else if(v.combined)drawCombinedWeather(v.lang,c,v.weather,v.weather2,v.bg);
  else drawWeather(v.lang,c,v.weather,v.bg);
  drawAlertParts(v);
  // Last: the page titles start at y=2, inside the edge band.
  if(v.frame)drawAlertFrame(v.frame);
}

// The part of the screen that tells about alerts: the alert screen below
// its clock, or the footer of any other screen. It is drawn with the whole
// screen, and on its own when only the nearest target changed.
void MiniMode::drawAlertParts(const View& v) {
  const auto& c=*v.clock;
  if(v.page==Page::Alert) {
    drawAlarm(v.lang,v.test?Alert::Active:v.alert,v.threats,c.miniAlertDuration);
    if(v.test)testMark(v.lang,v.bg);
    return;
  }
  if(c.miniAlertsOn&&v.allClear)footerAllClear(v.lang,v.lasted,v.alertsToday);
  else if(c.miniAlertsOn)footer(v.lang,v.alert,v.threats,c.miniAlertDuration,v.agoMinutes,v.curfew);
}

// Parts of the clock screen that change: address, clock, second clock.
void MiniMode::drawTimeParts(const View& v,bool repaint) {
  const auto& c=*v.clock;
  const auto ip=netIPv4();
  const uint32_t update=miniClient.updateRevision();
  if(repaint||ip!=lastPanelIP_||update!=lastUpdateRevision_)
    drawPanelIP(ip,miniClient.updateVersion(),v.bg);
  lastPanelIP_=ip;
  lastUpdateRevision_=update;
  if(USP_MINI_NEW_YEAR&&v.newYear!=uspmini::NewYear::Off&&(repaint||v.second!=lastSecond_))
    uspmini::drawNewYearSecond(v.lang,v.newYear,v.now,timeLayout(c,v.newYear),v.bg);
  const bool ownClock=v.newYear==uspmini::NewYear::Fireworks||v.newYear==uspmini::NewYear::Day;
  // needsRepaint covers clock sync and loss. Two unset times are unchanged.
  const bool minute=repaint||lastSecond_/60!=v.second/60;
  const bool cards=uspmini::ClockFace(c.miniClockFace)==uspmini::ClockFace::Flip;
  // The cards turn only when the clock just went on to the next minute and
  // the turn ends before the next alert check: that check may hold the
  // screen for a moment, and the cards would stop half way.
  if(minute)flip_.stop();
  if(cards&&minute&&!repaint&&uint32_t(v.second-lastSecond_)<=2&&
     miniClient.lanStepFits(uspmini::kFlipMs))
    flip_.start(millis(),uint16_t(lastSecond_/60));
  if(!ownClock&&(flip_.on()||minute||(timeFormat(c)!=0&&v.second!=lastSecond_))) {
    const uspmini::TimeLayout& at=timeLayout(c,v.newYear);
    if(cards)flipFace(v.now,v.valid,v.bg,repaint,minute,v.second!=lastSecond_,c,at,flip_);
    else timeFace(v.now,v.valid,v.bg,minute,c,at);
  }
  if(!ownClock&&c.clock2Posix[0]&&minute)drawSecondClock(c,v.now,v.valid,v.bg);
#if USP_MINI_CLOCK_WEATHER
  // Another temperature or picture, or a forecast that came or became
  // stale: only the date line is drawn again (a full repaint has just
  // drawn it).
  const uspmini::ClockWeather weather=clockWeatherNow();
  if(!repaint&&weather!=lastClockWeather_&&v.newYear!=uspmini::NewYear::Fireworks)
    drawClockDate(v.lang,c,v.now,v.valid,weather,v.bg,v.newYear);
  lastClockWeather_=weather;
#endif
}

// The next step of the moving weather pictures, when the owner wants them.
// Nothing waits for a step: a busy panel leaves some out. The pictures stand
// still during an alert, while the panel saves energy and just before an
// alert check.
void MiniMode::drawWeatherMotion(const View& v,bool repaint) {
  if(!v.clock->miniWeatherMotion||v.alarm||v.test)return;
#if USP_MINI_SAVING
  if(saving_.on())return;
#endif
  const uint8_t step=uspmini::weatherStep(millis());
  if((!repaint&&step==lastWeatherStep_)||!miniClient.lanStepFits(uspmini::kWeatherStepMs))return;
  lastWeatherStep_=step;
  for(int i=0;i<s_movingCount;++i)weatherMotion(s_moving[i],step,v.bg);
}

// Parts of the power page that change: card, Kyiv clock, bands, tomorrow.
void MiniMode::drawPowerParts(const View& v,bool repaint) {
  const auto update=uspmini::powerUiUpdate(repaint,v.second,lastSecond_,v.powerMinute,lastPowerMinute_);
  // Only today is drawn in the two 12-hour bands (owner's choice since
  // 0.2.4). The countdown may still use tomorrow's data across midnight.
  const auto& g=v.powerLook;
  if(update.minute||update.timeline)powerCountdown(v.lang,v.power,v.powerState,v.powerEpoch,g);
  // The clock goes after the card body, which shares its background.
  if(update.minute||update.colon)powerClock(v.now,v.valid,update.minute,update.colon,g);
  const auto layout=uspmini::PowerLayout(v.clock->miniPowerLayout);
#if USP_MINI_POWER
  const bool host=layout==uspmini::PowerLayout::CompareHost;
  if(layout==uspmini::PowerLayout::Compare||host){
    const bool changed=host?miniClient.statusRevision()!=lastStatusRevision_:
        v.shellyRevision!=lastShellyRevision_||v.shelly!=lastShelly_;
    // The bottom line takes turns every 8 seconds: now, totals, plan.
    // Builds without the totals (USP_MINI_POWER_TOTALS=0) always show "now".
    const auto line=uspmini::compareLine(v.second,USP_MINI_POWER_TOTALS);
    const int8_t phase=int8_t(line);
    if(!update.timeline&&!update.minute&&!changed&&v.dots==lastDots_&&
       phase==lastComparePhase_)return;
    lastComparePhase_=phase;
    const uint16_t chart=powerChartBg(v.bg);
    const int now=uspmini::kyivPowerMinute(v.powerEpoch);
    const auto date=now>=0?uspmini::dateId(uspmini::kyivDay(v.powerEpoch)):0;
    const auto* plan=powerDayKnown(v.power,v.powerEpoch,false)?&v.power->today:nullptr;
    // Another turn of the bottom line alone leaves the bands as they are.
    for(int half=0;half<2;++half){
      if(update.minute||update.timeline||(changed&&now/kPowerHalfDay==half))
        compareBand(v.lang,plan,date,now,half,chart,host);
    }
#if USP_MINI_POWER_TOTALS
    if(line!=uspmini::CompareLine::Now&&date)compareToday(v.lang,plan,date,now,chart,host,line);
    else
#endif
    compareNow(v.lang,plan,now,*v.clock,chart);
    return;
  }
#endif
  if(!update.timeline)return;
  const uint16_t chart=powerChartBg(v.bg);
  if(layout==uspmini::PowerLayout::List){
    powerList(v.lang,v.power,v.powerEpoch,chart);
    return;
  }
  if(layout==uspmini::PowerLayout::Grid){
    // Each minute only the hour frame may move; the rest stays as drawn.
    if(!repaint&&powerGridHour(v.power,v.powerEpoch,lastPowerMinute_,v.powerMinute,g,chart))
      return;
    powerGrid(v.power,v.powerEpoch,g,chart);
  }else{
    powerBand(v.power,v.powerEpoch,0,chart);
    powerBand(v.power,v.powerEpoch,1,chart);
  }
  if(g.bottomLine)powerTomorrow(v.lang,v.power,v.powerEpoch,chart);
}

// Status dots, the "last alert" footer line and the alert duration.
void MiniMode::drawCommonParts(const View& v,bool repaint) {
  const auto& c=*v.clock;
  if(v.page!=Page::Alert&&(repaint||v.dots!=lastDots_))drawStatusDots(v.dots);
  const int key=footerPlaceKey(v.agoMinutes);
  if(!repaint&&key!=lastAgoKey_&&v.page!=Page::Alert&&c.miniAlertsOn&&!v.alarm&&
     !v.allClear&&v.curfew<0&&!miniClient.regionalMode())footerPlace(v.lang,v.agoMinutes);
  lastAgoKey_=key;
  // A new nearest target (its distance changes with almost every target
  // list) redraws only the alert part, so the screen does not blink. On the
  // alert screen the lines below the card are wiped first: the region name
  // stands there only while a nearest target is known.
  const bool nearest=!repaint&&v.nearest!=lastNearest_;
  if(nearest) {
    if(v.page==Page::Alert)gfxDev()->fillRect(0,189,240,51,v.bg);
    drawAlertParts(v);
  }
  if(!c.miniAlertDuration||(!repaint&&!nearest&&duration_.seconds()==lastDuration_))return;
  if(v.page==Page::Alert)drawDuration(duration_.seconds(),v.threats);
  else if(v.alarm)footerDuration(duration_.seconds(),v.threats);
}

// Keep this update's values to compare with on the next one.
void MiniMode::remember(const View& v) {
  const auto& c=*v.clock;
  lastDuration_=duration_.seconds();
  lastTimeFormat_=timeFormat(c); lastDateFormat_=c.miniDateFormat;
  lastClockLook_=uspmini::clockLookKey(c.miniClockFace,c.miniSecondsPosition,c.miniClockColors);
  lastSecondClock_=c.clock2Posix[0]!=0;
  lastShowDuration_=c.miniAlertDuration;
  lastAlertFrame_=c.miniAlertFrame;
#if USP_SQUARE_SCREEN
  lastQuiet_=v.quiet;
#endif
  drawn_=true; lastPage_=v.page; lastLang_=v.lang; lastCity_=c.weatherCity;
  lastWeatherLines_=c.miniWeatherLines;
  lastSports_=v.sports;
  lastDate_=v.date; lastSecond_=v.second; lastAlert_=v.alert; lastThreats_=v.threats;
  lastNearest_=v.nearest;
  lastBg_=v.bg; lastFrame_=v.frame;
  lastAllClear_=v.allClear;
  lastNewYear_=v.newYear;
  lastCurfew_=v.curfew;
  lastWeather_=v.weather; lastWeather2_=v.weather2; lastCombined_=v.combined;
  lastWeatherLayout_=c.miniWeatherLayout; lastRevision_=v.revision;
  lastOblast_=v.oblast;
  lastRegion_=v.region; lastRegional_=v.regional; lastDots_=v.dots;
  lastStatusRevision_=miniClient.statusRevision();
  lastShelly_=v.shelly; lastShellyRevision_=v.shellyRevision;
  lastCurrencyRevision_=v.currencyRevision;
  lastCoinList_=c.miniCoinList;
  lastCurrencySource_=c.miniCurrencySource; lastCurrencyList_=c.miniCurrencyList;
  lastPowerState_=v.powerState;lastPowerRevision_=v.powerRevision;lastPowerMinute_=v.powerMinute;
  lastPowerLayout_=c.miniPowerLayout;
  lastPowerCellH_=v.powerLook.cellH;
#if USP_MINI_TIMER
  lastTimerLeft_=v.timer.left;lastTimerKey_=v.timer.drawKey();
#endif
}

namespace {
// True when nothing more important than the update reminder wants the
// screen (MiniUpdateReminder.h). A running timer is more important.
bool reminderQuiet(const MiniMode::View& v) {
  return v.page!=Page::Timer&&uspmini::reminderQuiet(v.alert,v.test,v.allClear,v.asked);
}
} // namespace

// A screen message covers the screen until its time is over or an alert
// begins. The update reminder also goes away as soon as anything more
// important wants the screen, or its version is no longer the newer one.
// So does the message "Updated to ...": it counts as shown only after its
// whole time, otherwise it comes again. Returns true while a message is shown.
bool MiniMode::drawNotice(const View& v) {
  if(!notice_)return false;
  const bool newsStale=noticeNews_&&(news_!=uspmini::News::All||!reminderQuiet(v));
  const bool stale=newsStale||(noticeUpdate_&&!updateReminder_.keep(reminderQuiet(v),
      miniClient.updateVersion()[0]!=0,miniClient.updateRevision()));
  // The test alert comes first as well: it shows what an alert looks like.
  if(v.alarm||v.test||stale||uint32_t(millis()-noticeAt_)>=noticeMs_) {
    if(noticeNews_&&!v.alarm&&!v.test&&!stale) {
      news_=uspmini::News::Card;   // the message is not shown again
      uspmini::saveNews(LittleFS,FW_VERSION,news_);
    }
#if USP_MINI_MEDS
    if(noticeMeds_&&(v.alarm||v.test))dosesShownAt_=0;   // it comes again after the alert
#endif
    notice_.reset();
    drawn_=false;   // draw the usual screen again
    return false;
  }
#if USP_MINI_MEDS
#if USP_SQUARE_SCREEN
  if(noticeMeds_&&doses_&&drawDoses(v)){noticeDrawn_=true;return true;}
#endif
  if(!noticeDrawn_&&noticeMeds_&&doses_)medsScreen(v.lang,*v.clock,*doses_);
  else
#endif
  if(!noticeDrawn_)noticeScreen(notice_.get());
  noticeDrawn_=true;
  return true;
}

void MiniMode::loadNews() { news_=uspmini::readNews(LittleFS,FW_VERSION); }

bool MiniMode::closeNews() {
  if(!uspmini::saveNews(LittleFS,FW_VERSION,uspmini::News::None))return false;
  news_=uspmini::News::None;
  return true;
}

// Once after an update: show the new version and where to read what is new
// (MiniNews.h). It waits for a quiet moment as the update reminder does.
// Kept out of render() so that the text takes stack room only here.
__attribute__((noinline)) void MiniMode::tellNews(const View& v) {
  if(news_!=uspmini::News::All||!reminderQuiet(v)||notice_||noticesWait())return;
  const uint32_t ip=netIPv4();
  if(!ip)return;
  char text[kNoticeSize];
  uspmini::newsText(v.lang,FW_VERSION,ip,text,sizeof(text));
  noticeNews_=showNotice(text,uspmini::kNewsSec);   // no memory: tried again
}

// From time to time show on the whole screen that a newer firmware is
// available (MiniUpdateReminder.h). Only when nothing more important is
// on the screen (reminderQuiet()) and no other message is shown. The
// panel's address is in the text, so the owner knows where to open the
// web page. Kept out of render() so that the text buffer takes stack room
// only during this call.
__attribute__((noinline)) void MiniMode::remindUpdate(const View& v) {
  const uint32_t ip=netIPv4();
  const char* version=miniClient.updateVersion();
  const bool quiet=reminderQuiet(v)&&!notice_&&!noticesWait()&&ip;
  const uint32_t now=millis();
  if(!updateReminder_.due(now,version[0]!=0,miniClient.updateRevision(),quiet))return;
  char text[kNoticeSize];
  uspmini::updateReminderText(v.lang,version,ip,text,sizeof(text));
  if(!startNotice(text,uspmini::kUpdateReminderSec)){updateReminder_.failed(now);return;}
  noticeUpdate_=true;
  updateReminder_.shown(now);
}

#if USP_MINI_EVENTS
bool MiniMode::setHomeEvents(const String& list) {
  std::unique_ptr<HomeEvents> next(new(std::nothrow) HomeEvents{list,millis()});
  if(!next||next->list.length()!=list.length())return false;   // the last list stays
  homeEvents_=std::move(next);
  if(lastPage_==Page::Sports)drawn_=false;   // draw the new events
  return true;
}

void MiniMode::dropHomeEvents() {
  homeEvents_.reset();
  if(lastPage_==Page::Sports)drawn_=false;
}

// A list of a home server that was not renewed for a day is dropped, and
// one is dropped at once when two alert checks in a row were short of
// memory, like the files of the sports screen: alerts come first.
void MiniMode::expireHomeEvents() {
  if(!homeEvents_)return;
  const bool starved=miniClient.alertsEnabled()&&miniClient.alertStarvedAgain();
  if(starved||uint32_t(millis()-homeEvents_->at)>=uspmini::kHomeEventsMs)dropHomeEvents();
}

// Keep the reminder that is the one to show so far.
static void keepReminder(uspmini::Reminder& best,time_t start,bool wholeDay,const char* text) {
  best.start=start;
  best.wholeDay=wholeDay;
  strlcpy(best.text,text,sizeof(best.text));
}

// Everything that may have a reminder: both lists of events, and with the
// owner's choice the race, the qualifying and the sprint of the calendar
// and the football matches the panel has.
void MiniMode::offerReminders(const View& v,uspmini::ReminderSearch& search,uspmini::Reminder& best) {
  using namespace uspmini;
  const char* const lists[]={v.clock->miniEvents.c_str(),homeEvents()};
  for(const char* at:lists) {
    PanelEvent event;
    while(nextEventLine(at,event)) {
      const time_t start=search.offerEvent(event);
      if(start)keepReminder(best,start,event.minute<0,event.text);
    }
  }
#if USP_MINI_SPORTS
  static_assert(kReminderSameMoment==2*kEventLines+1+kMatchRows,
                "room for all reminders of one moment");
  const int before=v.clock->miniSportsRemind;
  if(!before)return;
  char text[sizeof(best.text)];
  const SportsSchedule* races=miniClient.sports();
  const SportsWeekend* weekend=races?sportsShownWeekend(*races,time(nullptr)):nullptr;
  for(int i=0;weekend&&i<weekend->count;i++) {
    if(weekend->kind[i]<=uint8_t(SportsSession::Practice3))continue;
    char session[40];
    copyFlashLabel(session,sportsSessionName(v.lang,weekend->kind[i]));
    USP_SNPRINTF(text,sizeof(text),"%s, %s",weekend->name,session);
    if(search.offer(weekend->start[i],before,text))keepReminder(best,weekend->start[i],false,text);
  }
  const FootballBoard* board=miniClient.football();
  for(int i=0;board&&i<board->count;i++) {
    USP_SNPRINTF(text,sizeof(text),"%s - %s",board->matches[i].home,board->matches[i].away);
    const time_t start=board->matches[i].start;
    if(search.offer(start,before,text))keepReminder(best,start,false,text);
  }
#endif
}

// Every ten seconds: show the reminder that is due as a message on the
// whole screen. It waits while an alert, the test alert or another message
// is on. Kept out of render() so its texts take stack room only here.
__attribute__((noinline)) void MiniMode::remindEvents(const View& v) {
  if(!v.valid||v.alarm||v.test||notice_)return;
  if(uint32_t(millis()-remindersAt_)<10000)return;
  remindersAt_=millis();
  uspmini::ReminderSearch search(lastReminder_,time(nullptr));
  uspmini::Reminder best;
  offerReminders(v,search,best);
  if(!search.found())return;
  char text[kNoticeSize];
  struct tm local;
  localtime_r(&best.start,&local);
  char when[40];
  weekDayAndDate(v.lang,local,!best.wholeDay,when);
  USP_SNPRINTF(text,sizeof(text),"%s\n%s",when,best.text);   // the date on its own line
  if(showNotice(text,uspmini::kReminderShownSec))search.shown();
}
#endif

#if USP_MINI_MEDS
const uspmini::DoseNotes* MiniMode::doseNotes(const ClockSettings& clock) {
  if(!clock.miniMeds.length()){doses_.reset();return nullptr;}
  if(dosesList_!=clock.miniMedsList)doses_.reset();   // another list
  if(doses_||!clockSynced())return doses_.get();
  dosesList_=clock.miniMedsList;
  doses_.reset(new(std::nothrow) uspmini::DoseNotes);
  if(doses_)uspmini::loadAnswers(LittleFS,clock.miniMeds.c_str(),time(nullptr),*doses_);
  return doses_.get();
}

// An answer came: the reminder on the screen and the list lose that dose.
void MiniMode::dosesChanged(const ClockSettings& clock) {
  if(lastPage_==Page::Sports)drawn_=false;
  if(!notice_||!noticeMeds_)return;
  uspmini::DoseCheck check;
  if(doses_)uspmini::checkDoses(clock.miniMeds.c_str(),*doses_,time(nullptr),dosesShownAt_,check);
  if(check.due)noticeDrawn_=false;
  else noticeMs_=0;   // nothing is left to remind of: the message ends
}

int MiniMode::answerDose(const ClockSettings& clock,uint32_t plan,const String& name,
                         uspmini::DoseState state) {
  using namespace uspmini;
  if(!doseNotes(clock))return clock.miniMeds.length()?503:404;
  const uint32_t now=uint32_t(time(nullptr));
  DoseWalk walk(clock.miniMeds.c_str(),*doses_,now);
  Dose dose;
  do {
    if(!walk.next(dose))return 404;
  } while(dose.plan!=plan||!walk.medicine().named(name.c_str(),name.length()));
  if(state==DoseState::Later) {
    if(dose.state!=DoseState::Due&&dose.state!=DoseState::Later)return 409;
    doses_->later(dose,now);
  } else if(dose.state!=state) {   // the same answer again changes nothing
    char text[2*kMedTextBytes+2];
    const Medicine& medicine=walk.medicine();
    memcpy(text,medicine.text,medicine.textBytes);
    text[medicine.textBytes]=0;
    if(!saveAnswer(LittleFS,state,plan,now,text))return 503;
    doses_->answer(plan,dose.med,state);
  }
#if USP_SQUARE_SCREEN
  doseTouch_.answered(plan,dose.med,state);
#endif
  dosesChanged(clock);
  return 200;
}

bool MiniMode::clearDoses() {
  doses_.reset();
#if USP_SQUARE_SCREEN
  forgetDoses();
#endif
  return uspmini::deleteMedFiles(LittleFS);
}

// Every ten seconds: remind of the medicines that are due, and again every
// ten minutes until the owner answers. A dose nobody answered for hours is
// noted in the file as such. Like the events it waits for the end of an
// alert and of another message. Kept out of render(): see remindEvents().
__attribute__((noinline)) void MiniMode::remindMeds(const View& v) {
  using namespace uspmini;
  if(!v.valid||v.alarm||v.test||notice_)return;
  if(uint32_t(millis()-dosesAt_)<10000)return;
  dosesAt_=millis();
  if(!doseNotes(*v.clock))return;
  const uint32_t now=uint32_t(time(nullptr));
  DoseCheck check;
  checkDoses(v.clock->miniMeds.c_str(),*doses_,now,dosesShownAt_,check);
  // The file is written only when that surely ends before the next alert
  // check. After a failed write the same dose is found again.
  if(check.missed.at&&miniClient.lanStepFits(kMedWriteMs)&&
     saveAnswer(LittleFS,DoseState::Missed,check.missed.plan,now,check.text))
    doses_->answer(check.missed.plan,check.missed.med,DoseState::Missed);
  if(!check.due||(!check.fresh&&now-dosesShownAt_<uint32_t(kMedRepeatSec)))return;
  if(!showNotice("",kMedShownSec))return;
  noticeMeds_=true;
  dosesShownAt_=now;
#if USP_SQUARE_SCREEN
  doseTouch_.forgetOpen();
  dosesDrawn_=false;
#endif
}
#endif

#if USP_FRAME_CANVAS
#include "MiniRoundView.h"
#if USP_SQUARE_SCREEN
#include "MiniGlassMenuView.h"
#if USP_MINI_MEDS
#include "MiniDoseTouchView.h"
#endif
#endif
#endif

void MiniMode::render(const Settings& settings,Language lang) {
  View v=read(settings,lang);
#if USP_SQUARE_SCREEN
  if(serviceMenu(v))v=read(settings,lang);
  // Only now: serviceMenu() has told the timer what is new.
  v.quiet=quietLine_.rests()&&quietAlert(v);
#endif
#if USP_STRIP_SCREEN
  updateBeside(v,duration_.seconds(),needsRepaint(v));
#endif
#if USP_MINI_EVENTS
  expireHomeEvents();
  remindEvents(v);
#endif
#if USP_MINI_MEDS
#if USP_SQUARE_SCREEN
  saveTouchedDose(*v.clock);
#endif
  remindMeds(v);
#endif
#if USP_MINI_MQTT_WIDGETS
  nextNotice(v);
#endif
  tellNews(v);
  remindUpdate(v);
  if(drawNotice(v)){remember(v);drawn_=false;return;}
#if USP_FRAME_CANVAS
  if(drawRound(v)){remember(v);return;}
#endif
  const bool repaint=needsRepaint(v);
  if(repaint)drawFull(v);
  if(v.page==Page::Time)drawTimeParts(v,repaint);
  else if(v.page==Page::Power)drawPowerParts(v,repaint);
  else if(uspmini::weatherPage(v.page))drawWeatherMotion(v,repaint);
#if USP_MINI_POWER
  else if(v.page==Page::Svitlobot){
    // Also when the mains state or its length in minutes changed.
    const uint32_t mains=svitlobotKey();
    if(repaint||miniClient.statusRevision()!=lastStatusRevision_||
       v.shellyRevision!=lastShellyRevision_||v.shelly!=lastShelly_||
       v.second/60!=lastSecond_/60||v.dots!=lastDots_||mains!=lastMainsKey_)
      drawSvitlobot(v.lang,v.bg,v.valid);
    lastMainsKey_=mains;
  }
#endif
#if USP_MINI_ALERT_MAP
  // The map has no seconds: its clock stands beside the title.
  else if(v.page==Page::AlertMap)
    drawMapParts(v.lang,*v.clock,v.oblast,v.now,v.second,repaint||v.second/60!=lastSecond_/60,
                 repaint||v.currencyRevision!=lastCurrencyRevision_,v.bg);
#endif
  // The weather pages have no clock (owner's choice): the top row of the
  // main one shows sunrise and sunset instead. The owner's screens have a
  // clock only when the owner puts one there.
  else if(!uspmini::weatherPage(v.page)&&!uspmini::ownPage(v.page)&&(repaint||v.second!=lastSecond_))
    clockFace(v.page,v.now,v.valid,v.bg,repaint,lastSecond_,timeFormat(*v.clock));
#if USP_MINI_AIDA64
  if(v.page==Page::Aida64)drawAidaValues(v.lang,v.pc->limits,v.pc->largeTemperature,v.bg,repaint);
#endif
  if(v.page==Page::Voltage&&(repaint||v.shelly!=lastShelly_||v.shellyRevision!=lastShellyRevision_))
    drawVoltage(v.lang,*v.clock,v.shelly,v.bg);
  // The age of the last reading grows between readings: every 10 seconds.
  if(USP_MINI_HOME_DIAG&&v.page==Page::Voltage&&(repaint||v.shelly!=lastShelly_||
     v.shellyRevision!=lastShellyRevision_||v.second/10!=lastSecond_/10))
    voltageAge(v.lang,v.bg);
#if USP_MINI_CURRENCY
  if(v.page==Page::Currency&&(repaint||v.currencyRevision!=lastCurrencyRevision_))
    drawCurrency(v.lang,*v.clock,v.second,v.bg);
#endif
#if USP_MINI_CRYPTO
  if(v.page==Page::Crypto&&(repaint||v.currencyRevision!=lastCurrencyRevision_))
    drawCrypto(v.lang,v.clock->miniCoinList,v.second,v.bg);
#endif
  if(v.page==Page::Fuel&&(repaint||v.currencyRevision!=lastCurrencyRevision_))
    drawFuel(v.lang,*v.clock,v.bg);
  if(v.page==Page::World&&(repaint||v.second/60!=lastSecond_/60))
    drawWorldTimes(*v.clock,v.now,v.valid);
  // The countdown changes once a minute; a new calendar redraws at once.
  if(v.page==Page::Sports&&(repaint||v.currencyRevision!=lastCurrencyRevision_||
                            v.second/60!=lastSecond_/60))
    drawSports(v.lang,*v.clock,v.sports,v.valid,v.bg);
  // The values change all the time: every 10 seconds by the panel's own
  // counter, so they move on also while the clock is not set.
  const uint32_t tick=millis()/10000;
  if(v.page==Page::Diag&&(repaint||tick!=lastDiagTick_))drawDiagValues(v.lang,*v.clock,v.bg);
  lastDiagTick_=tick;
#if USP_MINI_TIMER
  if(v.page==Page::Timer&&(repaint||v.timer.left!=lastTimerLeft_))drawTimerParts(v.timer,v.bg);
#endif
#if USP_MINI_WIDGETS
  if(v.page==Page::Widgets&&!repaint&&v.currencyRevision!=lastCurrencyRevision_) {
    drawWidgets(v.lang,v.bg);
    if(v.frame)drawAlertFrame(v.frame);   // the title strip covers its top edge
  }
#endif
#if USP_MINI_OWN_SCREENS
  if(uspmini::ownPage(v.page)&&!repaint&&v.currencyRevision!=lastCurrencyRevision_)
    drawOwnRows(v.lang,*v.clock,v.page,v.now,v.valid,v.bg);
#endif
  drawCommonParts(v,repaint);
  remember(v);
}
