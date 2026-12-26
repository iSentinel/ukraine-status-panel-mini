// MiniMqtt.cpp — the MQTT / Home Assistant report on the panel (see
// MiniMqtt.h): the TCP connection to the broker and the panel values for
// the messages. The steps themselves are in MiniMqttSession.h.
#include "MiniMqtt.h"

#if USP_MINI_MQTT
#include <Arduino.h>
#include <new>
#include "BuildInfo.h"
#include "MiniClient.h"
#include "Net.h"
#include "Platform.h"
#include "Settings.h"
#include "TlsGate.h"
#include "WifiReserve.h"
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash
#if USP_MINI_MQTT_WIDGETS
#include "MiniMode.h"
#include "MiniMqttCommand.h"
#include "MiniRotation.h"
#endif
#if defined(ARDUINO_ARCH_ESP32)
#include <lwip/sockets.h>
#endif

#if USP_MINI_MQTT_WIDGETS && !USP_MINI_WIDGETS
#error "USP_MINI_MQTT_WIDGETS needs USP_MINI_WIDGETS: set -D USP_MINI_MQTT_WIDGETS=0"
#endif

// main.cpp: the backlight level asked for, and a level from Home
// Assistant that holds until the settings are saved again.
uint8_t appBrightnessPct();
void appSetBrightnessPct(uint8_t pct);

namespace uspmini {
#if USP_MINI_MQTT_WIDGETS
static_assert(kMqttListenTextMax == kWidgetMaxBytes, "an MQTT message holds one widget text");
static_assert(uint8_t(WidgetError::None) == 0, "0 = taken (MqttPort::message)");
static_assert(uint8_t(MqttCommandError::Screen) < kMqttScreenOff,
              "reasons must not share a number");
#endif
namespace {
// An open connection is given up below this much free memory.
constexpr uint32_t kDropHeap = WifiReserveFreeHeap + 2048;
// Memory for the open connection itself (measured: up to 0.9 KB).
constexpr uint32_t kConnectionHeap = 1024;

/**
 * The TCP connection to the broker. The client object exists only while a
 * connection is open, so a panel without MQTT spends no memory on it.
 */
class PanelPort final : public MqttPort {
 public:
  explicit PanelPort(const Settings& all) : settings_(all.mqtt), clock_(all.clock) {}

  // A TCP connect to an IPv4 address: no name lookup. Both cores stop the
  // attempt themselves after the time given (ESP8266: setTimeout, ESP32:
  // the third argument); the time taken is kept for /api/status.
  bool open() override {
    IPAddress address;
    if (!address.fromString(settings_.host)) return false;
    client_ = new (std::nothrow) NetClient();
    if (!client_) return false;
    const uint32_t started = millis();
#if defined(ARDUINO_ARCH_ESP32)
    const bool ok = client_->connect(address, settings_.port, int32_t(kMqttOpenMaxMs));
#else
    client_->setTimeout(kMqttOpenMaxMs);
    const bool ok = client_->connect(address, settings_.port);
#endif
    miniMqtt.noteOpenMs(millis() - started);
    if (ok) client_->setNoDelay(true);
    else close();
    return ok;
  }

  // ESP8266: abort() drops the connection at once, without the wait for
  // unsent data that stop() allows. ESP32: stop() closes the socket at once.
  void close() override {
    if (!client_) return;
#if defined(ARDUINO_ARCH_ESP32)
    client_->stop();
#else
    client_->abort();
#endif
    delete client_;
    client_ = nullptr;
  }

  bool connected() override { return client_ && client_->connected(); }

  int read() override { return client_ && client_->available() > 0 ? client_->read() : -1; }

  // All or nothing, without waiting. ESP8266: the packet is written only
  // when the TCP send buffer has room for all of it, and then write() only
  // copies. ESP32: a send that must not wait (MSG_DONTWAIT).
  bool send(const uint8_t* data, size_t size) override {
    if (!client_) return false;
#if defined(ARDUINO_ARCH_ESP32)
    const int sent = ::send(client_->fd(), data, size, MSG_DONTWAIT);
    if (sent > 0 && size_t(sent) != size) close();   // half a packet: the line is unusable
    return sent == int(size);
#else
    return size_t(client_->availableForWrite()) >= size && client_->write(data, size) == size;
#endif
  }

  size_t stateJson(char* out, size_t cap) override {
    MqttState st;
    st.alert = miniClient.alertsEnabled() ? alertName(miniClient.alert()) : "off";
    st.rssi = netRSSI();
    st.heap = ESP.getFreeHeap();
    st.uptime = platformUptimeSec();
    st.alertLateMs = miniClient.alertLateMaxMs();
    st.brightness = appBrightnessPct();
    st.version = FW_VERSION_FULL;
    return mqttStateJson(st, out, cap);
  }

  size_t discoveryJson(size_t index, const char* base, const char* id,
                       char* out, size_t cap) override {
    char url[24];
    USP_SNPRINTF(url, sizeof(url), "http://%s/", netIP().c_str());
    const MqttDevice device{id, netHostname(), FW_VARIANT, FW_VERSION_FULL, url};
#if USP_MINI_MQTT_WIDGETS
    if (mqttIsControl(index)) {
      return mqttControlJsonWith(index, device, base,
          [](size_t control, char* dst, size_t size, size_t& used) {
            if (control == 1) return mqttScreenControlFields(dst, size, used);
            return mqttAdded(mqttControlFields(control, "", dst + used, size - used), size, used);
          }, out, cap);
    }
#endif
    return mqttDiscoveryJson(index, device, base, out, cap);
  }

  // A message on a listened topic. On the command topic: one command
  // (MiniMqttCommand.h). On the "Home server" topic: a short message for
  // the whole screen when it has the key "notice" (MiniNotice.h),
  // otherwise values for the "Home server" screen. The values are kept
  // only while that screen is switched on (as for /api/widgets, which
  // then answers 409); a short message does not need that screen.
  uint8_t message(MqttTopicKind kind, const char* text, size_t size) override {
#if USP_MINI_MQTT_WIDGETS
    JsonDocument doc;   // the text is read once, for any use
    const WidgetError read = readWidgetJson(doc, text, size);
    if (read != WidgetError::None) return uint8_t(read);
    const JsonObjectConst root = doc.as<JsonObjectConst>();
    if (kind == MqttTopicKind::Commands) return command(root);
    if (isNotice(root)) {
      Notice notice;
      const NoticeError error = readNotice(root, notice);
      return uint8_t(error != NoticeError::None ? error : showNotice(notice));
    }
    if (!(clock_.miniScreens & kWidgetsPageMask)) return kMqttScreenOff;
    return uint8_t(g_miniMode.widgets().put(root, millis()));
#else
    (void)kind;
    (void)text;
    (void)size;
    return 0;   // never called: this build does not subscribe
#endif
  }

#if USP_MINI_MQTT_WIDGETS
  // Carry out one command from Home Assistant, or tell why not. The
  // backlight still goes up during an alert (main.cpp), and a screen asked
  // for gives way to an alert, as on the web page.
  static uint8_t command(JsonObjectConst root) {
    MqttCommand c;
    const uint8_t error = readMqttCommand(root, c);
    if (error) return error;
    switch (c.kind) {
      case MqttCommandKind::Brightness: appSetBrightnessPct(c.brightness); return 0;
      case MqttCommandKind::Screen: g_miniMode.showPage(c.page); return 0;
      default: return uint8_t(showNotice(c.notice));
    }
  }

  // Show a short message (MiniNotice.h) unless an alert or the test alert
  // is on, or it is a repeat or comes too soon after the last one.
  static NoticeError showNotice(const Notice& notice) {
    if (alarmVisible(miniClient.alert()) || g_miniMode.testAlertOn()) return NoticeError::Alert;
    const uint32_t now = millis();
    const uint32_t key = noticeKey(notice);
    const NoticeError gate = miniMqtt.notices().check(key, now);
    if (gate != NoticeError::None) return gate;
    if (!g_miniMode.showNotice(notice.text, notice.sec)) return NoticeError::NoMemory;
    miniMqtt.notices().shown(key, now);
    return NoticeError::None;
  }
#endif

 private:
  const MqttSettings& settings_;
  const ClockSettings& clock_;
  // One connection for the firmware; it outlives the port object, which
  // is made anew for every step.
  static NetClient* client_;
};
NetClient* PanelPort::client_ = nullptr;
}  // namespace

MiniMqtt miniMqtt;

int32_t MiniMqtt::lastSentAgeSec() const { return session_.lastSentAgeSec(millis()); }
int32_t MiniMqtt::heardAgeSec(MqttTopicKind kind) const {
  return session_.heardAgeSec(millis(), kind);
}

// The panel id and the base topic for the current settings.
void MiniMqtt::makeNames(const MqttSettings& m) {
  uint8_t mac[6] = {};
  platformReadStationMac(mac);
  mqttPanelId(mac, FW_HOST_MODEL, id_);
  if (m.topic[0]) strlcpy(base_, m.topic, sizeof(base_));
  else mqttDefaultBase(mac, FW_HOST_MODEL, base_);
  namesFor_ = m.revision;
  named_ = true;
}

void MiniMqtt::service(const Settings& settings) {
  const MqttSettings& m = settings.mqtt;
#if USP_MINI_MQTT_WIDGETS
  notices_.forget(millis());   // also while switched off: see NoticeGate::forget()
#endif
  if (!m.enabled && session_.idle(m.revision)) return;   // switched off: nothing to do
  if (!named_ || namesFor_ != m.revision) makeNames(m);
  MqttInputs in;
  in.now = millis();
  in.noise = platformRandom();
  in.heap = ESP.getFreeHeap();
  in.dropHeap = kDropHeap;
  // MQTT may come back early only when the next alert check still fits
  // with the connection open: in all, and in one piece after the
  // certificates have taken their share of the largest piece.
  const uint32_t rx = miniClient.alertRx();
  in.block = platformMaxFreeBlock();
  in.returnHeap = tlsFreeNeed(rx) + kConnectionHeap;
  in.returnBlock = tlsBlockNeed(rx) + kTlsTrustHeap + kConnectionHeap;
  in.wifi = netConnected();
  in.connectFits = miniClient.lanStepFits(kMqttConnectWorstMs);
  in.alertsStarved = miniClient.alertsEnabled() && miniClient.alertStarved();
  in.alertsGood = miniClient.alertSkip().goodSince;
  in.sendFits = miniClient.lanStepFits(kMqttSendWorstMs);
  in.enabled = m.enabled;
  in.hostSet = m.host[0] != 0;
  in.discovery = m.discovery;
  in.revision = m.revision;
  in.user = m.user;
  in.pass = m.pass;
  in.base = base_;
  in.id = id_;
#if USP_MINI_MQTT_WIDGETS
  in.listen = m.widgetTopic;
  in.commands = m.commands;
#endif
  PanelPort port(settings);
  session_.service(in, port);
}

}  // namespace uspmini
#endif  // USP_MINI_MQTT
