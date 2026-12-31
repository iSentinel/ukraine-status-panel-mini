// The owner's own alert server next to the panel's own alert checks. The real
// connection code (src/MiniAlertRelay.cpp, cut out into relay_code.inc) runs
// with a made-up network line. Included by alert_cases.cpp only.
#pragma once
#include <new>
#include <vector>

#include "DigestAuth.h"
#include "MiniRelaySettings.h"
#include "WifiReserve.h"
#include "ref_crypto.h"

/** What the made-up server at home does. */
enum class Home { NotSetUp, Clear, Alert, Unsure, Silent, HangsUp, Unreachable };
Home home = Home::NotSetUp;
unsigned homeCalls = 0;       // how often the panel tried to connect
int openLines = 0;            // connections that were not given back
bool largeBody = false;        // the web page takes in a large request
HostEsp ESP;
bool webPortalTakingLargeBody() { return largeBody; }

struct IPAddress {
  bool fromString(const char*) { return true; }
};
struct Sha256Stream : refcrypto::Sha256 {};
constexpr char kHomeKey[] = "0123456789abcdefghijklmnopqrstuv";

/** The line to the server: it sends one signed message every 5 seconds. */
class NetClient {
 public:
  NetClient() { ++openLines; }
  ~NetClient() { --openLines; }
  void setTimeout(uint32_t ms) { timeout_ = ms; }
  bool connect(const IPAddress&, uint16_t) {
    ++homeCalls;
    if (home != Home::Unreachable) return true;
    hostMillis += timeout_;   // the panel stands still for this long
    return false;
  }
  size_t write(const uint8_t* bytes, size_t size) {
    request_.assign(reinterpret_cast<const char*>(bytes), size);
    return size;
  }
  int available() {
    if (left_.empty() && home <= Home::Unsure && millis() - sentAt_ >= 5000) makeMessage();
    return int(left_.size());
  }
  int read(uint8_t* out, size_t size) {
    memcpy(out, left_.data(), size);
    left_.erase(0, size);
    return int(size);
  }
  bool connected() { return home != Home::HangsUp; }
  void abort() {}

 private:
  void makeMessage() {
    static uint64_t number = 0;   // each message is newer than the last
    const uint64_t sent = uint64_t(time(nullptr)) * 1000 + ++number;
    std::string body = "USPA";
    body += char(uspmini::kRelayVersion);
    body += char(home == Home::Clear ? 0 : home == Home::Alert ? 2 : 3);
    body.append(2, 0);
    for (int shift = 56; shift >= 0; shift -= 8) body += char(sent >> shift);
    const std::string text = request_ + body;
    uint8_t tag[uspmini::kRelayTagLen];
    Sha256Stream sha;
    digestauth::hmac16Sha256(sha, reinterpret_cast<const uint8_t*>(kHomeKey),
                             reinterpret_cast<const uint8_t*>(text.data()), text.size(), tag);
    left_ = body + std::string(reinterpret_cast<const char*>(tag), sizeof(tag));
    sentAt_ = millis();
  }
  std::string request_, left_;
  uint32_t timeout_ = 0;
  uint32_t sentAt_ = uint32_t(millis() - 5000);
};

namespace uspmini {
MiniClient miniClient;
#include "relay_code.inc"

namespace {
/** Everything about one own alert check that the server must not change. */
struct OwnCheck {
  uint32_t at;                       // time since the start of the run
  std::string url, trust;
  uint32_t delay, lateMax;           // the pause after it, the longest delay
  Alert state;                       // what the own checks alone say
  LinkState link;
  unsigned missed, times, joins, asked;
  bool operator==(const OwnCheck& b) const {
    return at == b.at && url == b.url && trust == b.trust && delay == b.delay &&
           lateMax == b.lateMax && state == b.state && link == b.link &&
           missed == b.missed && times == b.times && joins == b.joins && asked == b.asked;
  }
};

/** Start again with a new panel that watches `place`. */
void newPanel(uint16_t place) {
  relayService(nullptr);
  miniClient.~MiniClient();
  new (&miniClient) MiniClient;
  miniClient.setAlertRegion(place);
  g_linkWatch = LinkWatch();
  rejoin = Rejoin::Accepted;
  rejoins = homeCalls = 0;
}

RelaySettings homeSettings() {
  RelaySettings settings;
  settings.enabled = true;
  settings.revision = 1;
  strcpy(settings.host, "192.168.1.10");
  strcpy(settings.key, kHomeKey);
  return settings;
}

/** One turn of the main loop; true when an own alert check ran. */
bool turn(const RelaySettings* settings) {
  relayService(settings);
  const uint32_t now = millis();
  MiniClient& client = miniClient;
  const bool ready = !client.regionalMode() || client.source_.ready(now);
  if (!ready || !alertCheckDue(true, client.alertTried_, now, client.alertAt_, client.alertDelay_))
    return false;
  client.serviceAlertCheck(now);
  return true;
}

/** Half an hour: good and lost answers, and none at all from minute 5 to 20; `seen`: the screen had an alert. */
std::vector<OwnCheck> manyChecks(uint16_t place, Home server, bool& seen) {
  constexpr uint32_t kTurnMs = 50, kRunMs = 1800000;
  constexpr uint32_t kSilentFrom = 300000, kSilentTo = 1200000;
  const Answer kAnswers[] = {kGood, kGood, kLost, kLost, kLost, kNoMemory, kGood, kUntrusted};
  home = server;
  newPanel(place);
  const RelaySettings settings = homeSettings();
  const uint32_t start = millis();
  std::vector<OwnCheck> checks;
  seen = false;
  for (; millis() - start < kRunMs; hostMillis += kTurnMs) {
    answer = kAnswers[checks.size() % (sizeof(kAnswers) / sizeof(kAnswers[0]))];
    const uint32_t at = millis() - start;
    if (at >= kSilentFrom && at < kSilentTo) answer = kLost;
    if (turn(server == Home::NotSetUp ? nullptr : &settings)) {
      const MiniClient& c = miniClient;
      checks.push_back({at, usedUrl, usedTrust, c.alertDelay_, c.alertLateMaxMs_, c.ownAlert(),
                        g_linkWatch.state(millis()), g_linkWatch.last().checks,
                        g_linkWatch.times(), g_linkWatch.joins(), rejoins});
    }
    seen = seen || miniClient.alert() == Alert::Active;
  }
  return checks;
}

// Whatever the own server does, the panel's checks run at the same times,
// ask the same addresses, and the count of unanswered checks is the same.
void testRelayLeavesTheChecks(uint16_t place) {
  bool seen = false;
  const std::vector<OwnCheck> alone = manyChecks(place, Home::NotSetUp, seen);
  assert(alone.size() > 30 && !seen && !homeCalls);
  assert(alone.back().times > 0 && alone.back().joins > 0);   // there were bad times
  for (const Home server : {Home::Clear, Home::Alert, Home::Unsure, Home::Silent,
                            Home::HangsUp, Home::Unreachable}) {
    assert(manyChecks(place, server, seen) == alone);
    assert(homeCalls > 0 && seen == (server == Home::Alert));
  }
  newPanel(place);
  assert(!openLines);
}

// The own checks come first: with an alert check near, with a large body on
// its way or with too little memory the panel does not connect, and an open
// connection is closed when memory gets short.
void testRelayGivesWay() {
  home = Home::Clear;
  newPanel(kRegion);
  const RelaySettings settings = homeSettings();
  check(miniClient, kGood);
  hostMillis += miniClient.alertDelay_ - 200;
  relayService(&settings);
  assert(!homeCalls);
  check(miniClient, kGood);
  largeBody = true;
  relayService(&settings);
  largeBody = false;
  ESP.freeHeap = kOpenHeap - 1;
  relayService(&settings);
  assert(!homeCalls && !openLines);
  ESP.freeHeap = kOpenHeap;
  relayService(&settings);
  assert(homeCalls == 1 && openLines == 1 && relayOnline());
  ESP.freeHeap = kDropHeap - 1;
  relayService(&settings);
  assert(!openLines && relayProblem(&settings) == RelayProblem::Memory);
  ESP.freeHeap = 40000;
  relayService(nullptr);
  assert(!live && !miniClient.relay_ && relayProblem(nullptr) == RelayProblem::Setup);
}
}  // namespace
}  // namespace uspmini
