#include "Gfx.h"
#include "Platform.h"
#include "SunTimes.h"
#include "BacklightPlan.h"
#include "MiniSetup.h"
#include "MiniSetupReason.h"
#include "MiniDisplayInit.h"
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash
#include <new>
#include <Arduino_GFX_Library.h>
#include <SPI.h>
#if defined(ARDUINO_ARCH_ESP8266)
#include <sigma_delta.h>   // ESP8266 core: the hardware sigma-delta generator
#endif

// The SmallTV's ST7789 has its CS line tied to GND and only latches SPI in
// **mode 3**. Arduino_GFX's stock Arduino_ST7789 forces SPI_MODE2 on the ESP8266
// (wrong clock edge for this panel), so the controller never initializes and the
// screen stays black even with the backlight on. Subclass begin() to force mode 3
// — matching the known-good GeekMagic community firmwares.

// Runtime panel colour order, read by the setRotation override below. The board
// header's TFT_BGR is the factory default for that variant; the Display tab can
// override it, because units of the same model do turn up with red and blue
// swapped in the controller.
static bool g_bgr = (TFT_BGR != 0);

#if defined(TFT_QSPI_CS)
#if defined(USP_PANEL_CO5300)
#include "PanelCo5300.h"
using MiniPanel = PanelCo5300;
#else
#include "PanelAxs15231b.h"
using MiniPanel = PanelAxs15231b;
#endif
class MiniDisplayBus final : public Arduino_ESP32QSPI {
 public:
  using Arduino_ESP32QSPI::Arduino_ESP32QSPI;
};
#else
// Final concrete type: destruction never crosses a nonvirtual base.
class MiniDisplayBus final : public Arduino_HWSPI {
 public:
  using Arduino_HWSPI::Arduino_HWSPI;
};
class Arduino_ST7789_SmallTV final : public Arduino_ST7789 {
 public:
  using Arduino_ST7789::Arduino_ST7789;   // inherit constructors
  bool begin(int32_t speed = GFX_NOT_DEFINED) override {
    _override_datamode = SPI_MODE3;
    return Arduino_TFT::begin(speed);
  }

  // Arduino_ST7789 hardcodes the MADCTL RGB order, so re-issue MADCTL with the
  // BGR bit (0x08) tracking g_bgr on every rotation change. The MX/MY/MV values
  // below are the base class's own mapping (ST7789_MADCTL_RGB is 0x00), so with
  // g_bgr false this writes exactly what the library would have written. Only
  // rotations 0-3 are used by the SmallTV (setRotation(r & 3)).
  void setRotation(uint8_t r) override {
    Arduino_TFT::setRotation(r);           // updates _rotation + width/height
    uint8_t madctl;
    switch (_rotation) {
      case 1:  madctl = ST7789_MADCTL_MX | ST7789_MADCTL_MV; break;
      case 2:  madctl = ST7789_MADCTL_MX | ST7789_MADCTL_MY; break;
      case 3:  madctl = ST7789_MADCTL_MY | ST7789_MADCTL_MV; break;
      default: madctl = 0; break;          // case 0
    }
    if (g_bgr) madctl |= 0x08;              // BGR
    _bus->beginWrite();
    _bus->writeC8D8(ST7789_MADCTL, madctl);
    _bus->endWrite();
  }
};
#if defined(USP_PANEL_GC9B72)
#include "PanelGc9b72.h"
using MiniPanel = PanelGc9b72;
#else
using MiniPanel = Arduino_ST7789_SmallTV;
#endif
#endif  // TFT_QSPI_CS

// ---- colour correction ----------------------------------------------------
// Per-channel gain in percent, 100 = untouched. Kept as plain bytes so the
// all-default case is a single comparison on the hot drawing path.
static uint8_t g_rGain = 100, g_gGain = 100, g_bGain = 100;

uint16_t gfxTint(uint16_t c) {
  if (g_rGain == 100 && g_gGain == 100 && g_bGain == 100) return c;
  uint32_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
  r = r * g_rGain / 100; if (r > 31) r = 31;
  g = g * g_gGain / 100; if (g > 63) g = 63;
  b = b * g_bGain / 100; if (b > 31) b = 31;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

static Arduino_DataBus* bus = nullptr;
static Arduino_GFX*     gfx = nullptr;

Arduino_GFX* gfxDev() { return gfx; }

void gfxWindowBegin(int x, int y, int w, int h) {
  if (!gfx) return;
  auto* t = static_cast<MiniPanel*>(gfx);
  t->startWrite();
  t->writeAddrWindow(x, y, w, h);
}
void gfxWindowRow(uint16_t* colours, int w) {
  if (gfx) static_cast<MiniPanel*>(gfx)->writePixels(colours, w);
}
void gfxWindowEnd() {
  if (gfx) static_cast<MiniPanel*>(gfx)->endWrite();
}

#if USP_SMALL_PICTURE
const uint16_t* gfxSmall() { return gfx ? static_cast<MiniPanel*>(gfx)->small() : nullptr; }
bool gfxSmallChanged() { return gfx && static_cast<MiniPanel*>(gfx)->takeChanged(); }
#endif
#if USP_STRIP_SCREEN
void gfxGlassPicture(const uint16_t* picture) {
  if (gfx) static_cast<MiniPanel*>(gfx)->showPicture(picture);
}
#elif USP_SQUARE_SCREEN
void gfxGlassBegin(int x, int y, int w, int h) {
  if (gfx) static_cast<MiniPanel*>(gfx)->glassBegin(x, y, w, h);
}
void gfxGlassRow(uint16_t* colours, int w) {
  if (gfx) static_cast<MiniPanel*>(gfx)->glassRow(colours, w);
}
void gfxGlassEnd() {
  if (gfx) static_cast<MiniPanel*>(gfx)->glassEnd();
}
#endif

// ---------------------------------------------------------------------------
// Backlight. The ESP32 family keeps analogWrite. The ESP8266 drives the pin
// with the hardware sigma-delta generator instead of the core's software PWM:
// that PWM runs from a timer interrupt, which Wi-Fi can delay, and a late edge
// shows as a flash at low levels. The generator needs no interrupt. The pin is
// never written while it is attached to the generator (BacklightPlan.h says
// why the two ends are a fixed level and not duty 0 or 255).
#if defined(USP_PANEL_CO5300)
// The AMOLED has no backlight: its controller takes the level.
static void backlightBegin() {}
static void backlightSet(uint8_t steps, bool) {
  if (gfx) static_cast<MiniPanel*>(gfx)->setLight(steps);
}
#elif defined(ARDUINO_ARCH_ESP32)
// The ESP32 PWM (LEDC) runs in hardware, so analogWrite has no such flashes.
static void backlightBegin() {}
static void backlightSet(uint8_t steps, bool inverted) {
  analogWrite(TFT_BL, inverted ? 255 - steps : steps);
}
#else
static smalltv::BacklightPlan s_plan;
static bool s_planValid = false;

static void backlightBegin() {
  sigmaDeltaEnable();
  sigmaDeltaSetPrescaler(smalltv::BL_SD_PRESCALER);
  s_planValid = false;   // the first level is always applied
}
static void backlightSet(uint8_t steps, bool inverted) {
  const smalltv::BacklightPlan plan = smalltv::backlightPlan(steps, inverted);
  if (s_planValid && smalltv::backlightPlanSame(plan, s_plan)) return;
  if (plan.sigmaDelta) {
    sigmaDeltaWrite(0, plan.duty);   // the duty first, so the pin never carries the old one
    if (!sigmaDeltaIsPinAttached(TFT_BL)) sigmaDeltaAttachPin(TFT_BL);
  } else {
    sigmaDeltaDetachPin(TFT_BL);
    digitalWrite(TFT_BL, plan.level ? HIGH : LOW);
  }
  s_plan = plan;
  s_planValid = true;
}
#endif

// ---------------------------------------------------------------------------
void gfxBegin(const Settings& s) {
#ifdef TFT_PWR_PIN
  // Boards with a switched panel power rail (NM-TV-154): energize the display
  // before anything else or the panel never comes up.
  pinMode(TFT_PWR_PIN, OUTPUT);
  digitalWrite(TFT_PWR_PIN, TFT_PWR_ON);
#endif
  // Backlight FIRST: do it before the panel/SPI init so the screen lights up even
  // if panel init has trouble. A dark backlight then means the sketch didn't get
  // this far (early crash / bad flash) — a useful boot indicator.
#ifdef TFT_BL
  pinMode(TFT_BL, OUTPUT);
#endif
  backlightBegin();
  gfxSetBrightness(s.brightness, s.backlightInverted);

  MiniDisplayBus* miniBus=nullptr;
  MiniPanel* miniPanel=nullptr;
  if(!uspmini::initDisplayOwner(miniBus,miniPanel,
      // ESP32: SPI on the board's own pins (TFT_SCLK, TFT_MOSI); no MISO.
      // ESP8266: the fixed hardware SPI pins.
      [](){
#if defined(TFT_QSPI_CS)
        return new(std::nothrow) MiniDisplayBus(TFT_QSPI_CS,TFT_QSPI_SCLK,TFT_QSPI_D0,
                                                TFT_QSPI_D1,TFT_QSPI_D2,TFT_QSPI_D3);
#elif defined(ARDUINO_ARCH_ESP32)
        return new(std::nothrow) MiniDisplayBus(TFT_DC,TFT_CS,TFT_SCLK,TFT_MOSI,GFX_NOT_DEFINED,&SPI);
#else
        return new(std::nothrow) MiniDisplayBus(TFT_DC,TFT_CS);
#endif
      },
      [](MiniDisplayBus* b){
#if defined(USP_PANEL_GC9B72) || defined(TFT_QSPI_CS)
        return new(std::nothrow) MiniPanel(b,g_bgr);
#else
        return new(std::nothrow) MiniPanel(
            b,TFT_RST,0,true,TFT_WIDTH,TFT_HEIGHT,
            TFT_COL_OFFSET1,TFT_ROW_OFFSET1,TFT_COL_OFFSET2,TFT_ROW_OFFSET2);
#endif
      })) {
    // The screen is optional for software recovery, not for normal UI.
    gfxSetBrightness(0,s.backlightInverted);
    return;
  }
  bus=miniBus;
  gfx=miniPanel;
  // Colour order/inversion/gain before the first pixel, so the panel comes up
  // already corrected instead of flashing an uncorrected boot screen. This also
  // writes MADCTL for the configured rotation.
  gfxApplyColors(s);
  // Nothing in this UI ever wants wrapped text: overflowing labels used to
  // wrap around to x=0 on the next line (stray characters at the left edge).
  gfx->setTextWrap(false);
  gfx->fillScreen(C_BLACK);
#if defined(TFT_QSPI_CS)
  gfxShow();   // the memory of the glass starts with random points
  gfxSetBrightness(s.brightness, s.backlightInverted);
#endif
}

void gfxSetBrightnessSteps(uint8_t steps, bool inverted) {
  backlightSet(steps, inverted);
}

void gfxSetBrightness(uint8_t pct, bool inverted) {
  gfxSetBrightnessSteps(brightnessSteps(pct), inverted);
}

void gfxApplyColors(const Settings& s) {
  g_rGain = s.display.rGain;
  g_gGain = s.display.gGain;
  g_bGain = s.display.bGain;
  g_bgr = (s.display.colorOrder == COLOR_ORDER_BGR) ? true
        : (s.display.colorOrder == COLOR_ORDER_RGB) ? false
                                                    : (TFT_BGR != 0);
  if (!gfx) return;
  gfx->setRotation(s.rotation & 3);   // re-issues MADCTL with the new order
  gfx->invertDisplay(s.display.invert);
}

// ---- text helpers (built-in 6x8 font, integer scaled) ---------------------
int gfxTextW(const char* s, uint8_t size) { return (int)strlen(s) * GFX_FONT_W * size; }

void gfxDrawCentered(const char* s, int y, uint8_t size, uint16_t color) {
  if (!gfx) return;
  int x = (TFT_WIDTH - gfxTextW(s, size)) / 2;
  if (x < 0) x = 0;
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->setCursor(x, y);
  gfx->print(s);
}

// Largest size (<= maxSize) whose rendered width fits within maxW.
uint8_t gfxFitSize(const char* s, int maxW, uint8_t maxSize) {
  for (uint8_t sz = maxSize; sz > 1; sz--) {
    if (gfxTextW(s, sz) <= maxW) return sz;
  }
  return 1;
}

// ---------------------------------------------------------------------------
void gfxBoot(const char* line1, const char* line2) {
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  gfxDrawCentered(line1, 95, 3, C_WHITE);
  if (line2 && line2[0]) gfxDrawCentered(line2, 130, 2, C_GRAY);
  gfxShow();
}

void gfxQrScreen(const char* title,const char* ssid,const uint32_t* rows,
                 const char* caption,const char* url,uint16_t captionColor) {
  using namespace uspmini;
  constexpr int x=(240-kSetupQrPixels)/2,y=43;
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  gfxDrawCentered(title,5,2,C_YELLOW);
  gfxDrawCentered(ssid,24,2,C_WHITE);
  // Raw black/white, four-module quiet zone and integer module size.
  gfx->fillRect(x,y,kSetupQrPixels,kSetupQrPixels,C_WHITE);
  for(int row=0;row<kSetupQrSize;++row){
    const uint32_t bits=qrRow(rows,row);
    for(int col=0;col<kSetupQrSize;){
      if(!(bits&(1u<<(kSetupQrSize-1-col)))){++col;continue;}
      const int first=col;
      do{++col;}while(col<kSetupQrSize&&(bits&(1u<<(kSetupQrSize-1-col))));
      gfx->fillRect(x+(kSetupQrQuiet+first)*kSetupQrScale,
                    y+(kSetupQrQuiet+row)*kSetupQrScale,
                    (col-first)*kSetupQrScale,kSetupQrScale,C_BLACK);
    }
  }
  gfxDrawCentered(caption,196,1,captionColor);
  gfxDrawCentered(url,216,gfxFitSize(url,232,2),C_GREEN);
  gfxShow();
}
// The setup hotspot screen. With the default open hotspot it is the QR form:
// the line under the code shows the last join failure in red (or "Scan to
// join Wi-Fi" when there is none) and the build line sits just below it.
// Otherwise the name and password are written out, and the build line goes
// to the bottom edge.
void gfxApInfo(const char* ssid, const char* pass, const char* ip,
               const char* why, const char* build) {
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  if(uspmini::setupQrMatches(ssid,pass)){
    char url[24];USP_SNPRINTF(url,sizeof(url),"http://%s",ip?ip:"-");
    // Only the reason and its code when the whole text is too wide.
    const char* reason=uspmini::setupReasonLine(why);
    const bool failed=reason[0]!=0;
    gfxQrScreen("WI-FI SETUP",ssid,uspmini::kSetupQrRows,
                failed?reason:"Scan to join Wi-Fi",url,failed?C_RED:C_GRAY);
    if (build && build[0]) gfxDrawCentered(build, 206, 1, C_GRAY);
    gfxShow();
    return;
  }
  gfxDrawCentered("SETUP MODE", 18, 3, C_YELLOW);
  if (why && why[0]) gfxDrawCentered(why, 44, gfxFitSize(why, 232, 2), C_RED);
  gfxDrawCentered("Join WiFi:", 64, 2, C_GRAY);
  gfxDrawCentered(ssid, 88, gfxFitSize(ssid, 232, 3), C_WHITE);
  if (pass && pass[0]) {
    gfxDrawCentered("Password:", 124, 2, C_GRAY);
    gfxDrawCentered(pass, 146, gfxFitSize(pass, 232, 2), C_WHITE);
  } else {
    gfxDrawCentered("(open network)", 124, 2, C_GRAY);
  }
  gfxDrawCentered("Then open:", 182, 2, C_GRAY);
  String url = String("http://") + ip;
  gfxDrawCentered(url.c_str(), 206, gfxFitSize(url.c_str(), 232, 2), C_GREEN);
  if (build && build[0]) gfxDrawCentered(build, 230, 1, C_GRAY);
  gfxShow();
}

void gfxStaInfo(const char* ssid, const char* ip, const char* host) {
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  gfxDrawCentered("CONNECTED", 18, 3, C_GREEN);
  gfxDrawCentered("Network:", 62, 2, C_GRAY);
  gfxDrawCentered(ssid && ssid[0] ? ssid : "-", 84, gfxFitSize(ssid, 232, 3), C_WHITE);
  gfxDrawCentered("Open in browser:", 126, 2, C_GRAY);
  // IP shown big (always fits at size 2); mDNS name below as a friendlier option.
  gfxDrawCentered(ip && ip[0] ? ip : "-", 150, gfxFitSize(ip, 232, 3), C_GREEN);
  if (host && host[0]) {
    String url = String("http://") + host + ".local";
    gfxDrawCentered(url.c_str(), 188, gfxFitSize(url.c_str(), 232, 2), C_GRAY);
  }
  gfxShow();
}

void gfxMessage(const char* title, const char* msg, uint16_t titleColor) {
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  gfxDrawCentered(title, 90, 3, titleColor);
  if (msg && msg[0]) gfxDrawCentered(msg, 130, 2, C_GRAY);
  gfxShow();
}

// Persistent crash screen shown in safe mode (after an exception reset). Holds the
// crash PC + fault address still so they can be read, and the IP for OTA recovery.
void gfxCrash(const char* epc, const char* addr, const char* ip) {
  if (!gfx) return;
  gfx->fillScreen(C_BLACK);
  gfxDrawCentered("CRASH", 12, 4, C_RED);
  gfxDrawCentered("epc", 60, 2, C_GRAY);
  gfxDrawCentered(epc && epc[0] ? epc : "-", 80, 3, C_WHITE);
  gfxDrawCentered("addr", 124, 2, C_GRAY);
  gfxDrawCentered(addr && addr[0] ? addr : "-", 146, 2, C_WHITE);
  gfxDrawCentered("Restart in 3 min", 182, 2, C_GRAY);
  gfxDrawCentered(ip && ip[0] ? ip : "-", 204, 2, C_GREEN);
  gfxShow();
}
