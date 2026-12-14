#pragma once
#include "Settings.h"
#include "MiniClient.h"
#include "MiniCities.h"
#include "MiniRotation.h"
#include "MiniClockDisplay.h"
#include "MiniAlertRecap.h"

/**
 * The panel screens: clock, weather, power schedule and the alert screen.
 *
 * service() is called from the main loop. It downloads data when due
 * (MiniClient) and redraws only the parts of the screen that changed.
 */
class MiniMode {
 public:
  /** Fetch data when due and update the screen. */
  void service(const Settings&);
  void requestScreen(uspmini::ScreenAction action) { screenAction_=action; }
  /** Settings changed: redraw the whole screen on the next service(). */
  void invalidate(const Settings&) { drawn_=false; }
  bool alertAttention() const;
  uspmini::Page page() const { return lastPage_; }
  uint32_t durationSeconds() const { return duration_.seconds(); }
  /** Alerts seen today and their total length in seconds (status page). */
  uint8_t alertsToday() const { return alertDay_.count(lastAlertDate_); }
  uint32_t alertSecondsToday() const { return alertDay_.seconds(lastAlertDate_); }
  struct View;   // what one screen update shows (defined in MiniMode.cpp)
 private:
  // One screen update, in steps: read the state, decide if everything has
  // to be drawn again, draw what changed, keep the values for next time.
  void render(const Settings&,uspmini::Language);
  View read(const Settings&,uspmini::Language);
  void noteAlertEnd(View&);
  bool needsRepaint(const View&) const;
  void drawFull(const View&);
  void drawTimeParts(const View&,bool repaint);
  void drawPowerParts(const View&,bool repaint);
  void drawCommonParts(const View&,bool repaint);
  void remember(const View&);
  uspmini::Rotation rotation_;
  uspmini::ScreenAction screenAction_=uspmini::ScreenAction::None;
  uspmini::AlertDuration duration_;
  uint32_t lastDuration_=UINT32_MAX;
  uint32_t lastPanelIP_=0;
  uint32_t lastUpdateRevision_=0;   // miniClient.updateRevision() last drawn
  uint8_t lastTimeFormat_=255,lastDateFormat_=255;
  uint32_t lastClockLook_=0;    // uspmini::clockLookKey() last drawn
  uint32_t lastCurrencyRevision_=0;   // miniClient.currencyRevision() last drawn
  uint8_t lastCurrencySource_=255,lastCurrencyList_=0;
  uint32_t lastCoinList_=0;
  bool lastSecondClock_=false;  // a second clock was set at the last repaint
  bool lastShowDuration_=false;
  bool lastAlertFrame_=false;
  bool drawn_=false;
  uspmini::Language lastLang_=uspmini::Language::En;
  uint8_t lastCity_=255;
  int lastDate_=-2;
  int lastSecond_=-2;
  uspmini::Page lastPage_=uspmini::Page::Time;
  uspmini::Alert lastAlert_=uspmini::Alert::Unknown;
  uint8_t lastThreats_=0;
  uint16_t lastBg_=0,lastFrame_=0;   // alert colours: a missile's first minute ends
  uint16_t lastRegion_=0;
  uspmini::RegionalDisplay lastRegional_=uspmini::RegionalDisplay::Unknown;
  bool lastWeather_=false;
  uint32_t lastRevision_=0,lastPowerRevision_=0;
  int lastPowerMinute_=-1;
  uint8_t lastPowerLayout_=0;   // uspmini::PowerLayout last drawn
  int lastPowerCellH_=0;        // grid cell height last drawn: changes with
                                // "large cells" and tomorrow's band
  uspmini::PowerViewState lastPowerState_=uspmini::PowerViewState::Unknown;
  uint16_t lastDots_=0;         // status dots last drawn (MiniStatusDots.h)
  uint32_t lastShellyRevision_=0, lastStatusRevision_=0;
  uspmini::ShellyView lastShelly_=uspmini::ShellyView::Off;
  bool alertEnded_=false;       // a Kyiv alert ended since start-up
  uint32_t alertEndedAt_=0;     // millis() when it ended
  int lastAgoKey_=-1;           // footer "last alert" text last drawn
  uspmini::AlertDay alertDay_;  // alerts of today (count and length)
  int lastAlertDate_=-1;        // day number of the clock at the last update
  uint32_t endedSeconds_=0;     // length of the alert that ended last
  uint32_t lastMainsKey_=0;     // SvitloBot page: mains state and minutes drawn
  bool lastAllClear_=false;     // the "all clear" note was in the last footer
};
extern MiniMode g_miniMode;
