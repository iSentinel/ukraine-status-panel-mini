// Tries the steps of the MQTT report (src/MiniMqttSession.h) on a computer
// against a made-up broker.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_mqtt_session.cpp -o /tmp/test_mqtt_session
//   /tmp/test_mqtt_session
//
// The made-up broker can accept, refuse, stay silent, stop reading, send
// rubbish, answer in pieces or drop the line. The checks are about what
// keeps alert checks on time: at most one network step per call, nothing
// opened or sent while it does not fit before the alert check, no endless
// or tight retries, and a clean goodbye on a settings change. A message
// that could not be built (no memory, does not fit) must stay due: it is
// never counted as sent and never skipped. With a listened topic, the
// session subscribes once per connection, gives only fresh messages of
// that topic to the port and stays connected when a message is too large,
// has no memory, is refused or is old (retained). With commands on, it
// subscribes to "<base>/set" as well and tells the port which topic each
// message came on, and takes no commands when the screen topic is
// "<base>/set" itself. Every check
// prints PASS or FAIL; the program ends with 1 when any check failed.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <new>
#include <string>
#include <vector>
#include "MiniAlertSkip.h"
#include "MiniMqttSession.h"
#include "MiniMqttUnread.h"
#include "MiniPollPolicy.h"
#include "mqtt_test_packets.h"

using namespace uspmini;
using mqtttest::incoming;

// The session asks for its message buffers with new (std::nothrow). This
// replacement lets a test take the memory away to see what happens then.
static bool g_noMemory = false;
static int g_buffers = 0;   // how many buffers were asked for
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  ++g_buffers;
  return g_noMemory ? nullptr : std::malloc(size);
}
void operator delete[](void* block) noexcept { std::free(block); }
void operator delete[](void* block, std::size_t) noexcept { std::free(block); }

namespace {
int check(const char* name, bool ok) {
  std::printf("%-58s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

/** A made-up broker and panel: records what the session does. */
class FakePort : public MqttPort {
 public:
  bool reachable = true;    // open() works
  bool takes = true;        // send() takes packets
  bool pongs = false;       // answers every ping at once
  bool accepts = false;     // answers every CONNECT with "accepted" at once
  bool up = false;          // a connection is open
  bool stateFits = true;    // the state message can be built
  bool configFits = true;   // the discovery messages can be built
  int opens = 0, closes = 0;
  int steps = 0;            // opens, taken packets and closes of the current call
  std::deque<uint8_t> incoming;
  std::vector<std::string> sent;   // every packet taken, as bytes
  std::vector<std::string> messages;   // texts given to message()
  std::vector<MqttTopicKind> kinds;    // the topic of each of them
  uint8_t refuse = 0;       // what message() answers (0 = taken)

  bool open() override { ++opens; ++steps; up = reachable; return up; }
  // Closing drops what the broker sent and was not read, as a real socket does.
  void close() override { ++closes; ++steps; up = false; incoming.clear(); }
  bool connected() override { return up; }
  int read() override {
    if (!up || incoming.empty()) return -1;
    const uint8_t b = incoming.front();
    incoming.pop_front();
    return b;
  }
  bool send(const uint8_t* data, size_t size) override {
    if (!up || !takes) return false;   // refused: nothing went to the network
    ++steps;
    sent.emplace_back(reinterpret_cast<const char*>(data), size);
    if (pongs && data[0] == kMqttPingReq) say({0xD0, 0});
    if (accepts && data[0] == kMqttConnect) say({0x20, 2, 0, 0});
    return true;
  }
  size_t stateJson(char* out, size_t cap) override {
    if (!stateFits) return 0;
    MqttState st;
    st.alert = "clear";
    return mqttStateJson(st, out, cap);
  }
  size_t discoveryJson(size_t index, const char* base, const char* id, char* out,
                       size_t cap) override {
    if (!configFits) return 0;
    const MqttDevice d{id, "usp-ultra-4d5e6f", "esp8266", "0.6.1", "http://192.168.1.50/"};
    if (mqttIsControl(index)) return mqttControlJson(index, d, base, "\"time\"", out, cap);
    return mqttDiscoveryJson(index, d, base, out, cap);
  }

  uint8_t message(MqttTopicKind kind, const char* text, size_t size) override {
    messages.emplace_back(text, size);
    kinds.push_back(kind);
    return refuse;
  }

  void say(std::initializer_list<uint8_t> bytes) { incoming.insert(incoming.end(), bytes); }
  void say(const std::vector<uint8_t>& bytes) { incoming.insert(incoming.end(), bytes.begin(), bytes.end()); }
  // Index of the first SUBSCRIBE taken, or -1.
  int subscribeAt() const {
    for (size_t i = 0; i < sent.size(); ++i)
      if (uint8_t(sent[i][0]) == kMqttSubscribe) return int(i);
    return -1;
  }
  // True when packet number `i` is a PUBLISH whose bytes contain `text`.
  bool published(size_t i, const char* text) const {
    return i < sent.size() && (uint8_t(sent[i][0]) & 0xF0) == kMqttPublish &&
           sent[i].find(text) != std::string::npos;
  }
  bool retained(size_t i) const { return i < sent.size() && (uint8_t(sent[i][0]) & 1); }
};

// Inputs of a healthy panel with MQTT switched on.
MqttInputs healthy(uint32_t now) {
  MqttInputs in;
  in.now = now;
  in.heap = 30000;
  in.dropHeap = 7168;
  in.wifi = in.connectFits = in.sendFits = true;
  in.enabled = in.hostSet = in.discovery = true;
  in.revision = 1;
  in.user = "panel";
  in.pass = "secret";
  in.base = "usp-mini/ultra-4d5e6f";
  in.id = "usp_ultra_0200004d5e6f";
  return in;
}

// Runs the session every 10 ms from `from` for `ms` milliseconds. Returns
// the largest number of network steps one call made.
int run(MqttSession& s, FakePort& port, MqttInputs in, uint32_t from, uint32_t ms) {
  int worst = 0;
  for (uint32_t t = from; t - from <= ms; t += 10) {
    in.now = t;
    port.steps = 0;
    s.service(in, port);
    if (port.steps > worst) worst = port.steps;
  }
  return worst;
}

// Brings a session online: CONNECT, CONNACK, then all first messages.
void bringOnline(MqttSession& s, FakePort& port, uint32_t now = 1000) {
  run(s, port, healthy(now), now, 20);
  port.say({0x20, 2, 0, 0});
  run(s, port, healthy(now), now + 30, 200);
}

int testLongestConnect() {
  MqttSession s;
  FakePort port;
  MqttInputs in = healthy(1000);
  const std::string base(kMqttTopicSize - 1, 'b'), id(kMqttIdSize - 1, 'i');
  const std::string user(kMqttUserSize - 1, 'u'), pass(kMqttPassSize - 1, 'p');
  in.base = base.c_str();
  in.id = id.c_str();
  in.user = user.c_str();
  in.pass = pass.c_str();
  run(s, port, in, 1000, 20);

  const std::string will = base + "/availability";
  MqttConnectInfo info;
  info.clientId = in.id;
  info.user = in.user;
  info.pass = in.pass;
  info.willTopic = will.c_str();
  info.willMessage = "offline";
  info.keepAliveSec = kMqttKeepAliveSec;
  uint8_t expected[512];
  const size_t n = mqttConnectPacket(info, expected, sizeof(expected));
  int failed = check("maximum CONNECT fits exactly", n > 0 && n == kMqttConnectMax);
  failed += check("longest credentials and will sent intact", port.sent.size() == 1 &&
                  port.sent[0] == std::string(reinterpret_cast<const char*>(expected), n));
  failed += check("one byte short rejects CONNECT",
                  n && !mqttConnectPacket(info, expected, n - 1));
  return failed;
}

int testHappyPath() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  const int worst = run(s, port, healthy(1000), 1000, 20);
  failed += check("turned on: one connection opened", port.opens == 1 && s.link() == MqttLink::Connecting);
  failed += check("CONNECT is the first packet", port.sent.size() == 1 && uint8_t(port.sent[0][0]) == kMqttConnect);
  failed += check("CONNECT carries id, user, password and last will",
                  port.sent[0].find("usp_ultra_0200004d5e6f") != std::string::npos &&
                  port.sent[0].find("panel") != std::string::npos &&
                  port.sent[0].find("secret") != std::string::npos &&
                  port.sent[0].find("usp-mini/ultra-4d5e6f/availability") != std::string::npos);
  failed += check("open and CONNECT are the only steps of that call", worst == 2);
  port.say({0x20, 2, 0, 0});
  const int perCall = run(s, port, healthy(1000), 1030, 200);
  failed += check("online after CONNACK", s.link() == MqttLink::Online && s.connects() == 1);
  failed += check("at most one packet per call while online", perCall == 1);
  failed += check("first message: online, retained", port.published(1, "availability") &&
                  port.published(1, "online") && port.retained(1));
  bool discovery = port.sent.size() == 2 + kMqttDiscoveryCount + 1;
  for (size_t i = 0; i < kMqttSensorCount && discovery; ++i)
    discovery = port.published(2 + i, "homeassistant/sensor/usp_ultra_0200004d5e6f/") && port.retained(2 + i);
  failed += check("then one retained discovery message per sensor", discovery);
  bool noControls = true;   // commands are off: the controls are removed
  for (size_t i = kMqttSensorCount; i < kMqttDiscoveryCount; ++i)
    noControls = noControls && port.retained(2 + i) && port.sent[2 + i].size() >= 7 &&
                 port.sent[2 + i].compare(port.sent[2 + i].size() - 7, 7, "/config") == 0;
  failed += check("commands off: the controls are removed (empty retained)", noControls);
  const size_t state = 2 + kMqttDiscoveryCount;
  failed += check("then the state, not retained", port.published(state, "/state") &&
                  port.published(state, "\"alert\":\"clear\"") && !port.retained(state));
  failed += check("messages counted", s.sent() == 1 + kMqttDiscoveryCount + 1 &&
                  s.problem() == MqttProblem::None);
  return failed;
}

int testAlertWindow() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  MqttInputs in = healthy(1000);
  in.connectFits = false;
  run(s, port, in, 1000, 60000);
  failed += check("no connection while it does not fit before the alert check",
                  port.opens == 0 && s.link() == MqttLink::Waiting);
  in.connectFits = true;
  in.sendFits = false;
  run(s, port, in, 62000, 20);
  port.say({0x20, 2, 0, 0});
  const size_t before = port.sent.size();
  run(s, port, in, 62030, 5000);
  failed += check("CONNACK is read without a free window", s.link() == MqttLink::Online);
  failed += check("nothing sent while a packet does not fit", port.sent.size() == before);
  in.sendFits = true;
  run(s, port, in, 67100, 10);
  failed += check("sending goes on when it fits again", port.sent.size() == before + 2);
  return failed;
}

int testBrokerFailures() {
  int failed = 0;
  {
    MqttSession s;
    FakePort port;
    port.reachable = false;
    run(s, port, healthy(0), 1000, 4000);
    failed += check("unreachable broker: one attempt, then a wait",
                    port.opens == 1 && s.problem() == MqttProblem::Unreachable && s.link() == MqttLink::Waiting);
    run(s, port, healthy(0), 5010, 600000);
    // 5 + 10 + 20 + 40 s, then one a minute: no tight loop.
    failed += check("ten minutes of failures: at most 14 attempts", port.opens >= 10 && port.opens <= 14);
  }
  {
    MqttSession s;
    FakePort port;
    run(s, port, healthy(0), 1000, 4990);
    failed += check("silent broker: still waiting before 5 s", s.link() == MqttLink::Connecting);
    run(s, port, healthy(0), 6000, 20);
    failed += check("silent broker: given up after 5 s", s.problem() == MqttProblem::NoAnswer && !port.up);
  }
  {
    MqttSession s;
    FakePort port;
    run(s, port, healthy(0), 1000, 20);
    port.say({0x20, 2, 0, 4});
    run(s, port, healthy(0), 1030, 290000);
    failed += check("wrong password: closed, no retry for 5 minutes",
                    s.problem() == MqttProblem::RefusedLogin && port.opens == 1 && !port.up);
    run(s, port, healthy(0), 291040, 15000);
    failed += check("wrong password: tried again after 5 minutes", port.opens == 2);
  }
  {
    MqttSession s;
    FakePort port;
    run(s, port, healthy(0), 1000, 20);
    port.say({0x20});
    run(s, port, healthy(0), 1030, 20);
    port.say({2, 0});
    run(s, port, healthy(0), 1060, 20);
    failed += check("CONNACK in pieces: not online early", s.link() == MqttLink::Connecting);
    port.say({0});
    run(s, port, healthy(0), 1090, 20);
    failed += check("CONNACK in pieces: online once complete", s.link() == MqttLink::Online);
  }
  {
    MqttSession s;
    FakePort port;
    run(s, port, healthy(0), 1000, 20);
    port.say({0x30, 0xFF, 0xFF, 0x7F});
    run(s, port, healthy(0), 1030, 20);
    failed += check("rubbish from the broker closes the connection",
                    s.problem() == MqttProblem::BadAnswer && !port.up);
  }
  return failed;
}

int testOnlineFailures() {
  int failed = 0;
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    const size_t before = port.sent.size();
    run(s, port, healthy(0), 1300, 29000);
    failed += check("quiet line: no packet before 30 s", port.sent.size() == before);
    run(s, port, healthy(0), 30310, 1500);
    failed += check("quiet line: one ping", port.sent.size() == before + 1 &&
                    uint8_t(port.sent.back()[0]) == kMqttPingReq);
    port.say({0xD0, 0});
    run(s, port, healthy(0), 31820, 20000);
    failed += check("answered ping keeps the connection", s.link() == MqttLink::Online && port.up);
  }
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    run(s, port, healthy(0), 1300, 39000);   // ping at about 31 s, no answer
    failed += check("unanswered ping: still open before 10 s", port.up);
    run(s, port, healthy(0), 40310, 2000);
    failed += check("unanswered ping: closed after 10 s", s.problem() == MqttProblem::Silent && !port.up);
  }
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    port.takes = false;   // the broker stopped reading: the send buffer is full
    run(s, port, healthy(0), 1300, 38000);   // the ping is due at about 31 s
    failed += check("refused packet: offered again, not a failure at once", port.up);
    const int worst = run(s, port, healthy(0), 39310, 3000);
    failed += check("broker that takes nothing for 10 s is given up",
                    s.problem() == MqttProblem::SendFailed && !port.up);
    failed += check("giving up is only the close, no reconnect in that call", worst <= 1);
  }
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    port.pongs = true;
    run(s, port, healthy(0), 1300, 59000);
    port.takes = false;
    run(s, port, healthy(0), 60310, 3000);   // the state is due and refused
    port.takes = true;
    const size_t before = port.sent.size();
    run(s, port, healthy(0), 63320, 20);
    failed += check("a busy send buffer only delays the message",
                    port.sent.size() == before + 1 && port.published(before, "/state") && port.up);
  }
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    port.up = false;   // the broker dropped the line
    run(s, port, healthy(0), 1300, 20);
    failed += check("dropped line is noticed", s.problem() == MqttProblem::Lost && s.link() == MqttLink::Waiting);
    port.reachable = true;
    run(s, port, healthy(0), 1330, 7000);
    failed += check("and opened again after the wait", port.opens == 2);
  }
  return failed;
}

int testPanelState() {
  int failed = 0;
  {
    MqttSession s;
    FakePort port;
    MqttInputs in = healthy(0);
    in.heap = 11000;
    run(s, port, in, 1000, 3000);
    failed += check("too little memory: no connection", port.opens == 0 && s.problem() == MqttProblem::NoMemory);
  }
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    MqttInputs in = healthy(0);
    in.heap = 7000;
    run(s, port, in, 1300, 20);
    failed += check("memory below the reserve: connection given up", !port.up && s.problem() == MqttProblem::NoMemory);
  }
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    MqttInputs in = healthy(0);
    in.wifi = false;
    const size_t before = port.sent.size();
    run(s, port, in, 1300, 5000);
    failed += check("Wi-Fi lost: closed without sending", !port.up && port.sent.size() == before &&
                    s.problem() == MqttProblem::WifiLost);
    failed += check("Wi-Fi lost: no attempts without the network", port.opens == 1);
  }
  {
    MqttSession s;
    FakePort port;
    MqttInputs in = healthy(0);
    in.hostSet = false;
    run(s, port, in, 1000, 3000);
    failed += check("no broker address: nothing opened, reason shown",
                    port.opens == 0 && s.link() == MqttLink::Off && s.problem() == MqttProblem::NoHost);
  }
  return failed;
}

int testSettingsChange() {
  int failed = 0;
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    MqttInputs in = healthy(0);
    in.revision = 2;
    in.base = "home/panel";
    in.sendFits = false;
    const size_t before = port.sent.size();
    run(s, port, in, 1300, 3000);
    failed += check("new settings: goodbye waits for a free moment", port.up && port.sent.size() == before);
    in.sendFits = true;
    in.now = 4310;
    port.steps = 0;
    s.service(in, port);
    failed += check("goodbye: offline on the OLD topic, retained", port.published(before, "usp-mini/ultra-4d5e6f/availability") &&
                    port.published(before, "offline") && port.retained(before));
    failed += check("goodbye: then DISCONNECT and close", port.sent.size() == before + 2 &&
                    uint8_t(port.sent.back()[0]) == kMqttDisconnect && !port.up);
    failed += check("goodbye call does not also reconnect", port.opens == 1);
    run(s, port, in, 4320, 50);
    failed += check("next calls reconnect with the new topic", port.opens == 2 &&
                    port.sent.back().find("home/panel/availability") != std::string::npos);
  }
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    MqttInputs in = healthy(0);
    in.enabled = false;
    in.revision = 2;
    const size_t before = port.sent.size();
    run(s, port, in, 1300, 3000);
    failed += check("switched off: offline, DISCONNECT, closed", port.sent.size() == before + 2 &&
                    port.published(before, "offline") && !port.up && s.link() == MqttLink::Off);
    failed += check("switched off: idle, no reconnect", s.idle(2) && port.opens == 1 &&
                    s.problem() == MqttProblem::None);
  }
  {
    MqttSession s;
    FakePort port;
    MqttInputs in = healthy(0);
    in.discovery = false;
    run(s, port, in, 1000, 20);
    port.say({0x20, 2, 0, 0});
    run(s, port, in, 1030, 200);
    bool cleared = port.sent.size() == 2 + kMqttDiscoveryCount + 1;
    for (size_t i = 0; i < kMqttDiscoveryCount && cleared; ++i) {
      const std::string& p = port.sent[2 + i];
      // An empty retained message: the packet ends with its topic.
      cleared = port.retained(2 + i) && p.size() >= 7 && p.compare(p.size() - 7, 7, "/config") == 0;
    }
    failed += check("discovery off: earlier configs removed by empty retained messages", cleared);
  }
  return failed;
}

// Counts the packets from number `from` on that are discovery messages.
size_t configsSince(const FakePort& port, size_t from) {
  size_t n = 0;
  for (size_t i = from; i < port.sent.size(); ++i)
    if (port.published(i, "/config")) ++n;
  return n;
}

// Brings a session to the point where only "online" has been sent.
void acceptOnly(MqttSession& s, FakePort& port) {
  run(s, port, healthy(1000), 1000, 20);
  port.say({0x20, 2, 0, 0});
}

int testShortMemory() {
  int failed = 0;
  {
    MqttSession s;
    FakePort port;
    acceptOnly(s, port);
    g_noMemory = true;
    run(s, port, healthy(0), 1030, 3000);
    failed += check("no memory for a moment: discovery waits, nothing skipped",
                    port.up && port.sent.size() == 2 && s.sent() == 1);
    g_noMemory = false;
    run(s, port, healthy(0), 4040, 200);
    failed += check("memory back: every discovery message, then the state",
                    configsSince(port, 2) == kMqttDiscoveryCount &&
                    port.published(2, "/alert/config") && port.published(port.sent.size() - 1, "/state"));
  }
  {
    MqttSession s;
    FakePort port;
    acceptOnly(s, port);
    g_noMemory = true;
    run(s, port, healthy(0), 1030, 11000);
    failed += check("no memory for 10 s: connection given up, reason shown",
                    !port.up && s.problem() == MqttProblem::NoMemory && s.sent() == 1);
    run(s, port, healthy(0), 12040, 300000);
    failed += check("no memory for 5 minutes: at most one attempt a minute", port.opens <= 8);
    g_noMemory = false;
    const size_t before = port.sent.size();
    port.pongs = true;
    for (uint32_t t = 312050; t < 400000 && s.link() != MqttLink::Online; t += 1000) {
      run(s, port, healthy(0), t, 20);
      if (s.link() == MqttLink::Connecting) port.say({0x20, 2, 0, 0});
    }
    run(s, port, healthy(0), 400000, 300);
    failed += check("after the reconnect all discovery messages go out again",
                    configsSince(port, before) == kMqttDiscoveryCount);
  }
  {
    MqttSession s;
    FakePort port;
    acceptOnly(s, port);
    MqttInputs in = healthy(0);
    in.heap = 10000;   // above the reserve, too little for a discovery message
    run(s, port, in, 1030, 3000);
    failed += check("little free memory: discovery waits", port.up && port.sent.size() == 2);
    run(s, port, in, 4040, 8000);
    failed += check("little free memory for 10 s: given up, not silent forever",
                    !port.up && s.problem() == MqttProblem::NoMemory);
  }
  {
    MqttSession s;
    FakePort port;
    bringOnline(s, port);
    const uint32_t sentBefore = s.sent();
    g_noMemory = true;
    run(s, port, healthy(0), 1300, 62000);
    g_noMemory = false;
    failed += check("no memory for the state: not counted as sent", s.sent() == sentBefore);
    failed += check("no memory for the state: its age keeps growing", s.lastSentAgeSec(63300) >= 60);
  }
  return failed;
}

// Runs the session every 5 ms from `from`, until the connection is closed or
// `ms` are over. Returns how long that took.
uint32_t runUntilClosed(MqttSession& s, FakePort& port, uint32_t from, uint32_t ms) {
  uint32_t passed = 0;
  for (; passed < ms && port.up; passed += 5) s.service(healthy(from + passed), port);
  return passed;
}

// A session whose first discovery message is due at the returned time.
uint32_t untilDiscovery(MqttSession& s, FakePort& port, uint32_t start) {
  run(s, port, healthy(0), start, 20);
  port.say({0x20, 2, 0, 0});
  run(s, port, healthy(0), start + 30, 0);
  return start + 40;
}

// A message that cannot go out is built again 20 times a second, not on
// every pass, and the 10 seconds until giving up stay the same.
int testResendPace() {
  int failed = 0;
  for (uint32_t start : {1000u, UINT32_MAX - 5000u}) {
    for (bool noMemory : {false, true}) {
      MqttSession s;
      FakePort port;
      const uint32_t due = untilDiscovery(s, port, start);
      port.takes = noMemory;
      g_noMemory = noMemory;
      g_buffers = 0;
      const uint32_t took = runUntilClosed(s, port, due, 20000);
      g_noMemory = false;
      failed += check(noMemory ? "no memory: tried again 20 times a second"
                               : "busy broker: tried again 20 times a second",
                      g_buffers >= 190 && g_buffers <= 201);
      failed += check("... and given up after 10 s", took == 10005);
    }
    MqttSession s;
    FakePort port;
    const uint32_t due = untilDiscovery(s, port, start);
    port.takes = false;
    runUntilClosed(s, port, due, 9995);
    port.takes = true;
    s.service(healthy(due + 10000), port);
    failed += check("broker ready at the last moment: the message goes out",
                    port.up && configsSince(port, 2) == 1);
    s.service(healthy(due + 10005), port);
    failed += check("... and the next one follows at once", configsSince(port, 2) == 2);
  }
  return failed;
}

// The answer to a ping is read while another message cannot go out.
int testPingAnswerWhileBusy() {
  MqttSession s;
  FakePort port;
  bringOnline(s, port);
  MqttInputs alertSoon = healthy(0);
  alertSoon.sendFits = false;
  run(s, port, alertSoon, 1300, 54000);   // the ping has to wait
  run(s, port, healthy(0), 55310, 20);
  int failed = check("the late ping went out", uint8_t(port.sent.back()[0]) == kMqttPingReq);
  port.takes = false;
  run(s, port, healthy(0), 55340, 7000);   // the state is due and refused
  port.say({0xD0, 0});
  run(s, port, healthy(0), 62350, 4000);
  failed += check("ping answered while a message waits: stays connected", port.up);
  return failed;
}

int testMessageDoesNotFit() {
  int failed = 0;
  {
    MqttSession s;
    FakePort port;
    port.configFits = false;
    acceptOnly(s, port);
    run(s, port, healthy(0), 1030, 200);
    failed += check("discovery does not fit: no later message sent in its place",
                    port.sent.size() == 2 && s.sent() == 1);
    failed += check("discovery does not fit: given up at once, reason shown",
                    !port.up && s.problem() == MqttProblem::SendFailed);
    run(s, port, healthy(0), 1240, 300000);
    failed += check("discovery does not fit: retries stay rare", port.opens <= 8);
  }
  {
    // The broker accepts every time, but the report never gets through:
    // being accepted alone must not bring the short first wait back.
    MqttSession s;
    FakePort port;
    port.configFits = false;
    port.accepts = true;
    run(s, port, healthy(0), 1000, 300000);
    failed += check("accepted but never a full report: still at most one attempt a minute",
                    s.connects() >= 3 && port.opens <= 9);
    port.configFits = true;
    run(s, port, healthy(0), 301010, 80000);
    failed += check("report gets through: online, problem cleared",
                    s.link() == MqttLink::Online && s.problem() == MqttProblem::None);
  }
  {
    MqttSession s;
    FakePort port;
    port.stateFits = false;
    acceptOnly(s, port);
    run(s, port, healthy(0), 1030, 200);
    failed += check("state does not fit: not counted, connection given up",
                    s.sent() == 1 + kMqttDiscoveryCount && !port.up &&
                    s.problem() == MqttProblem::SendFailed);
  }
  return failed;
}

constexpr const char* kListen = "home/panel/screen";

// Inputs of a healthy panel that also listens to kListen.
MqttInputs listening(uint32_t now) {
  MqttInputs in = healthy(now);
  in.listen = kListen;
  return in;
}

// Brings a listening session online and lets the broker grant the
// subscription. Returns the time after the last call.
uint32_t bringListening(MqttSession& s, FakePort& port, uint32_t now = 1000) {
  run(s, port, listening(now), now, 20);
  port.say({0x20, 2, 0, 0});
  run(s, port, listening(now), now + 30, 200);
  port.say({0x90, 3, 0, 1, 0});
  run(s, port, listening(now), now + 240, 20);
  return now + 270;
}

int testSubscribe() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  failed += check("no topic: no SUBSCRIBE", (bringOnline(s, port), port.subscribeAt() == -1) &&
                  s.listen() == MqttListen::Off);
  MqttSession l;
  FakePort lp;
  run(l, lp, listening(1000), 1000, 20);
  lp.say({0x20, 2, 0, 0});
  run(l, lp, listening(1000), 1030, 200);
  failed += check("SUBSCRIBE right after \"online\", before discovery", lp.subscribeAt() == 2 &&
                  lp.sent[2].find(kListen) != std::string::npos && l.listen() == MqttListen::Asking);
  lp.say({0x90, 3, 0, 1, 0});
  run(l, lp, listening(1000), 1240, 20);
  failed += check("SUBACK: listening", l.listen() == MqttListen::On);
  MqttSession r;
  FakePort rp;
  run(r, rp, listening(1000), 1000, 20);
  rp.say({0x20, 2, 0, 0});
  run(r, rp, listening(1000), 1030, 200);
  rp.say({0x90, 3, 0, 1, 0x80});
  run(r, rp, listening(1000), 1240, 20);
  failed += check("refused subscription: still online, marked refused",
                  r.listen() == MqttListen::Refused && r.link() == MqttLink::Online && rp.up);
  return failed;
}

// Brings a listening session online and lets the broker answer SUBSCRIBE
// with `code`. Returns the time after the last call.
uint32_t subAckWith(MqttSession& s, FakePort& port, uint8_t code) {
  run(s, port, listening(1000), 1000, 20);
  port.say({0x20, 2, 0, 0});
  run(s, port, listening(1000), 1030, 200);
  port.say({0x90, 3, 0, 1, code});
  run(s, port, listening(1000), 1240, 20);
  return 1270;
}

int testSubAckRules() {
  int failed = 0;
  {
    MqttSession s;
    FakePort port;
    const uint32_t t = subAckWith(s, port, 0x80);
    port.say(incoming(kListen, "{\"title\":\"x\"}"));
    run(s, port, listening(0), t, 20);
    failed += check("after a refused subscription no message is taken",
                    port.messages.empty() && s.heard() == 0 && port.up);
  }
  for (uint8_t code : {uint8_t(1), uint8_t(2), uint8_t(0x81), uint8_t(0x7F)}) {
    MqttSession s;
    FakePort port;
    subAckWith(s, port, code);
    char name[64];
    std::snprintf(name, sizeof(name), "SUBACK code 0x%02X (not QoS 0): connection closed", code);
    failed += check(name, !port.up && s.problem() == MqttProblem::BadAnswer &&
                          s.listen() == MqttListen::Off);
  }
  {
    MqttSession s;
    FakePort port;
    run(s, port, listening(1000), 1000, 20);
    port.say({0x20, 2, 0, 0});
    run(s, port, listening(1000), 1030, 200);
    port.say(incoming(kListen, "early"));
    run(s, port, listening(1000), 1240, 20);
    failed += check("message before SUBACK is taken (MQTT 3.8.4)",
                    port.messages.size() == 1 && s.listen() == MqttListen::Asking);
  }
  {
    // SUBSCRIBE not sent yet: no packet fits before the alert check.
    MqttSession s;
    FakePort port;
    MqttInputs in = listening(1000);
    in.sendFits = false;
    run(s, port, in, 1000, 20);   // CONNECT still goes out: it only needs connectFits
    port.say({0x20, 2, 0, 0});
    run(s, port, in, 1030, 20);
    port.say(incoming(kListen, "too early"));
    port.say({0x90, 3, 0, 1, 0});
    run(s, port, in, 1060, 200);
    failed += check("before SUBSCRIBE: no message taken, no SUBACK granted",
                    port.subscribeAt() == -1 && port.messages.empty() && s.heard() == 0 &&
                    s.listen() == MqttListen::Asking);
    in.sendFits = true;
    run(s, port, in, 1300, 200);
    port.say({0x90, 3, 0, 1, 0});
    run(s, port, in, 1510, 20);
    failed += check("then SUBSCRIBE goes out and its SUBACK is taken",
                    port.subscribeAt() >= 0 && s.listen() == MqttListen::On);
  }
  return failed;
}

int testMissingSubAck() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  port.accepts = true;   // every new connection is accepted, no SUBACK ever
  run(s, port, listening(1000), 1000, 9000);
  failed += check("no SUBACK yet after 9 s: still waiting",
                  port.up && s.listen() == MqttListen::Asking && port.opens == 1);
  run(s, port, listening(1000), 10010, 2000);
  failed += check("no SUBACK within 10 s: connection closed, try again later",
                  !port.up && s.problem() == MqttProblem::NoAnswer && s.link() == MqttLink::Waiting);
  run(s, port, listening(1000), 12020, 120000);
  failed += check("silent SUBACK: retries stay bounded (growing wait)",
                  port.opens >= 2 && port.opens <= 6);
  return failed;
}

int testMessages() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  uint32_t t = bringListening(s, port);
  port.say(incoming(kListen, "{\"title\":\"UPS\"}"));
  run(s, port, listening(0), t, 20);
  failed += check("message on the topic goes to the port", port.messages.size() == 1 &&
                  port.messages[0] == "{\"title\":\"UPS\"}" && s.heard() == 1 &&
                  s.lastHeard() == MqttHeard::Taken && s.heardAgeSec(t + 5000) == 5);
  port.say(incoming("other/topic", "x"));
  run(s, port, listening(0), t + 30, 20);
  failed += check("message on another topic is left alone", port.messages.size() == 1 && s.heard() == 1);
  port.say(incoming(kListen, "old", 1));
  run(s, port, listening(0), t + 60, 20);
  failed += check("retained message is not shown", port.messages.size() == 1 &&
                  s.lastHeard() == MqttHeard::Retained && s.heard() == 2);
  port.refuse = 7;
  port.say(incoming(kListen, "{bad"));
  run(s, port, listening(0), t + 90, 20);
  failed += check("refused message: the port's reason is kept",
                  s.lastHeard() == MqttHeard::Refused && s.refusal() == 7 && port.up);
  port.refuse = 0;
  port.say(incoming(kListen, std::string(300, 'v')));
  t += 120;
  for (int i = 0; i < 4; ++i, t += 10) run(s, port, listening(0), t, 0);   // 64 bytes per call
  failed += check("message in pieces over several calls: not yet", port.messages.size() == 2);
  run(s, port, listening(0), t, 50);
  failed += check("message in pieces: taken once, whole", port.messages.size() == 3 &&
                  port.messages[2] == std::string(300, 'v'));
  return failed;
}

int testMessageLimits() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  uint32_t t = bringListening(s, port);
  port.say(incoming(kListen, std::string(2000, 'x')));
  run(s, port, listening(0), t, 400);
  failed += check("too large message: skipped, still online",
                  port.messages.empty() && s.lastHeard() == MqttHeard::TooLarge && port.up &&
                  s.link() == MqttLink::Online);
  g_noMemory = true;
  port.say(incoming(kListen, "1"));
  run(s, port, listening(0), t + 500, 20);
  g_noMemory = false;
  failed += check("no memory for a message: skipped, still online",
                  port.messages.empty() && s.lastHeard() == MqttHeard::NoMemory && port.up);
  port.say(incoming(kListen, "1", 2));
  run(s, port, listening(0), t + 600, 20);
  failed += check("QoS 1 message breaks the rule: connection closed",
                  !port.up && s.problem() == MqttProblem::BadAnswer && s.listen() == MqttListen::Off);
  return failed;
}

int testListenReconnect() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  port.accepts = true;
  bringListening(s, port);
  port.up = false;   // the broker restarts
  run(s, port, listening(0), 2000, 20);
  failed += check("line lost: not listening", s.listen() == MqttListen::Off);
  const size_t before = port.sent.size();
  run(s, port, listening(0), 2030, 15000);
  int subscribes = 0;
  for (size_t i = before; i < port.sent.size(); ++i) subscribes += uint8_t(port.sent[i][0]) == kMqttSubscribe;
  failed += check("after the new connection: subscribed again, once", subscribes == 1);
  MqttInputs in = listening(0);
  in.sendFits = false;
  MqttSession w;
  FakePort wp;
  run(w, wp, in, 1000, 20);
  wp.say({0x20, 2, 0, 0});
  run(w, wp, in, 1030, 5000);
  failed += check("no SUBSCRIBE while a packet does not fit before the alert check",
                  wp.subscribeAt() == -1);
  return failed;
}

// After MQTT gave its memory to the alert checks (PR 118), the next
// connection subscribes again.
int testListenAfterYield() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  bringListening(s, port);
  MqttInputs in = listening(2000);
  in.alertsStarved = true;
  s.service(in, port);
  failed += check("alert checks short of memory: not listening, closed",
                  s.listen() == MqttListen::Off && !port.up &&
                  s.problem() == MqttProblem::AlertMemory);
  const size_t before = port.sent.size();
  bringListening(s, port, 2010 + kMqttYieldMs);
  int subscribes = 0;
  for (size_t i = before; i < port.sent.size(); ++i) subscribes += uint8_t(port.sent[i][0]) == kMqttSubscribe;
  failed += check("after the pause: subscribed again, once, and listening",
                  subscribes == 1 && s.listen() == MqttListen::On);
  return failed;
}

constexpr const char* kCommands = "usp-mini/ultra-4d5e6f/set";

// Inputs of a healthy panel that listens to kListen and takes commands.
MqttInputs commanded(uint32_t now) {
  MqttInputs in = listening(now);
  in.commands = true;
  return in;
}

// Brings a commanded session online and lets the broker answer both
// SUBSCRIBE packets: `screen` for id 1, `commands` for id 2.
uint32_t bringCommanded(MqttSession& s, FakePort& port, uint8_t screen, uint8_t commands) {
  run(s, port, commanded(1000), 1000, 20);
  port.say({0x20, 2, 0, 0});
  run(s, port, commanded(1000), 1030, 200);
  port.say({0x90, 3, 0, 1, screen});
  port.say({0x90, 3, 0, 2, commands});
  run(s, port, commanded(1000), 1240, 20);
  return 1270;
}

int testCommandSubscribe() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  bringCommanded(s, port, 0, 0);
  const int at = port.subscribeAt();
  const bool two = at == 2 && port.sent.size() > 4 && uint8_t(port.sent[3][0]) == kMqttSubscribe;
  failed += check("commands on: two SUBSCRIBE packets, ids 1 and 2",
                  two && port.sent[2][3] == 1 && port.sent[3][3] == 2 &&
                  port.sent[3].find(kCommands) != std::string::npos);
  uint8_t expected[128];
  size_t n = mqttSubscribePacket(kListen, 1, expected, sizeof(expected));
  failed += check("screen SUBSCRIBE exact bytes", two &&
                  port.sent[2] == std::string(reinterpret_cast<char*>(expected), n));
  n = mqttSubscribePacket(kCommands, 2, expected, sizeof(expected));
  failed += check("command SUBSCRIBE exact bytes", two &&
                  port.sent[3] == std::string(reinterpret_cast<char*>(expected), n));
  bool all = true;
  for (size_t len = 1; len <= kMqttListenTopicMax; ++len) {
    std::string name(len, 'x');
    MqttInputs in = listening(1000);
    in.listen = name.c_str();
    MqttSession session;
    FakePort p;
    run(session, p, in, 1000, 20);
    p.say({0x20, 2, 0, 0});
    run(session, p, in, 1030, 200);
    n = mqttSubscribePacket(name.c_str(), 1, expected, sizeof(expected));
    all = all && p.subscribeAt() == 2 &&
          p.sent[2] == std::string(reinterpret_cast<char*>(expected), n);
  }
  failed += check("screen SUBSCRIBE exact bytes for every topic length", all);
  failed += check("both SUBACKs: both topics listened",
                  s.listen(MqttTopicKind::Screen) == MqttListen::On &&
                  s.listen(MqttTopicKind::Commands) == MqttListen::On);
  bool controls = true;   // commands on: the controls are announced in full
  for (size_t i = kMqttSensorCount; i < kMqttDiscoveryCount; ++i)
    controls = controls && port.published(4 + i, "\"cmd_t\":\"~/set\"");
  failed += check("commands on: the controls are announced", controls);
  MqttSession r;
  FakePort rp;
  bringCommanded(r, rp, 0, 0x80);
  failed += check("commands refused by the broker: screen still listened, online",
                  r.listen(MqttTopicKind::Commands) == MqttListen::Refused &&
                  r.listen(MqttTopicKind::Screen) == MqttListen::On && rp.up);
  MqttSession c;
  FakePort cp;
  MqttInputs only = healthy(1000);
  only.commands = true;
  run(c, cp, only, 1000, 20);
  cp.say({0x20, 2, 0, 0});
  run(c, cp, only, 1030, 200);
  cp.say({0x90, 3, 0, 2, 0});
  run(c, cp, only, 1240, 20);
  failed += check("commands only: one SUBSCRIBE (id 2), screen off",
                  cp.subscribeAt() == 2 && cp.sent[2][3] == 2 &&
                  c.listen(MqttTopicKind::Commands) == MqttListen::On &&
                  c.listen(MqttTopicKind::Screen) == MqttListen::Off);
  return failed;
}

int testCommandMessages() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  const uint32_t t = bringCommanded(s, port, 0, 0);
  port.say(incoming(kCommands, "{\"brightness\":40}"));
  port.say(incoming(kListen, "{\"title\":\"UPS\"}"));
  run(s, port, commanded(0), t, 20);
  failed += check("each message goes to the port with its topic",
                  port.kinds.size() == 2 && port.kinds[0] == MqttTopicKind::Commands &&
                  port.kinds[1] == MqttTopicKind::Screen &&
                  s.heard(MqttTopicKind::Commands) == 1 && s.heard(MqttTopicKind::Screen) == 1);
  port.say(incoming(kCommands, "{\"brightness\":0}", 1));
  run(s, port, commanded(0), t + 30, 20);
  failed += check("retained command is never carried out",
                  port.messages.size() == 2 &&
                  s.lastHeard(MqttTopicKind::Commands) == MqttHeard::Retained);
  port.refuse = 128;
  port.say(incoming(kCommands, "{\"reboot\":1}"));
  run(s, port, commanded(0), t + 60, 20);
  failed += check("refused command: its reason kept apart from the screen",
                  s.refusal(MqttTopicKind::Commands) == 128 && s.refusal(MqttTopicKind::Screen) == 0 &&
                  s.lastHeard(MqttTopicKind::Screen) == MqttHeard::Taken && port.up);
  return failed;
}

int testCommandSubAckMissing() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  run(s, port, commanded(1000), 1000, 20);
  port.say({0x20, 2, 0, 0});
  run(s, port, commanded(1000), 1030, 200);
  port.say({0x90, 3, 0, 1, 0});   // only the screen is answered
  run(s, port, commanded(1000), 1240, 11000);
  failed += check("no SUBACK for the commands within 10 s: connection closed",
                  !port.up && s.problem() == MqttProblem::NoAnswer);
  return failed;
}

// The "Home server" topic is "<base>/set" too: commands are not taken,
// so a value text never runs as a command and a command never goes to
// the screen (review of PR 155).
int testCommandTopicClash() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  MqttInputs in = commanded(1000);
  in.listen = kCommands;
  run(s, port, in, 1000, 20);
  port.say({0x20, 2, 0, 0});
  run(s, port, in, 1030, 200);
  port.say({0x90, 3, 0, 1, 0});
  run(s, port, in, 1240, 20);
  int subscribes = 0;
  for (const std::string& p : port.sent) subscribes += uint8_t(p[0]) == kMqttSubscribe;
  failed += check("same topic for screen and commands: one SUBSCRIBE (screen)",
                  subscribes == 1 && port.sent[2][3] == 1 &&
                  s.listen(MqttTopicKind::Screen) == MqttListen::On &&
                  s.listen(MqttTopicKind::Commands) == MqttListen::Clash);
  bool removed = true;   // the controls are removed, not announced
  for (size_t i = kMqttSensorCount; i < kMqttDiscoveryCount; ++i)
    removed = removed && port.retained(3 + i) && !port.published(3 + i, "cmd_t");
  failed += check("same topic: the controls are not announced", removed);
  port.say(incoming(kCommands, "{\"brightness\":40}"));
  run(s, port, in, 1270, 20);
  failed += check("same topic: a message goes to the screen only",
                  port.kinds.size() == 1 && port.kinds[0] == MqttTopicKind::Screen &&
                  s.heard(MqttTopicKind::Commands) == 0 && port.up);
  return failed;
}

int testClockWrap() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  const uint32_t nearWrap = 0xFFFFFFFFu - 20000;   // millis() wraps after 49 days
  port.pongs = true;
  bringOnline(s, port, nearWrap);
  const size_t before = port.sent.size();
  run(s, port, healthy(0), nearWrap + 300, 61000);
  int states = 0, pings = 0;
  for (size_t i = before; i < port.sent.size(); ++i) {
    if (port.published(i, "/state")) ++states;
    if (uint8_t(port.sent[i][0]) == kMqttPingReq) ++pings;
  }
  failed += check("across the wrap of the clock: one state, one ping, still online",
                  states == 1 && pings == 1 && port.up);
  return failed;
}

// Runs the session once a second from `from` until it opens a connection
// or `limitMs` pass. Returns the milliseconds waited.
uint32_t msUntilOpen(MqttSession& s, FakePort& port, uint32_t from, uint32_t limitMs) {
  const int opens = port.opens;
  uint32_t waited = 0;
  for (; waited <= limitMs && port.opens == opens; waited += 1000) {
    MqttInputs in = healthy(from + waited);
    s.service(in, port);
  }
  return waited - 1000;
}

// Starves the alert checks for one call at `now`, as when a check was not
// sent for lack of memory.
void starve(MqttSession& s, FakePort& port, uint32_t now) {
  MqttInputs in = healthy(now);
  in.alertsStarved = true;
  s.service(in, port);
}

int testAlertsFirst() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  MqttInputs in = healthy(1000);
  in.alertsStarved = true;
  run(s, port, in, 1000, 60000);
  failed += check("alert checks short of memory: no connection opened",
                  port.opens == 0 && s.link() == MqttLink::Waiting);
  port.accepts = true;
  run(s, port, healthy(62000), 62000, 200);
  failed += check("memory back: the connection opens", s.link() == MqttLink::Online);
  const int closes = port.closes;
  starve(s, port, 70000);
  failed += check("short again: the open connection is closed at once",
                  !port.up && port.closes == closes + 1 && s.problem() == MqttProblem::AlertMemory);
  // Each close in a row doubles the wait: 5, 10, 20, 40, then 60 minutes.
  const uint32_t minute = 60000;
  const uint32_t expected[] = {5, 10, 20, 40, 60, 60};
  uint32_t now = 70000;
  bool doubling = true;
  for (uint32_t want : expected) {
    const uint32_t waited = msUntilOpen(s, port, now + 1000, 2 * 60 * minute);
    doubling = doubling && waited + 1000 >= want * minute && waited <= want * minute;
    now += 1000 + waited;
    starve(s, port, now);
  }
  failed += check("waits after closes in a row: 5, 10, 20, 40, 60, 60 minutes", doubling);
  return failed;
}

int blockQuestions = 0;   // how often the largest free piece was looked for

// Inputs after a skipped alert check that was only a short moment: checks
// succeed again and there is memory to spare.
MqttInputs recovered(uint32_t now) {
  MqttInputs in = healthy(now);
  in.returnHeap = in.heap;
  in.returnBlock = 11520;
  in.block = [] { return blockQuestions++, uint32_t(11520); };
  in.alertsGood = kMqttEarlyGoodChecks;
  return in;
}

// Time from `from` until a connection is opened with the inputs `make`
// gives, or `limitMs` when none is.
template <class Make>
uint32_t msUntilOpenWith(MqttSession& s, FakePort& port, uint32_t from, uint32_t limitMs, Make make) {
  const int opens = port.opens;
  for (uint32_t waited = 0; waited < limitMs; waited += 1000) {
    s.service(make(from + waited), port);
    if (port.opens != opens) return waited;
  }
  return limitMs;
}

// Starts a session that is online at `now` and then closed for an alert check.
void onlineThenStarved(MqttSession& s, FakePort& port, uint32_t now) {
  port.accepts = true;
  run(s, port, healthy(now), now, 200);
  starve(s, port, now + 1000);
}

// A panel whose alert checks run by the rules of the firmware
// (alertRetryDelay(), AlertSkip) next to the MQTT session, as MiniClient
// and MiniMqtt.cpp join them. `errors` gives the outcome of the checks one
// after another; when they run out every check is good.
struct AlertPanel {
  MqttSession session;
  FakePort port;
  AlertRetry retry;
  AlertSkip skip;
  uint32_t now = 1000, checkAt = 1000;
  std::deque<const char*> errors;

  AlertPanel() { port.accepts = true; }
  void placeChanged() {
    retry = AlertRetry{};
    skip.placeChanged();
    checkAt = now;
  }
  // One pass of the main loop, then half a second goes by.
  void pass() {
    if (int32_t(now - checkAt) >= 0) {
      const char* error = errors.empty() ? "" : errors.front();
      if (!errors.empty()) errors.pop_front();
      skip.finish(now, error, 28500, 25000);
      checkAt = now + alertRetryDelay(error[0] ? 0 : 200, error, retry);
    }
    MqttInputs in = recovered(now);
    in.alertsStarved = retry.skips > 0;
    in.alertsGood = skip.goodSince;
    session.service(in, port);
    now += 500;
  }
  void passFor(uint32_t ms) { for (uint32_t end = now + ms; now != end;) pass(); }
  // Seconds until the connection is opened again, at most `limit`.
  uint32_t secondsUntilOpen(uint32_t limit) {
    const int opens = port.opens;
    const uint32_t from = now;
    while (port.opens == opens && now - from < limit * 1000) pass();
    return (now - from) / 1000;
  }
};

int testAlertChecksAndMqtt() {
  int failed = 0;
  const char* skipped = "TLS heap before trust";
  {
    AlertPanel p;
    p.passFor(60000);
    p.errors = {skipped};
    while (p.port.up) p.pass();
    const uint32_t back = p.secondsUntilOpen(400);
    failed += check("one skipped check, good retry: MQTT back in about 30 s", back >= 29 && back <= 31);
    failed += check("... and the record holds the time to the good retry", p.skip.goodAfterMs == 3000);
  }
  {
    AlertPanel p;
    p.passFor(60000);
    p.errors = {skipped, skipped, skipped, skipped};
    while (p.port.up) p.pass();
    // Three more skips 3 s apart, then checks 10 s apart: the third good one after 32 s.
    const uint32_t back = p.secondsUntilOpen(400);
    failed += check("skips in a row: three good checks after the last one", back >= 31 && back <= 33);
  }
  {
    AlertPanel p;
    p.passFor(60000);
    p.errors = {skipped, "", "", "connect", "", "connect", "", "connect"};
    while (p.port.up) p.pass();
    const int opens = p.port.opens;
    while (!p.errors.empty()) p.pass();
    failed += check("failed checks in between: not back yet", p.port.opens == opens && !p.port.up);
    p.secondsUntilOpen(400);
    failed += check("... back after three good ones", p.port.up && p.skip.goodSince == 3);
  }
  {
    AlertPanel p;
    p.passFor(60000);
    p.errors = {skipped};
    while (p.port.up) p.pass();
    p.passFor(20000);
    p.placeChanged();
    const uint32_t back = p.secondsUntilOpen(400);
    failed += check("region changed: good checks of the old one do not count",
                    back >= 20 && p.skip.goodSince == 3);
  }
  {
    AlertPanel p;
    p.passFor(60000);
    p.errors = {skipped};
    while (p.port.up) p.pass();
    p.secondsUntilOpen(400);
    p.passFor(60000);
    p.errors = {skipped};
    while (p.port.up) p.pass();
    const uint32_t back = p.secondsUntilOpen(1000);
    failed += check("skipped again a minute later: MQTT back in about 2 minutes, not 10",
                    back >= 119 && back <= 125);
  }
  {
    AlertPanel p;
    p.passFor(60000);
    p.errors = {skipped};
    while (p.port.up) p.pass();
    p.secondsUntilOpen(400);
    p.passFor(60000);
    p.errors = {skipped, "", "", "", "", "", "", skipped};
    while (p.port.up) p.pass();
    const int opens = p.port.opens;
    while (!p.errors.empty()) p.pass();
    const uint32_t back = p.secondsUntilOpen(1000);
    failed += check("a check skipped during the second wait: the proof starts again",
                    p.port.opens == opens + 1 && back >= 110 && back <= 125);
  }
  return failed;
}

// Closes the connection again and again for an alert check, right after it
// was opened. True when each wait lasts as long as `expected` says.
bool earlyWaitsAre(MqttSession& s, FakePort& port, const uint32_t* expected, int count) {
  uint32_t now = 1000;
  onlineThenStarved(s, port, now);
  now += 1000;
  for (int i = 0; i < count; ++i) {
    const uint32_t waited = msUntilOpenWith(s, port, now, kMqttYieldMaxMs + 5000, [](uint32_t at) {
      MqttInputs in = recovered(at);
      in.alertsGood = 255;
      return in;
    });
    if (waited != expected[i]) return false;
    now += waited;
    starve(s, port, now);
  }
  return true;
}

// The wait after the second close in a row, with the inputs `make` gives.
template <class Make>
uint32_t secondWait(Make make) {
  MqttSession s;
  FakePort port;
  onlineThenStarved(s, port, 1000);
  const uint32_t now = 2000 + msUntilOpenWith(s, port, 2000, kMqttYieldMs, recovered);
  starve(s, port, now);
  return msUntilOpenWith(s, port, now, 2 * kMqttYieldMs + 5000, make);
}

// The second wait ends early only with the longer proof and enough memory.
int testLaterReturnNeedsProof() {
  int failed = 0;
  const uint8_t enough = 4 * kMqttEarlyGoodChecks;
  failed += check("second close, 11 good checks: the full 10 minutes",
                  secondWait([](uint32_t now) {
                    MqttInputs in = recovered(now);
                    in.alertsGood = enough - 1;
                    return in;
                  }) == 2 * kMqttYieldMs);
  failed += check("second close, too little free memory: the full 10 minutes",
                  secondWait([](uint32_t now) {
                    MqttInputs in = recovered(now);
                    in.alertsGood = enough;
                    in.returnHeap = in.heap + 1;
                    return in;
                  }) == 2 * kMqttYieldMs);
  failed += check("second close, memory in small pieces: the full 10 minutes",
                  secondWait([](uint32_t now) {
                    MqttInputs in = recovered(now);
                    in.alertsGood = enough;
                    in.block = [] { return uint32_t(11519); };
                    return in;
                  }) == 2 * kMqttYieldMs);
  failed += check("second close, 12 good checks and memory: back after 2 minutes",
                  secondWait([](uint32_t now) {
                    MqttInputs in = recovered(now);
                    in.alertsGood = enough;
                    return in;
                  }) == 4 * kMqttEarlyMinMs);
  return failed;
}

int testEarlyReturn() {
  int failed = 0;
  {
    MqttSession s;
    FakePort port;
    onlineThenStarved(s, port, 1000);
    const uint32_t waited = msUntilOpenWith(s, port, 2000, kMqttYieldMs, recovered);
    failed += check("checks good and memory free: MQTT is back after 30 s, not 5 minutes",
                    waited == kMqttEarlyMinMs);
  }
  {
    // Every close soon after the one before asks for four times the proof.
    const uint32_t minute = 60000;
    const uint32_t expected[] = {minute / 2, 2 * minute, 8 * minute, 32 * minute,
                                 60 * minute, 60 * minute};
    MqttSession s;
    FakePort port;
    failed += check("closes in a row, memory free each time: back after 0.5, 2, 8, 32, 60, 60 minutes",
                    earlyWaitsAre(s, port, expected, 6));
  }
  failed += testLaterReturnNeedsProof();
  failed += testResendPace();
  failed += testPingAnswerWhileBusy();
  {
    MqttSession s;
    FakePort port;
    onlineThenStarved(s, port, 1000);
    blockQuestions = 0;
    msUntilOpenWith(s, port, 2000, kMqttEarlyMinMs - 1000, recovered);
    const bool none = blockQuestions == 0;
    msUntilOpenWith(s, port, 1000 + kMqttEarlyMinMs, 5000, recovered);
    failed += check("the largest free piece is looked for once, at the return",
                    none && blockQuestions == 1);
  }
  {
    MqttSession s;
    FakePort port;
    onlineThenStarved(s, port, 1000);
    const uint32_t waited = msUntilOpenWith(s, port, 2000, kMqttYieldMs + 5000, [](uint32_t now) {
      MqttInputs in = recovered(now);
      in.alertsGood = kMqttEarlyGoodChecks - 1;
      return in;
    });
    failed += check("too few good alert checks: the full wait", waited == kMqttYieldMs);
  }
  {
    MqttSession s;
    FakePort port;
    onlineThenStarved(s, port, 1000);
    const uint32_t waited = msUntilOpenWith(s, port, 2000, kMqttYieldMs + 5000, [](uint32_t now) {
      MqttInputs in = recovered(now);
      in.returnHeap = in.heap + 1;
      return in;
    });
    failed += check("too little free memory: the full wait", waited == kMqttYieldMs);
  }
  {
    MqttSession s;
    FakePort port;
    onlineThenStarved(s, port, 1000);
    const uint32_t waited = msUntilOpenWith(s, port, 2000, kMqttYieldMs + 5000, [](uint32_t now) {
      MqttInputs in = recovered(now);
      in.block = [] { return uint32_t(11519); };
      return in;
    });
    failed += check("enough memory, but in small pieces: the full wait", waited == kMqttYieldMs);
  }
  {
    // The clock wraps around during the wait.
    MqttSession s;
    FakePort port;
    const uint32_t start = 0u - 10000u;
    onlineThenStarved(s, port, start);
    failed += check("across the wrap of the clock: back after 30 s",
                    msUntilOpenWith(s, port, start + 1000, kMqttYieldMs, recovered) == kMqttEarlyMinMs);
  }
  {
    // Online for long enough: the earlier close is forgotten.
    MqttSession s;
    FakePort port;
    onlineThenStarved(s, port, 1000);
    msUntilOpenWith(s, port, 2000, kMqttYieldMs, recovered);
    run(s, port, recovered(40000), 40000, 200);
    const uint32_t later = 40000 + kMqttYieldResetMs + 60000;
    starve(s, port, later);
    failed += check("half an hour online in between: an early return is possible again",
                    msUntilOpenWith(s, port, later, kMqttYieldMs, recovered) == kMqttEarlyMinMs);
  }
  {
    // Another failure keeps its own wait.
    MqttSession s;
    FakePort port;
    port.accepts = false;
    s.service(recovered(1000), port);
    s.service(recovered(1000), port);
    const int opens = port.opens;
    s.service(recovered(1500), port);
    failed += check("no early return after another kind of failure", port.opens == opens);
  }
  return failed;
}

int testAlertsFirstReset() {
  int failed = 0;
  MqttSession s;
  FakePort port;
  port.accepts = port.pongs = true;
  run(s, port, healthy(1000), 1000, 200);
  starve(s, port, 2000);
  uint32_t now = 2000 + 1000 + msUntilOpen(s, port, 3000, 3600000);
  starve(s, port, now);   // second close in a row: 10 minutes
  now += 1000 + msUntilOpen(s, port, now + 1000, 3600000);
  run(s, port, healthy(now), now, 1800000);   // 30 minutes online
  now += 1800010;
  starve(s, port, now);
  const uint32_t waited = msUntilOpen(s, port, now + 1000, 3600000);
  failed += check("after 30 minutes online the wait starts at 5 minutes again",
                  waited + 1000 >= 300000 && waited <= 300000);
  return failed;
}
/** The network client below the port, as MqttUnread uses it. */
struct FakeClient {
  std::deque<uint8_t>& bytes;
  int asked = 0;            // calls of available()
  int failNext = 0;         // so many reads fail although bytes are there
  int available() { ++asked; return int(bytes.size()); }
  int read() {
    if (failNext) { --failNext; return -1; }
    if (bytes.empty()) return -1;
    const uint8_t b = bytes.front();
    bytes.pop_front();
    return b;
  }
};

/** Reads like the port of the ESP32 boards. `call()` is one service call. */
class UnreadPort final : public FakePort {
 public:
  FakeClient client{incoming};
  MqttUnread unread;
  int read() override { return up ? unread.read(client) : -1; }
  void close() override { unread.forget(); FakePort::close(); }
  void call(MqttSession& s, uint32_t now) {
    unread = MqttUnread();   // the port object is made anew for every call
    s.service(listening(now), *this);
  }
};

// A long message arrives whole, with one question for each batch of bytes.
int testUnreadMessage(size_t piece, int mostAsked) {
  MqttSession s;
  UnreadPort port;
  uint32_t t = bringListening(s, port);
  port.client.asked = 0;
  const std::string text(400, 't');
  std::vector<uint8_t> all = incoming(kListen, text);
  const std::vector<uint8_t> second = incoming(kListen, "second");
  all.insert(all.end(), second.begin(), second.end());   // back to back
  size_t most = 0;
  for (size_t at = 0; at < all.size() || !port.incoming.empty(); t += 10) {
    const size_t end = at + piece < all.size() ? at + piece : all.size();
    port.say(std::vector<uint8_t>(all.begin() + at, all.begin() + end));
    at = end;
    const size_t before = port.incoming.size();
    port.call(s, t);
    if (before - port.incoming.size() > most) most = before - port.incoming.size();
  }
  std::printf("  pieces of %zu bytes: asked %d times for %zu bytes\n", piece, port.client.asked,
              all.size());
  return check("both messages arrive unchanged and in order", port.messages.size() == 2 &&
               port.messages[0] == text && port.messages[1] == "second") +
         check("the network is asked once for each batch", port.client.asked <= mostAsked) +
         check("no call reads more than one batch", most <= size_t(kMqttReadBatch));
}

int testUnread() {
  int failed = testUnreadMessage(1000, 10) + testUnreadMessage(7, 160) + testUnreadMessage(1, 1000);
  {
    // Bytes are reported, but the read fails: the next call gets them.
    std::deque<uint8_t> bytes = {1, 2};
    FakeClient client{bytes};
    client.failNext = 1;
    MqttUnread unread;
    failed += check("a failed read gives no byte", unread.read(client) == -1);
    failed += check("and the network is asked again", unread.read(client) == 1 && client.asked == 2);
    failed += check("the known second byte needs no question", unread.read(client) == 2 && client.asked == 2);
    failed += check("nothing more: -1", unread.read(client) == -1 && client.asked == 3);
    bytes = {3, 4};
    failed += check("new bytes are found", unread.read(client) == 3 && client.asked == 4);
    unread.forget();   // closed; the next connection has nothing to read
    std::deque<uint8_t> none;
    FakeClient next{none};
    failed += check("a closed connection leaves nothing behind", unread.read(next) == -1 && next.asked == 1);
  }
  {
    // Rubbish in the middle of a batch closes the line; the rest is dropped.
    MqttSession s;
    UnreadPort port;
    const uint32_t t = bringListening(s, port);
    port.say({0x20, 2, 0, 0});   // a second CONNACK is not allowed
    port.say(incoming(kListen, "late"));
    port.call(s, t);
    failed += check("closed inside a batch: nothing after it is taken",
                    !port.up && port.messages.empty() && s.problem() == MqttProblem::BadAnswer);
    port.accepts = true;
    for (uint32_t later = t + 10; later < t + 120000 && !port.up; later += 10) port.call(s, later);
    failed += check("the next connection works", port.up);
  }
  return failed;
}
}  // namespace

int main() {
  int failed = testLongestConnect() + testHappyPath() + testAlertWindow() + testBrokerFailures() + testOnlineFailures() +
               testPanelState() + testSettingsChange() + testShortMemory() + testMessageDoesNotFit() +
               testClockWrap() + testSubscribe() + testMessages() + testMessageLimits() +
               testListenReconnect() + testAlertChecksAndMqtt() + testEarlyReturn() + testListenAfterYield() + testSubAckRules() +
               testMissingSubAck() + testCommandSubscribe() + testCommandMessages() +
               testCommandSubAckMissing() + testCommandTopicClash() +
               testAlertsFirst() + testAlertsFirstReset() + testUnread();
  std::printf("%s: %d failed\n", failed ? "FAIL" : "PASS", failed);
  return failed ? 1 : 0;
}
