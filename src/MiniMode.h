#pragma once
#include "Settings.h"
#include "MiniClient.h"
#include "MiniCities.h"
#include "MiniNewYear.h"
#include "MiniRotation.h"
#include "MiniScreenEvents.h"
#include "MiniClockDisplay.h"
#include "MiniClockWeather.h"
#include "MiniAlertRecap.h"
#include "MiniCurfew.h"
#include "MiniUpdateReminder.h"
#include "MiniNews.h"
#include "MiniWidget.h"
#include "MiniTimer.h"
#include "MiniMeds.h"
#if USP_SQUARE_SCREEN
#include "AmoledInput.h"
#include "MiniAlertLight.h"
#include "MiniBattery.h"
#include "MiniGlassMenu.h"
#include "MiniDoseTouch.h"
#endif
#include "MiniMqttPacket.h"   // USP_MINI_MQTT_WIDGETS
#if USP_MINI_MQTT_WIDGETS
#include "MiniNoticeQueue.h"
#endif
#include <memory>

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
  /**
   * Requests from the web page (/api/screen, /api/notify). A real alert
   * always wins over them.
   */
  /** Show this screen now, when it is one of the screens in rotation. */
  void showPage(uspmini::Page page) { wantedPage_=page; pageWanted_=true; }
  /** Show the alert screen marked "TEST" for `seconds`. */
  void showTestAlert(uint8_t seconds);
  /** True while the test alert of the web page is on the screen. */
  bool testAlertOn() const { return testAlert_&&uint32_t(millis()-testAlertAt_)<testAlertMs_; }
#if USP_MINI_TIMER
  /** Start the timer of the web page, or stop it (MiniTimer.h). */
  void startTimer(const uspmini::TimerPlan& plan) {
    timer_.start(millis(),plan);
    lastTimerKey_=0;   // no timer has this key: its screen is drawn from the start
  }
  /** The timer now (status page). */
  uspmini::TimerView timer() { return timer_.view(millis()); }
#endif
  /** Show a short message on the whole screen for `seconds`. */
  bool showNotice(const char* text,uint8_t seconds);
  static constexpr size_t kNoticeSize=97;   // 32 letters of 3 bytes and the end
  /** Find out at start whether there is something new to tell (MiniNews.h). */
  void loadNews();
  /** True while the settings page has to show the card "What is new". */
  bool newsOpen() const { return news_!=uspmini::News::None; }
  /** The owner has read the card. False: that was not saved. */
  bool closeNews();
#if USP_MINI_EVENTS
  /** Events from a home server (/api/events, MiniEvents.h): the whole list,
   *  already checked. They are lost with a restart. False: no memory for
   *  them, the last list stays. */
  bool setHomeEvents(const String& list);
  void dropHomeEvents();
  const char* homeEvents() const { return homeEvents_?homeEvents_->list.c_str():""; }
#endif
#if USP_MINI_MEDS
  /**
   * The answers about the owner's medicines (MiniMeds.h), read from the
   * file at the first call. nullptr without a medicine, without the time or
   * without free memory.
   */
  const uspmini::DoseNotes* doseNotes(const ClockSettings&);
  /**
   * The owner's answer about one dose, from the settings page.
   *
   * @param plan,name which dose, see Dose in MiniMeds.h.
   * @param state Taken, Skipped, or Later: remind again in half an hour.
   * @return the HTTP status of the answer: 200, 404 (there is no such
   *         dose), 409 (it cannot be put off) or 503 (not saved).
   */
  int answerDose(const ClockSettings&,uint32_t plan,const String& name,uspmini::DoseState state);
  /** Delete the answers and their file. False: a part of it is left. */
  bool clearDoses();
#endif
#if USP_MINI_MQTT_WIDGETS
  /** Let a message wait for its turn on the screen (MiniNoticeQueue.h). */
  uspmini::NoticeError queueNotice(const uspmini::Notice&);
  const uspmini::NoticeQueue& notices() const { return notices_; }
#endif
#if USP_MINI_WIDGETS
  /**
   * Values from a home server (/api/widgets, later MQTT). Every source
   * gives its JSON text to widgets().put(); the "Home server" screen shows
   * the values while they are fresh.
   */
  uspmini::WidgetStore& widgets() { return widgets_; }
#endif
  /** Settings changed: reconfigure feeds and redraw on the next service(). */
  void invalidate(const Settings&) { drawn_=false; feedsPending_=true; }
  bool alertAttention() const;
#if USP_SQUARE_SCREEN
  /** The light of the AMOLED (MiniAlertLight.h, MiniRestTimer.h), in steps. Ask always, also
   *  without an alert: it has to see that an alert is over.
   *  @param bright the light of a new alert
   *  @param usual the light of this hour without an alert */
  uint8_t glassSteps(uint8_t bright,uint8_t usual);
#endif
#if USP_MINI_SAVING
  /** Whether the panel saves energy now, and why (MiniSaving.h). */
  const uspmini::PowerSaving& saving() const { return saving_; }
#endif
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
  void readPage(View&, const Settings&);
  void readTimer(View&);
  void noteAlertEnd(View&);
  void applyWebRequests(View&,uspmini::ScreenMask screens);
#if USP_MINI_SMART_ROTATION && USP_MINI_POWER
  void noteEvents(const ClockSettings&,uspmini::ScreenMask screens);
  void applyEvents(View&,uspmini::ScreenMask screens,bool busy);
#endif
  bool needsRepaint(const View&) const;
  void drawFull(const View&);
  void drawAlertParts(const View&);
  void drawTimeParts(const View&,bool repaint);
  void drawPowerParts(const View&,bool repaint);
  void drawWeatherMotion(const View&,bool repaint);
  void drawCommonParts(const View&,bool repaint);
  void remember(const View&);
  bool drawNotice(const View&);
#if USP_FRAME_CANVAS
  bool roundDue(const View&) const;
  bool drawRound(const View&);
#endif
#if USP_SQUARE_SCREEN
  // The curtain and the other windows (MiniGlassMenuView.h).
  bool serviceMenu(const View&);
  uspmini::MenuAction readMenu(const View&,uint8_t screens);
  bool doMenu(const View&,const uspmini::MenuAction&,const uspmini::Page* pages,uint8_t count);
  bool showMenu(const View&,const uspmini::Page* pages,uint8_t count);
#if USP_MINI_MEDS
  // The reminder of medicines with boxes to tick (MiniDoseTouchView.h).
  bool dosesOnGlass(const View&) const;
  void tapDoses(int x,int y);
  void forgetDoses();
  void saveTouchedDose(const ClockSettings&);
  void fillDoses(const View&);
  bool drawDoses(const View&);
  uspmini::DoseTouch doseTouch_;
  uint16_t dosesTouchList_=0;   // miniMedsList of the doses in doseTouch_
  bool dosesDrawn_=false;       // this reminder is on the glass
#endif
  void noteGlass(const View&,bool touched);
  bool lastQuiet_=false;        // the line "no alert" was drawn dim
  uspmini::AlertLight alertLight_;
  uspmini::RestTimer idle_{30UL*60*1000};       // the same screen without a touch
  uspmini::RestTimer quietLine_{5UL*60*1000};   // "no alert" without news
  uspmini::GlassMenu menu_;
  uint32_t lastMenuKey_=0;      // what the open window showed last
  uspmini::ScreenMask menuScreens_=0;   // screens in rotation at the last update
  uint8_t heldPage_=uspmini::kNoPin;   // the screen that stays, asked in the curtain
  uspmini::BatteryDay batteryDay_;
  uspmini::BatteryRun batteryRun_;
#endif
  bool startNotice(const char* text,uint8_t seconds);
  void remindUpdate(const View&);
  void tellNews(const View&);
#if USP_MINI_EVENTS
  void expireHomeEvents();
  void remindEvents(const View&);
  void offerReminders(const View&,uspmini::ReminderSearch&,uspmini::Reminder& best);
#endif
#if USP_MINI_MEDS
  void remindMeds(const View&);
  void dosesChanged(const ClockSettings&);
#endif
#if USP_MINI_SAVING
  void updateSaving(const ClockSettings&);
  uspmini::PowerSaving saving_;
#endif
  bool noticesWait() const;
#if USP_MINI_MQTT_WIDGETS
  void nextNotice(const View&);
#endif
  uspmini::Rotation rotation_;
  uspmini::SportsTurns sportsTurns_;   // which view the sports screen shows
  uspmini::ScreenAction screenAction_=uspmini::ScreenAction::None;
#if USP_MINI_SMART_ROTATION && USP_MINI_POWER
  uspmini::ScreenEvents events_;   // screens shown because something happened
#endif
  uspmini::AlertDuration duration_;
  uint32_t lastDuration_=UINT32_MAX;
  uint32_t lastPanelIP_=0;
  uint32_t lastUpdateRevision_=0;   // miniClient.updateRevision() last drawn
  uint8_t lastTimeFormat_=255,lastDateFormat_=255;
  uspmini::FlipMotion flip_;    // the flip cards of the clock screen turn
  uint32_t lastClockLook_=0;    // uspmini::clockLookKey() last drawn
  uint32_t lastCurrencyRevision_=0;   // miniClient.currencyRevision() last drawn
  uint8_t lastCurrencySource_=255,lastCurrencyList_=0;
  uint32_t lastCoinList_=0;
  bool lastSecondClock_=false;  // a second clock was set at the last repaint
  bool lastShowDuration_=false;
  bool lastAlertFrame_=false;
  bool drawn_=false;
  bool feedsPending_=true;
  uspmini::Language lastLang_=uspmini::Language::En;
  uint8_t lastCity_=255;
  uspmini::SportsView lastSports_=uspmini::SportsView::Calendar;
  uint8_t lastWeatherLines_=255;   // weather lines drawn last (ClockSettings::miniWeatherLines)
  int lastDate_=-2;
  int lastSecond_=-2;
  uspmini::Page lastPage_=uspmini::Page::Time;
  uspmini::Alert lastAlert_=uspmini::Alert::Unknown;
  uint8_t lastThreats_=0;
  uint32_t lastNearest_=0;       // nearest target in the last drawing, see View::nearest
  uint16_t lastBg_=0,lastFrame_=0;   // alert colours: a missile's first minute ends
  uint16_t lastRegion_=0;
  uint16_t lastOblast_=0;        // map screen: region last shown enlarged, 0: Ukraine
#if USP_MINI_ALERT_MAP
  uspmini::MapViewTurn mapTurn_;   // which view of the map is on
#endif
  uspmini::RegionalDisplay lastRegional_=uspmini::RegionalDisplay::Unknown;
  bool lastWeather_=false,lastWeather2_=false,lastCombined_=false;
#if USP_MINI_CLOCK_WEATHER
  uspmini::ClockWeather lastClockWeather_;   // weather last drawn in the clock screen's date line
#endif
  uint8_t lastWeatherLayout_=255;
  uint8_t lastWeatherStep_=0;   // step of the moving weather picture last drawn
  uint32_t lastRevision_=0,lastPowerRevision_=0;
  int lastPowerMinute_=-1;
  uint8_t lastPowerLayout_=0;   // uspmini::PowerLayout last drawn
  int lastPowerCellH_=0;        // grid cell height last drawn: changes with
                                // "large cells" and tomorrow's band
  uspmini::PowerViewState lastPowerState_=uspmini::PowerViewState::Unknown;
  uint16_t lastDots_=0;         // status dots last drawn (MiniStatusDots.h)
  int8_t lastComparePhase_=-1;  // bottom line of "Plan vs actual" (CompareLine)
  uint32_t lastShellyRevision_=0, lastStatusRevision_=0;
  uspmini::ShellyView lastShelly_=uspmini::ShellyView::Off;
  bool alertEnded_=false;       // a Kyiv alert ended since start-up
  uint32_t alertEndedAt_=0;     // millis() when it ended
  int lastAgoKey_=-1;           // footer "last alert" text last drawn
  uspmini::AlertDay alertDay_;  // alerts of today (count and length)
  int lastAlertDate_=-1;        // day number of the clock at the last update
  uint32_t endedSeconds_=0;     // length of the alert that ended last
  uspmini::Page wantedPage_=uspmini::Page::Time;   // screen asked by the web page
  bool pageWanted_=false;
  bool testAlert_=false;        // the test alert screen is on
  uint32_t testAlertAt_=0,testAlertMs_=0;
  std::unique_ptr<char[]> notice_;   // message from /api/notify; empty = none
  uint32_t noticeAt_=0,noticeMs_=0;
  bool noticeDrawn_=false;
  bool noticeUpdate_=false;     // the message shown is the update reminder
  bool noticeNews_=false;       // the message shown is "Updated to ..."
  uspmini::News news_=uspmini::News::None;   // what the owner still has to see
#if USP_MINI_EVENTS
  struct HomeEvents { String list; uint32_t at; };   // `at`: millis() when it came
  std::unique_ptr<HomeEvents> homeEvents_;   // events a home server sent; empty = none
  uspmini::ReminderMark lastReminder_;
  uint32_t remindersAt_=0;      // millis() of the last look at them
#endif
#if USP_MINI_MEDS
  std::unique_ptr<uspmini::DoseNotes> doses_;   // answers; empty = no medicine
  uint16_t dosesList_=0;        // miniMedsList of the list they are for
  uint32_t dosesAt_=0;          // millis() of the last look at the medicines
  uint32_t dosesShownAt_=0;     // Unix time of the last reminder of them
  bool noticeMeds_=false;       // the message shown is this reminder
#endif
#if USP_MINI_MQTT_WIDGETS
  bool noticeQueued_=false;     // the message shown came from notices_
  uspmini::NoticeQueue notices_;   // messages that wait for their turn
#endif
  uspmini::UpdateReminder updateReminder_;   // when to show "new version" again
  uint32_t lastMainsKey_=0;     // SvitloBot page: mains state and minutes drawn
  uint32_t lastDiagTick_=0;     // diagnostics page: 10-second step of the values drawn
  bool lastAllClear_=false;     // the "all clear" note was in the last footer
  uspmini::NewYear lastNewYear_=uspmini::NewYear::Off;   // New Year look last drawn
  int16_t lastCurfew_=-1;       // curfew end named in the last footer, -1: none
#if USP_MINI_TIMER
  uspmini::PanelTimer timer_;
  uint16_t lastTimerLeft_=0;    // seconds and look of the timer last drawn
  uint8_t lastTimerKey_=0;
#endif
#if USP_MINI_WIDGETS
  uspmini::WidgetStore widgets_;   // values for the home server screen
#endif
};
extern MiniMode g_miniMode;
