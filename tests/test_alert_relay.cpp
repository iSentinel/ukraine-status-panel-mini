// Tries the panel's side of the alert relay (src/MiniAlertRelay.h) and its
// settings (src/MiniRelaySettings.h) on a computer with a made-up relay.
//
//   1. the bytes of a request and a signed frame: the same example as in
//      tests/test_alert_relay.py, which checks the server;
//   2. a frame that was changed, sent again, is about another place or has
//      a wrong time is refused and closes the connection;
//   3. frames in pieces, several frames at once (an alert is never hidden
//      by what follows it), silence, a closed line, growing pauses,
//      another place, and no connecting while an alert check is near;
//   4. joining both sources: an alert of either is shown, an all-clear
//      never comes from one while the other reports an alert, and without
//      a relay nothing changes;
//   5. the settings: wrong values change nothing, the key never reaches
//      the page; they take memory only once they were entered.
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I src -I tests/host_include -I <ArduinoJson folder>
//     tests/test_alert_relay.cpp -o /tmp/t && /tmp/t
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include "DigestAuth.h"
#include "MiniAlertRelay.h"
#include "MiniRelaySettings.h"
#include "ref_crypto.h"

using namespace uspmini;
using D = RegionalDisplay;

namespace {

int failed = 0;
void expect(const char* what, bool ok) {
  std::printf("%-66s %s\n", what, ok ? "PASS" : "FAIL");
  if (!ok) ++failed;
}

constexpr char kKey[] = "0123456789abcdefghijklmnopqrstuv";
constexpr uint64_t kTimeMs = 1798200000123ULL;
constexpr uint32_t kEpoch = uint32_t(kTimeMs / 1000);

bool signRef(const std::string& text, uint8_t out[16]) {
  refcrypto::Sha256 sha;
  return digestauth::hmac16Sha256(sha, reinterpret_cast<const uint8_t*>(kKey),
                                  reinterpret_cast<const uint8_t*>(text.data()), text.size(), out);
}

std::string hex(const std::string& bytes) {
  std::string out;
  char two[3];
  for (const unsigned char c : bytes) { std::snprintf(two, sizeof(two), "%02x", c); out += two; }
  return out;
}

std::string text(const RelayRequest& r) {
  return std::string(reinterpret_cast<const char*>(r.bytes), r.size);
}

// A frame as the relay makes it.
std::string frame(const RelayRequest& request, uint8_t level, uint64_t timeMs) {
  std::string body("USPA\x01", 5);
  body += char(level);
  body.append(2, '\0');
  for (int shift = 56; shift >= 0; shift -= 8) body += char(timeMs >> shift);
  uint8_t tag[16];
  signRef(text(request) + body, tag);
  return body + std::string(reinterpret_cast<char*>(tag), sizeof(tag));
}

struct FakePort final : RelayPort {
  bool answers = true, line = false;
  int opens = 0;
  std::string in, asked;
  size_t piece = 1000;   // at most this many bytes per read
  bool open(const RelayRequest& request) override {
    ++opens;
    asked = text(request);
    in.clear();
    return line = answers;
  }
  size_t read(uint8_t* out, size_t capacity) override {
    const size_t n = std::min({capacity, in.size(), piece});
    std::memcpy(out, in.data(), n);
    in.erase(0, n);
    return n;
  }
  bool connected() override { return line; }
  void close() override { line = false; in.clear(); }
  bool sign(const uint8_t* data, size_t size, uint8_t out[16]) override {
    return signRef(std::string(reinterpret_cast<const char*>(data), size), out);
  }
};

// A panel with an open connection for one place.
struct Panel {
  FakePort port;
  RelaySession session;
  RelayRequest place{14, "бучанський"};
  RegionalEvidence level = RegionalEvidence::Unknown;
  bool step(uint32_t now, uint32_t epoch = kEpoch, bool fits = true) {
    return session.service(now, epoch, fits, place, port, level);
  }
};

void bytes() {
  const RelayRequest request(14, "бучанськ");
  expect("request bytes", hex(text(request)) == "555350480110000ed0b1d183d187d0b0d0bdd181d18cd0ba");
  expect("frame bytes and signature", hex(frame(request, 2, kTimeMs)) ==
         "5553504101020000000001a2ad127e7b4437cec79196a39913dc04178f9c0bd0");
  const std::string longest(100, 'x');
  expect("a long district is cut to its room",
         RelayRequest(9, longest.c_str()).size == kRelayRequestMax);
}

void goodFrames() {
  Panel p;
  p.step(0);
  expect("connects and asks for its place", p.port.opens == 1 && p.port.asked == text(p.place));
  const RegionalEvidence levels[] = {RegionalEvidence::Unknown, RegionalEvidence::Warning,
                                     RegionalEvidence::Active};
  bool ok = true;
  for (uint8_t i = 0; i < 3; ++i) {
    p.port.in = frame(p.place, i, kTimeMs + i);
    ok = p.step(10 + i) && p.level == levels[i] && ok;
  }
  expect("no alert, yellow and red are read", ok && p.session.frames() == 3);
  p.port.in = frame(p.place, 3, kTimeMs + 5);
  expect("a relay without data says nothing about the alert",
         !p.step(20) && p.session.problem() == RelayProblem::NoData &&
         p.session.link() == RelayLink::Online);
  p.port.in = frame(p.place, 1, kTimeMs + 6);
  p.port.piece = 20;
  const bool early = p.step(30);
  const bool whole = p.step(31);
  expect("a frame in pieces is put together", !early && whole && p.level == RegionalEvidence::Warning);
}

// Several frames that came while the panel was busy: `first` and then `next`,
// read by the steps that follow. The panel's own source says "no alert" all
// the time. True when the alert is shown and then held for its two minutes.
bool alertSurvives(uint8_t first, const std::string& next) {
  Panel p;
  p.step(0);
  p.port.in = frame(p.place, first, kTimeMs) + next;
  RelayVoice relay;
  bool shown = false;
  for (uint32_t now = 1; now < 5; ++now) {
    if (!p.step(now)) continue;
    relay.note(p.level, now);   // as MiniClient::noteRelay() does
    shown = shown || alertOf(relay.join(D::Clear, now)) == Alert::Active;
  }
  const uint32_t later = 60000;   // the relay is silent since then
  return shown && p.port.in.empty() &&
         alertOf(relay.join(D::Clear, later)) == Alert::StaleActive &&
         relay.join(D::Clear, later * 3) == D::Clear;
}

void severalFrames() {
  const RelayRequest place(14, "бучанський");
  std::string changed = frame(place, 0, kTimeMs + 1);
  changed[5] ^= 1;
  expect("red, then no data", alertSurvives(2, frame(place, 3, kTimeMs + 1)));
  expect("yellow, then no data", alertSurvives(1, frame(place, 3, kTimeMs + 1)));
  expect("red, then no alert", alertSurvives(2, frame(place, 0, kTimeMs + 1)));
  expect("red, then a changed frame", alertSurvives(2, changed));
  expect("red, then a repeated frame", alertSurvives(2, frame(place, 2, kTimeMs)));

  // The relay closes the line after its frames: they still count.
  Panel p;
  p.step(0);
  p.port.in = frame(p.place, 3, kTimeMs) + frame(p.place, 2, kTimeMs + 1);
  p.port.line = false;
  expect("frames before the end of the line count",
         !p.step(1) && p.step(2) && p.level == RegionalEvidence::Active &&
         !p.step(3) && p.session.problem() == RelayProblem::Closed);
}

// One frame on a new connection must be refused for `why`.
void refused(const char* what, const std::string& bad, RelayProblem why, uint32_t epoch = kEpoch) {
  Panel p;
  p.step(0);
  p.port.in = frame(p.place, 2, kTimeMs);
  p.step(1, uint32_t(kTimeMs / 1000));
  p.port.in = bad;
  expect(what, !p.step(2, epoch) && p.session.problem() == why && !p.port.line);
}

void badFrames() {
  const RelayRequest place(14, "бучанський"), other(14, "фастівський");
  const std::string good = frame(place, 0, kTimeMs + 1000);
  int passed = 0;
  for (size_t i = 0; i < good.size(); ++i) {
    std::string bad = good;
    bad[i] = char(bad[i] ^ 1);
    Panel p;
    p.step(0);
    p.port.in = bad;
    passed += p.step(1) || p.session.problem() != RelayProblem::Signature;
  }
  expect("one changed bit anywhere is found", passed == 0);
  // The hash fails (an ESP32 without free memory): a good frame is refused.
  const std::string whole = frame(place, 0, kTimeMs + 1);
  refcrypto::hashFails = true;
  refused("a frame that cannot be checked", whole, RelayProblem::Signature);
  refcrypto::hashFails = false;
  refused("an all-clear for another place", frame(other, 0, kTimeMs + 1), RelayProblem::Signature);
  refused("the same frame again", frame(place, 2, kTimeMs), RelayProblem::Clock);
  refused("an older all-clear sent again", frame(place, 0, kTimeMs - 1), RelayProblem::Clock);
  refused("a frame that is too old", frame(place, 0, kTimeMs + 1), RelayProblem::Clock,
          kEpoch + kRelayClockSec + 1);
  refused("a frame from the future", frame(place, 0, kTimeMs + 60000), RelayProblem::Clock);
  refused("another version of the relay", [&] {
    std::string body = frame(place, 0, kTimeMs + 1).substr(0, 16);
    body[4] = 2;
    uint8_t tag[16];
    signRef(text(place) + body, tag);
    return body + std::string(reinterpret_cast<char*>(tag), 16);
  }(), RelayProblem::Signature);
}

void connection() {
  Panel p;
  p.step(0, kEpoch, false);
  expect("no connecting while an alert check is near", p.port.opens == 0);
  p.port.answers = false;
  uint32_t now = 0, last = 0;
  std::string pauses;
  for (; now < 200000; now += 100) {
    const int before = p.port.opens;
    p.step(now);
    if (p.port.opens == before) continue;
    if (before) pauses += std::to_string((now - last) / 1000) + " ";
    last = now;
  }
  expect("pauses grow to a minute", pauses == "5 10 20 40 60 60 ");
  p.port.answers = true;
  while (!p.port.line) p.step(now += 100);
  p.step(now + RelaySession::kSilentMs - 1);
  const bool patient = p.port.line;
  p.step(now + RelaySession::kSilentMs);
  expect("20 s of silence close the line",
         patient && !p.port.line && p.session.problem() == RelayProblem::Silent);
  while (!p.port.line) p.step(now += 100);
  p.port.in = frame(p.place, 1, kTimeMs);
  p.step(now += 1);
  p.place = RelayRequest(9, "");
  p.step(now += 1);
  expect("another place asks again at once", p.port.line && p.port.asked == text(p.place));
  p.port.line = false;
  p.step(now += 1);
  expect("a closed line is noticed", p.session.problem() == RelayProblem::Closed);
  p.session.stop(p.port);
  expect("switched off", p.session.link() == RelayLink::Off &&
         p.session.problem() == RelayProblem::None);
}

void joining() {
  const D all[] = {D::Unknown, D::ReportedWarning, D::ReportedActive,
                   D::StaleWarning, D::StaleActive, D::Clear};
  bool alone = true, symmetric = true, shown = true;
  for (const D a : all) {
    alone = alone && AlertBlend().join(a, D::Unknown, 1000) == a;
    for (const D b : all) {
      const D both = AlertBlend().join(a, b, 1000);
      symmetric = symmetric && both == AlertBlend().join(b, a, 1000);
      const bool reported = a == D::ReportedActive || b == D::ReportedActive ||
                            a == D::ReportedWarning || b == D::ReportedWarning;
      shown = shown && reported == (alertOf(both) == Alert::Active);
    }
  }
  expect("without a relay nothing changes", alone);
  expect("the order of the sources does not matter", symmetric);
  expect("an alert is shown exactly when one of them reports it", shown);
  expect("red goes before yellow",
         AlertBlend().join(D::ReportedWarning, D::ReportedActive, 0) == D::ReportedActive);

  // The relay reports an alert first and falls silent before the panel's
  // own source knows about it.
  const uint32_t start = UINT32_MAX - 40000;   // over the wrap of millis() too
  AlertBlend blend;
  blend.join(D::Clear, D::ReportedActive, start);
  expect("a lost alert is not cleared by the slower source",
         blend.join(D::Clear, D::StaleActive, start + 31000) == D::StaleActive &&
         blend.join(D::Clear, D::StaleActive, start + AlertBlend::kHoldMs - 1) == D::StaleActive);
  expect("after two minutes its all-clear counts",
         blend.join(D::Clear, D::StaleActive, start + AlertBlend::kHoldMs) == D::Clear);
  const Alert alerts[] = {Alert::Unknown, Alert::Clear, Alert::Active, Alert::StaleActive};
  bool same = true;
  for (const Alert a : alerts) same = same && alertOf(displayOf(a)) == a;
  expect("the Kyiv state survives the way there and back", same);
}

// What the levels of the relay become over time.
void overTime() {
  RelayVoice relay;
  uint32_t now = 0;
  relay.note(RegionalEvidence::Active, now);
  expect("a red level counts at once", relay.state(now) == D::ReportedActive);
  for (now = 5000; now < 60000; now += 5000) relay.note(RegionalEvidence::Unknown, now);
  expect("no all-clear before a whole minute", relay.state(now) == D::StaleActive);
  relay.note(RegionalEvidence::Unknown, now += 5000);
  expect("then the all-clear", relay.state(now) == D::Clear);
  expect("it ends when the relay falls silent", relay.state(now + 30000) == D::Unknown);
}

bool apply(RelaySettings& s, const char* json) {
  JsonDocument doc;
  deserializeJson(doc, json);
  return s.apply(doc.as<JsonVariantConst>());
}

std::string json(const RelaySettings& s, bool secrets) {
  JsonDocument doc;
  s.toJson(doc.to<JsonObject>(), secrets);
  std::string out;
  serializeJson(doc, out);
  return out;
}

void settings() {
  RelaySettings s;
  expect("off by default", !s.enabled && s.port == 8642);
  expect("good settings are taken", apply(s, R"({"enabled":true,"host":"192.168.1.10","port":9000,
    "key":"0123456789abcdefghijklmnopqrstuv"})") && s.enabled && s.port == 9000 && s.revision == 1);
  const std::string stored = json(s, true);
  bool refusedAll = true;
  for (const char* bad : {R"({"host":"relay.local"})", R"({"port":0})", R"({"port":70000})",
                          R"({"enabled":1})", R"({"key":"short"})", R"([])", R"({"host":5})",
                          R"({"port":1,"key":"0123456789abcdefghijklmnopqrst-v"})"})
    refusedAll = refusedAll && !apply(s, bad) && json(s, true) == stored;
  expect("wrong settings change nothing", refusedAll && s.revision == 1);
  expect("an empty key keeps the stored one",
         apply(s, R"({"key":"","port":9000})") && json(s, true) == stored && s.revision == 1);
  expect("the page never gets the key", json(s, false).find(kKey) == std::string::npos &&
         json(s, false).find("\"keySet\":true") != std::string::npos);
  RelaySettings copy;
  expect("a full copy is restored", apply(copy, stored.c_str()) && json(copy, true) == stored);
}

// The stored key goes only on request, and a new key counts more than that.
void removeKey() {
  RelaySettings s;
  apply(s, R"({"enabled":true,"host":"192.168.1.10","key":"0123456789abcdefghijklmnopqrstuv"})");
  const uint16_t before = s.revision;
  expect("a wrong or false removeKey keeps the key",
         !apply(s, R"({"removeKey":1})") && apply(s, R"({"removeKey":false})") && !strcmp(s.key, kKey));
  expect("removeKey deletes the key and switches the relay off",
         apply(s, R"({"enabled":true,"removeKey":true})") && !s.key[0] && !s.enabled && !strcmp(s.host, "192.168.1.10"));
  expect("a second removeKey changes nothing",
         apply(s, R"({"removeKey":true})") && s.revision == before + 1);
  expect("a save without a key does not bring it back",
         apply(s, R"({"enabled":false,"key":""})") && !s.key[0]);
  expect("the export says that there is no key",
         json(s, false).find("\"keySet\":false") != std::string::npos &&
             json(s, true).find("\"key\":\"\"") != std::string::npos);
  expect("a key together with removeKey is stored",
         apply(s, R"({"enabled":true,"key":"0123456789abcdefghijklmnopqrstuv","removeKey":true})") &&
             s.enabled && !strcmp(s.key, kKey));
}

bool boxApply(RelaySettingsBox& box, const char* json) {
  JsonDocument doc;
  deserializeJson(doc, json);
  return box.apply(doc.as<JsonVariantConst>());
}

// A panel without a server of its own keeps no settings for one in memory.
void settingsInMemory() {
  RelaySettingsBox box;
  expect("nothing is kept for a new panel", !box.get() && !box.enabled() &&
         boxApply(box, R"({"enabled":false,"host":"","port":8642,"key":""})") && !box.get());
  expect("wrong settings are not kept", !boxApply(box, R"({"port":0})") && !box.get());
  expect("entered settings are kept", boxApply(box, R"({"enabled":true,"host":"192.168.1.10"})") &&
         box.enabled() && !strcmp(box.get()->host, "192.168.1.10"));
  RelaySettingsBox copy(box);
  expect("a copy is one of its own", box.copiedTo(copy) && copy.get() != box.get() && copy.enabled());
  copy.clear();
  expect("a lost copy is noticed", !box.copiedTo(copy) && !copy.get() && box.enabled());
}

}  // namespace

int main() {
  bytes();
  goodFrames();
  severalFrames();
  badFrames();
  connection();
  joining();
  overTime();
  settings();
  removeKey();
  settingsInMemory();
  std::printf("%s\n", failed ? "FAILED" : "all passed");
  return failed ? 1 : 0;
}
