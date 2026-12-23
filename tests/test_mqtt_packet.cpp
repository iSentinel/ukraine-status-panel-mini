// Tries the MQTT packets of the panel (src/MiniMqttPacket.h) on a computer.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_mqtt_packet.cpp -o /tmp/test_mqtt_packet
//   /tmp/test_mqtt_packet
//
// Checks the length bytes, the CONNECT, PUBLISH and SUBSCRIBE packets byte
// by byte (MQTT 3.1.1), that nothing is written past a too small buffer,
// and how the reader takes the broker's answers and messages, also when
// they come in pieces, are too large, have no memory or are broken. Every check prints PASS or FAIL; the program ends with 1
// when any check failed.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "MiniMqttPacket.h"
#include "mqtt_test_packets.h"

using namespace uspmini;
using mqtttest::incoming;

// The reader asks for a message buffer with new (std::nothrow). This
// replacement lets a test take the memory away to see what happens then.
static bool g_noMemory = false;
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  return g_noMemory ? nullptr : std::malloc(size);
}
void operator delete[](void* block) noexcept { std::free(block); }
void operator delete[](void* block, std::size_t) noexcept { std::free(block); }

namespace {
int check(const char* name, bool ok) {
  std::printf("%-52s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

bool same(const uint8_t* got, size_t size, const std::vector<uint8_t>& want) {
  return size == want.size() && std::memcmp(got, want.data(), size) == 0;
}

// Feeds bytes to the reader; returns the last event that was not None.
MqttIn feedAll(MqttReader& r, const std::vector<uint8_t>& bytes) {
  MqttIn last = MqttIn::None;
  for (uint8_t b : bytes) {
    const MqttIn got = r.feed(b);
    if (got != MqttIn::None) last = got;
  }
  return last;
}

// True when the last message has this topic and text.
bool heard(const MqttReader& r, const char* topic, const std::string& text) {
  const MqttMessage& m = r.message();
  return m.topic && m.topicSize == std::strlen(topic) && !std::memcmp(m.topic, topic, m.topicSize) &&
         m.text && std::string(m.text, m.textSize) == text;
}

// Remaining length: the examples of MQTT 3.1.1, table 2.4.
int testLength() {
  int failed = 0;
  uint8_t out[4];
  failed += check("length 0 is one byte", mqttLength(0, out, 4) == 1 && out[0] == 0);
  failed += check("length 127 is one byte", mqttLength(127, out, 4) == 1 && out[0] == 0x7F);
  failed += check("length 128 is two bytes",
                  mqttLength(128, out, 4) == 2 && out[0] == 0x80 && out[1] == 0x01);
  failed += check("length 16383 is two bytes",
                  mqttLength(16383, out, 4) == 2 && out[0] == 0xFF && out[1] == 0x7F);
  failed += check("length 268435455 is four bytes", mqttLength(268435455u, out, 4) == 4);
  failed += check("too large length refused", mqttLength(268435456u, out, 4) == 0);
  failed += check("length needs room", mqttLength(128, out, 1) == 0);
  return failed;
}

int testConnect() {
  int failed = 0;
  uint8_t out[128];
  MqttConnectInfo in;
  in.clientId = "id";
  in.keepAliveSec = 60;
  const std::vector<uint8_t> plain = {0x10, 14, 0, 4, 'M', 'Q', 'T', 'T', 4, 0x02, 0, 60, 0, 2, 'i', 'd'};
  failed += check("CONNECT without will or user",
                  same(out, mqttConnectPacket(in, out, sizeof(out)), plain));
  in.willTopic = "b/availability";
  in.willMessage = "offline";
  in.user = "u";
  in.pass = "p";
  const size_t n = mqttConnectPacket(in, out, sizeof(out));
  // flags: user 0x80, password 0x40, will retain 0x20, will 0x04, clean 0x02
  failed += check("CONNECT flags with will, user and password", n > 10 && out[9] == 0xE6);
  failed += check("CONNECT length matches", n == size_t(out[1]) + 2);
  failed += check("CONNECT ends with the password", n > 2 && out[n - 3] == 0 && out[n - 2] == 1 && out[n - 1] == 'p');
  in.user = "";
  const size_t noUser = mqttConnectPacket(in, out, sizeof(out));
  failed += check("no password without a user name", noUser > 10 && out[9] == 0x26);
  failed += check("CONNECT that does not fit gives 0", mqttConnectPacket(in, out, 12) == 0);
  return failed;
}

int testPublish() {
  int failed = 0;
  uint8_t frame[400];
  size_t start = 99;
  const size_t room = mqttPublishRoom("a/b");
  std::memcpy(frame + room, "online", 6);
  size_t n = mqttPublishFrame("a/b", 6, true, frame, start);
  const std::vector<uint8_t> small = {0x31, 2 + 3 + 6, 0, 3, 'a', '/', 'b',
                                      'o', 'n', 'l', 'i', 'n', 'e'};
  failed += check("PUBLISH retained, QoS 0, one piece", same(frame + start, n, small));
  failed += check("short packet starts one byte in", start == 1 && start + n == room + 6);
  n = mqttPublishFrame("a/b", 0, false, frame, start);
  failed += check("PUBLISH not retained, empty payload", n == 7 && frame[start] == 0x30);
  std::memset(frame + room, 'x', 200);
  n = mqttPublishFrame("a/b", 200, false, frame, start);
  failed += check("200-byte payload: two length bytes, starts at 0",
                  start == 0 && n == 8 + 200 && frame[1] == 0xCD && frame[2] == 0x01 &&
                  frame[room] == 'x' && frame[room + 199] == 'x');
  failed += check("PUBLISH empty topic refused", mqttPublishFrame("", 1, false, frame, start) == 0);
  failed += check("PUBLISH over two length bytes refused",
                  mqttPublishFrame("a/b", 16383, false, frame, start) == 0);
  bool boundaries = true;
  for (size_t body : {127u, 128u, 16383u}) {
    const size_t payload = body - 5;
    std::vector<uint8_t> packet(room + payload, 0xA5);
    const size_t count = mqttPublishFrame("a/b", payload, true, packet.data(), start);
    boundaries &= start == (body < 128 ? 1u : 0u) && count + start == packet.size();
    boundaries &= packet[start] == 0x31 && packet[start + 1] ==
        (body < 128 ? body : ((body & 127) | 128));
    if (body >= 128) boundaries &= packet[2] == (body >> 7);
    boundaries &= packet[room - 5] == 0 && packet[room - 4] == 3 &&
        !memcmp(packet.data() + room - 3, "a/b", 3);
    for (size_t i = room; i < packet.size(); ++i) boundaries &= packet[i] == 0xA5;
  }
  failed += check("PUBLISH length boundaries and payload preserved", boundaries);
  failed += check("PUBLISH size overflow refused", mqttPublishFrame("a/b", size_t(-1), false, frame, start) == 0);
  return failed;
}

int testReader() {
  int failed = 0;
  MqttReader r;
  failed += check("CONNACK accepted", feedAll(r, {0x20, 2, 0, 0}) == MqttIn::ConnAck && r.connAckCode() == 0);
  failed += check("CONNACK wrong password", feedAll(r, {0x20, 2, 0, 4}) == MqttIn::ConnAck && r.connAckCode() == 4);
  failed += check("PINGRESP", feedAll(r, {0xD0, 0}) == MqttIn::PingResp);
  r.reset();
  failed += check("CONNACK in pieces: not complete yet", feedAll(r, {0x20, 2}) == MqttIn::None);
  failed += check("CONNACK in pieces: complete", feedAll(r, {0, 0}) == MqttIn::ConnAck);
  r.reset();
  failed += check("unknown packet is skipped", feedAll(r, {0xB0, 2, 0, 1}) == MqttIn::Other);
  failed += check("reader goes on after a skipped packet", feedAll(r, {0xD0, 0}) == MqttIn::PingResp);
  r.reset();
  failed += check("too long packet is an error", feedAll(r, {0xB0, 0x81, 0x10}) == MqttIn::Error);
  r.reset();
  failed += check("CONNACK of wrong size is an error", feedAll(r, {0x20, 3, 0, 0, 0}) == MqttIn::Error);
  r.reset();
  failed += check("PINGRESP with a body is an error", feedAll(r, {0xD0, 1, 0}) == MqttIn::Error);
  return failed;
}
}  // namespace

int testSubscribe() {
  int failed = 0;
  uint8_t out[64];
  const std::vector<uint8_t> want = {0x82, 2 + 2 + 3 + 1, 0, 1, 0, 3, 'a', '/', 'b', 0};
  failed += check("SUBSCRIBE one topic, QoS 0",
                  same(out, mqttSubscribePacket("a/b", 1, out, sizeof(out)), want));
  failed += check("SUBSCRIBE empty topic refused", mqttSubscribePacket("", 1, out, sizeof(out)) == 0);
  failed += check("SUBSCRIBE that does not fit gives 0", mqttSubscribePacket("a/b", 1, out, 9) == 0);
  MqttReader r;
  failed += check("SUBACK granted QoS 0",
                  feedAll(r, {0x90, 3, 0, 1, 0}) == MqttIn::SubAck && r.subAckId() == 1 && r.subAckCode() == 0);
  failed += check("SUBACK refused", feedAll(r, {0x90, 3, 0, 1, 0x80}) == MqttIn::SubAck && r.subAckCode() == 0x80);
  r.reset();
  failed += check("SUBACK of wrong size is an error", feedAll(r, {0x90, 2, 0, 1}) == MqttIn::Error);
  r.reset();
  failed += check("SUBACK with wrong flags is an error", feedAll(r, {0x92, 3, 0, 1, 0}) == MqttIn::Error);
  return failed;
}

int testIncoming() {
  int failed = 0;
  MqttReader r;
  failed += check("message read", feedAll(r, incoming("a/b", "{\"x\":1}")) == MqttIn::Publish &&
                                      heard(r, "a/b", "{\"x\":1}") && !r.message().retained);
  failed += check("retained message is marked", feedAll(r, incoming("a/b", "1", 1)) == MqttIn::Publish &&
                                                    r.message().retained);
  failed += check("empty message read", feedAll(r, incoming("a/b", "")) == MqttIn::Publish &&
                                            heard(r, "a/b", ""));
  r.dropMessage();
  failed += check("dropped message leaves no text", !r.message().text && !r.message().topic);
  // In pieces: one byte per call, as from a slow line.
  const std::vector<uint8_t> bytes = incoming("home/panel", std::string(300, 'v'));
  MqttIn got = MqttIn::None;
  int events = 0;
  for (uint8_t b : bytes) { got = r.feed(b); events += got != MqttIn::None; }
  failed += check("message in pieces: one event at the end",
                  got == MqttIn::Publish && events == 1 && heard(r, "home/panel", std::string(300, 'v')));
  return failed;
}

int testIncomingLimits() {
  int failed = 0;
  MqttReader r;
  const std::string topic(kMqttListenTopicMax, 't');   // 52: "<48-byte base>/set"
  const std::string fits(kMqttListenTextMax, 'x');
  failed += check("512-byte text on a 52-byte topic is kept",
                  feedAll(r, incoming(topic, fits)) == MqttIn::Publish && heard(r, topic.c_str(), fits));
  failed += check("one byte more is too large, not kept",
                  feedAll(r, incoming(topic, fits + "x")) == MqttIn::Publish && r.message().tooLarge &&
                  !r.message().text);
  failed += check("a too large message still tells its topic",
                  r.message().topic && r.message().topicSize == topic.size() &&
                  !std::memcmp(r.message().topic, topic.data(), topic.size()));
  failed += check("large message (16 KB) is skipped, not an error",
                  feedAll(r, incoming("a/b", std::string(kMqttSkipMax - 5, 'z'))) == MqttIn::Publish &&
                  r.message().tooLarge);
  failed += check("reader goes on after a large message", feedAll(r, {0xD0, 0}) == MqttIn::PingResp);
  g_noMemory = true;
  failed += check("no memory: message skipped and marked",
                  feedAll(r, incoming("a/b", "1")) == MqttIn::Publish && r.message().noMemory);
  g_noMemory = false;
  failed += check("reader goes on after no memory", feedAll(r, {0xD0, 0}) == MqttIn::PingResp);
  failed += check("message over 16 KB is an error",
                  feedAll(r, incoming("a/b", std::string(kMqttSkipMax, 'z'))) == MqttIn::Error);
  r.reset();
  failed += check("QoS 1 message is an error", feedAll(r, incoming("a/b", "1", 2)) == MqttIn::Error);
  r.reset();
  failed += check("message without a topic is an error", feedAll(r, {0x30, 2, 0, 0}) == MqttIn::Error);
  r.reset();
  failed += check("topic longer than the packet is an error",
                  feedAll(r, {0x30, 4, 0, 9, 'a', 'b'}) == MqttIn::Error);
  r.reset();
  failed += check("empty PUBLISH packet is an error", feedAll(r, {0x30, 0}) == MqttIn::Error);
  return failed;
}

int main() {
  int failed = testLength() + testConnect() + testPublish() + testReader() + testSubscribe() +
               testIncoming() + testIncomingLimits();
  std::printf("%s: %d failed\n", failed ? "FAIL" : "PASS", failed);
  return failed ? 1 : 0;
}
