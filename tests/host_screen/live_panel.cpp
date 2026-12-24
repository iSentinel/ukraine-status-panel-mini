// One panel that keeps running, for the screen simulator
// (tools/screen_sim.py). The real screen code draws on the stand-in panel;
// the time, the network and the data of the services come from `world`
// (fake_world.h). Nothing happens by itself: time moves only with "run", so
// the same commands always give the same pictures. Never part of the
// firmware.
//
// A command is one line. The answer is one line, "ok", "ok <JSON>" or
// "error <reason>"; "picture" answers with a PPM picture instead.
//
//   scenes                 names of the scenes (tests/screen_cases.cpp)
//   scene <name>           start again from this scene
//   run <ms>               let the panel work for 1 to 60000 milliseconds
//   picture                the screen as it is now
//   state                  the screen shown, the time and the switches below
//   config                 the settings, as GET /api/config sends them
//   settings <JSON>        change settings, as POST /api/config does
//   page <name>            show this screen now (/api/screen page=...)
//   test <seconds>         the test alert (/api/screen test=alert)
//   notice <seconds> <text>   a message (/api/notify)
//   widgets <JSON>         values of a home server (/api/widgets)
//   alert unknown|clear|warning|active|old [threats]
//                          the air alert; `threats` is the sum of
//                          uspmini::ThreatBits; "warning" is the yellow
//                          level, which only regions have, not Kyiv
//   wifi on|off            the Wi-Fi connection
//   data fresh|old         whether the services still answer
//   time <seconds>         set the clock (Unix time)
#include "live_panel.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

#include "Clock.h"
#include "Gfx.h"
#include "fake_world.h"
#include "picture.h"

namespace {

using namespace uspmini;

constexpr int kStepMs = 100;            // the panel draws ten times a second
constexpr int kMaxRunMs = 60000;        // the longest "run"
constexpr int kRenewMs = 60000;         // the services answer once a minute
constexpr time_t kFirstTime = 1735689600;   // "time" takes 1.1.2025 ...
constexpr time_t kLastTime = 4102444800;    // ... to 1.1.2100
constexpr unsigned long kMapOldMs = 22 * 60 * 1000;   // an alert map this old is grey

/** A state of the air alert: for Kyiv and for the other regions. */
struct AlertChoice {
  const char* name;
  Alert kyiv;
  RegionalDisplay region;
};
const AlertChoice kAlerts[] = {
    {"unknown", Alert::Unknown, RegionalDisplay::Unknown},
    {"clear", Alert::Clear, RegionalDisplay::Clear},
    {"warning", Alert::Clear, RegionalDisplay::ReportedWarning},
    {"active", Alert::Active, RegionalDisplay::ReportedActive},
    {"old", Alert::StaleActive, RegionalDisplay::StaleActive},
};

/** Read a whole number from `text` into `out`; false when it is not one or
 *  is outside `low`..`high`. */
bool number(const std::string& text, long long low, long long high, long long& out) {
  char* end = nullptr;
  out = std::strtoll(text.c_str(), &end, 10);
  return !text.empty() && !*end && out >= low && out <= high;
}

/** Cut the first word off `line` and return it. */
std::string takeWord(std::string& line) {
  const size_t space = line.find(' ');
  const std::string word = line.substr(0, space);
  line = space == std::string::npos ? "" : line.substr(space + 1);
  return word;
}

/** The running panel and the commands that work on it. Each command
 *  returns its answer. */
class LivePanel {
 public:
  explicit LivePanel(const Scenes& scenes) : scenes_(scenes) {}

  std::string answer(std::string line) {
    const std::string command = takeWord(line);
    if (command == "scenes") return sceneNames();
    if (command == "scene") return scene(line);
    if (command == "state") return state();
    if (command == "config") return config();
    if (command == "run") return run(line);
    if (command == "settings") return settings(line);
    if (command == "widgets") return widgets(line);
    if (command == "page") return page(line);
    if (command == "test") return testAlert(line);
    if (command == "notice") return notice(line);
    if (command == "alert") return alert(line);
    if (command == "wifi") return wifi(line);
    if (command == "data") return data(line);
    if (command == "time") return setTime(line);
    return "error unknown command";
  }

 private:
  // ---- the start and the time -------------------------------------------
  std::string sceneNames() const {
    JsonDocument doc;
    for (size_t i = 0; const char* name = scenes_.name(i); ++i) doc.add(name);
    return okWith(doc);
  }

  std::string scene(const std::string& name) {
    g_miniMode = MiniMode();   // a panel that was just switched on
    if (!scenes_.start(name.c_str(), settings_, g_miniMode)) return "error unknown scene";
    partOfSecond_ = sinceRenewed_ = 0;
    dataFresh_ = true;
    return "ok";
  }

  /** Move the time on in small steps, as the main loop of the firmware. */
  std::string run(const std::string& text) {
    long long left = 0;
    if (!number(text, 1, kMaxRunMs, left)) return "error run: 1 to 60000 milliseconds";
    while (left > 0) {
      const int step = left < kStepMs ? int(left) : kStepMs;
      left -= step;
      hostMillis += step;
      partOfSecond_ += step;
      world.now += partOfSecond_ / 1000;
      partOfSecond_ %= 1000;
      sinceRenewed_ += step;
      if (sinceRenewed_ >= kRenewMs) renewData();
      g_miniMode.service(settings_);
    }
    return "ok";
  }

  /** New answers of the services: the data keeps the age it had. A new day
   *  brings the outage plan and the forecast of that day. */
  void renewData() {
    world.ratesAt += sinceRenewed_;
    world.cryptoAt += sinceRenewed_;
    world.mapAt += sinceRenewed_;
    world.svitlobotSentAt += sinceRenewed_;
    world.sourceCheckedAt += sinceRenewed_;
    world.power.snapshotAt += sinceRenewed_ / 1000;
    world.power.operatorAt += sinceRenewed_ / 1000;
    world.mainsMinutes += sinceRenewed_ / 60000;
    if (dateId(kyivDay(world.now)) != dateId(kyivDay(world.now - sinceRenewed_ / 1000)))
      world.newDay();
    sinceRenewed_ = 0;
    dataChanged();
  }

  /** Tell the panel that the data of `world` is new. */
  void dataChanged() {
    ++world.revision;
    ++world.weather2Revision;
    g_miniMode.invalidate(settings_);
  }

  std::string setTime(const std::string& text) {
    long long seconds = 0;
    if (!number(text, kFirstTime, kLastTime, seconds)) return "error time: from 2025 to 2100";
    world.now = time_t(seconds);
    partOfSecond_ = 0;
    world.newDay();
    return data(dataFresh_ ? "fresh" : "old");   // the new plan is as fresh as the rest
  }

  // ---- what the web page can ask ----------------------------------------
  std::string config() const {
    JsonDocument doc;
    settingsToJson(settings_, doc.to<JsonObject>(), /*includeSecrets=*/false);
    return okWith(doc);
  }

  std::string settings(const std::string& json) {
    JsonDocument doc;
    if (deserializeJson(doc, json) || !doc.is<JsonObjectConst>()) return "error bad JSON";
    settingsApplyJson(settings_, doc.as<JsonObjectConst>());
    world.zone = settings_.clock.tzPosix;
    gfxApplyColors(settings_);
    g_miniMode.invalidate(settings_);
    return "ok";
  }

  std::string widgets(const std::string& json) {
    if (!(settings_.clock.miniScreens & kWidgetsPageMask))
      return "error the Home server screen is off";
    const WidgetError error = g_miniMode.widgets().put(json.c_str(), json.size(), millis());
    return error == WidgetError::None ? "ok" : "error the values were not taken";
  }

  std::string page(const std::string& name) {
    Page wanted;
    if (!pageByName(name.c_str(), wanted)) return "error unknown page";
    g_miniMode.showPage(wanted);
    return "ok";
  }

  std::string testAlert(const std::string& text) {
    long long seconds = 0;
    if (!number(text, 3, 60, seconds)) return "error test: 3 to 60 seconds";
    g_miniMode.showTestAlert(uint8_t(seconds));
    return "ok";
  }

  std::string notice(std::string text) {
    long long seconds = 0;
    if (!number(takeWord(text), 3, 60, seconds)) return "error notice: 3 to 60 seconds";
    if (text.empty() || text.size() >= MiniMode::kNoticeSize)
      return "error text: 1 to 96 bytes, no line breaks";
    g_miniMode.showNotice(text.c_str(), uint8_t(seconds));
    return "ok";
  }

  // ---- what happens around the panel ------------------------------------
  std::string alert(std::string text) {
    const std::string name = takeWord(text);
    long long threats = 0;
    if (!text.empty() && !number(text, 0, 63, threats)) return "error threats: 0 to 63";
    for (const AlertChoice& choice : kAlerts) {
      if (name != choice.name) continue;
      world.alert = choice.kyiv;
      world.regional = choice.region;
      world.threats = uint8_t(threats);
      return "ok";
    }
    return "error alert: unknown, clear, warning, active or old";
  }

  std::string wifi(const std::string& text) {
    if (text != "on" && text != "off") return "error wifi: on or off";
    world.wifi = text == "on";
    return "ok";
  }

  std::string data(const std::string& text) {
    if (text != "fresh" && text != "old") return "error data: fresh or old";
    dataFresh_ = text == "fresh";
    world.weatherFresh = world.weather2Fresh = world.power.fresh = dataFresh_;
    world.airOld = !dataFresh_;
    world.ratesAge = world.cryptoAge = dataFresh_ ? RatesAge::Fresh : RatesAge::Stale;
    world.shellyFails = dataFresh_ ? 0 : 3;
    world.mapAt = millis() - (dataFresh_ ? 0 : kMapOldMs);
    dataChanged();
    return "ok";
  }

  std::string state() const {
    JsonDocument doc;
    const Page shown = g_miniMode.page();
    doc["page"] = shown == Page::Alert ? "alert" : pageName(shown);
    doc["time"] = (long long)world.now;
    tm local;
    char clock[9] = "";   // the panel's own time, "14:25:00"
    if (clockNow(local)) std::strftime(clock, sizeof(clock), "%H:%M:%S", &local);
    doc["clock"] = clock;
    doc["alert"] = alertName();
    doc["threats"] = world.threats;
    doc["wifi"] = world.wifi;
    doc["dataFresh"] = dataFresh_;
    return okWith(doc);
  }

  /** The name of the alert state that the panel's place has now. */
  const char* alertName() const {
    for (const AlertChoice& choice : kAlerts) {
      if (miniClient.regionalMode() ? choice.region == world.regional
                                    : choice.kyiv == world.alert)
        return choice.name;
    }
    return "unknown";
  }

  static std::string okWith(const JsonDocument& doc) {
    std::string text;
    serializeJson(doc, text);
    return "ok " + text;
  }

  const Scenes& scenes_;
  Settings settings_;
  int partOfSecond_ = 0;    // milliseconds not yet added to world.now
  int sinceRenewed_ = 0;    // milliseconds since the last renewData()
  bool dataFresh_ = true;
};

}  // namespace

int livePanel(const Scenes& scenes) {
  LivePanel panel(scenes);
  panel.answer(std::string("scene ") + scenes.name(0));
  for (std::string line; std::getline(std::cin, line);) {
    if (line == "picture") {
      if (!writePpm(gfxDev()->pixels, stdout)) return 1;
    } else {
      std::printf("%s\n", panel.answer(line).c_str());
    }
    std::fflush(stdout);
  }
  return 0;
}
