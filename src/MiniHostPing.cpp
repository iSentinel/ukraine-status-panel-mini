#include "config.h"
#if USP_MINI_POWER
// Ping of one home device in the background (see MiniHostPing.h).
#include "MiniHostPing.h"
#include <Arduino.h>
#include <IPAddress.h>
#include <string.h>

namespace uspmini {
namespace {
constexpr uint8_t kEchoCount = 2;   // echo requests in one check

/** Read "192.168.1.20" into `ip`. False for anything else. */
bool parseHost(const char* host, IPAddress& ip) {
  return host && host[0] && ip.fromString(host);
}
}  // namespace
}  // namespace uspmini

#if defined(ARDUINO_ARCH_ESP32)
// ---------------------------------------------------------------------------
// ESP32: ESP-IDF ping session. Its callbacks run in the ping task, so they
// only set flags; the session is deleted in the main loop (hostPingTake()).
// ---------------------------------------------------------------------------
#include <ping/ping_sock.h>

namespace uspmini {
namespace {
esp_ping_handle_t session = nullptr;
volatile bool replied = false;   // an echo answer came
volatile bool ended = false;     // the session has finished

void onReply(esp_ping_handle_t, void*) { replied = true; }
void onEnd(esp_ping_handle_t, void*) { ended = true; }
}  // namespace

bool hostPingStart(const char* host) {
  IPAddress ip;
  if (session || !parseHost(host, ip)) return false;
  esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
  config.count = kEchoCount;
  config.interval_ms = 1000;
  config.timeout_ms = 1000;
  config.target_addr = IPADDR4_INIT(uint32_t(ip));
  esp_ping_callbacks_t callbacks = {};
  callbacks.on_ping_success = onReply;
  callbacks.on_ping_end = onEnd;
  replied = false;
  ended = false;
  if (esp_ping_new_session(&config, &callbacks, &session) != ESP_OK) {
    session = nullptr;
    return false;
  }
  if (esp_ping_start(session) != ESP_OK) {
    esp_ping_delete_session(session);
    session = nullptr;
    return false;
  }
  return true;
}

PingResult hostPingTake() {
  if (!session) return PingResult::Idle;
  if (!ended) return PingResult::Running;
  esp_ping_delete_session(session);   // frees the task and its memory
  session = nullptr;
  return replied ? PingResult::Reply : PingResult::NoReply;
}
}  // namespace uspmini

#else
// ---------------------------------------------------------------------------
// ESP8266: SDK ping. The SDK calls onAnswer() once for every echo request,
// with ping_err 0 for an answer and -1 for a timeout.
// ---------------------------------------------------------------------------
extern "C" {
#include <ping.h>
}

namespace uspmini {
namespace {
// A check that has not ended after this long counts as "no answer" (two
// requests with one-second waits normally end in about 2 seconds).
constexpr uint32_t kCheckLimitMs = 8000;
ping_option option;              // the SDK keeps a pointer to it while it runs
volatile uint8_t answers = 0;    // echo requests finished (answered or not)
volatile bool replied = false;
bool running = false;
uint32_t startedAt = 0;

void onAnswer(void*, void* data) {
  const auto* resp = static_cast<const ping_resp*>(data);
  if (resp->ping_err == 0) replied = true;
  ++answers;
}
}  // namespace

bool hostPingStart(const char* host) {
  IPAddress ip;
  if (running || !parseHost(host, ip)) return false;
  memset(&option, 0, sizeof(option));
  option.count = kEchoCount;
  option.coarse_time = 1;            // seconds between the requests
  option.ip = uint32_t(ip);
  option.recv_function = onAnswer;
  answers = 0;
  replied = false;
  if (!ping_start(&option)) return false;
  running = true;
  startedAt = millis();
  return true;
}

PingResult hostPingTake() {
  if (!running) return PingResult::Idle;
  // One answer is enough, but before a new check the SDK must be done with
  // `option`: wait for its last call (or the time limit).
  const bool late = uint32_t(millis() - startedAt) >= kCheckLimitMs;
  if (answers < kEchoCount && !late) return PingResult::Running;
  running = false;
  return replied ? PingResult::Reply : PingResult::NoReply;
}
}  // namespace uspmini
#endif

#endif  // USP_MINI_POWER
