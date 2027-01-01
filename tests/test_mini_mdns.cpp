// The panel's name in the home network (src/MiniMdns.h): which questions it
// answers, what the answers say, and that broken packets do no harm.
#include <cassert>
#include <cstdio>
#include <random>
#include <string>
#include <vector>
#include "MiniMdns.h"

namespace {

using namespace minimdns;
using Packet = std::vector<uint8_t>;

const char* const kHost = "usp-ultra-4d5e6f";
const uint8_t kIp[4] = {192, 168, 1, 40};
constexpr uint16_t kTypeAaaa = 28;

// Reads a packet like the panel does and counts the reads.
struct Bytes {
  const Packet& packet;
  mutable size_t reads = 0;
  int operator()(size_t at) const {
    reads++;
    return at < packet.size() ? packet[at] : -1;
  }
};

void number(Packet& out, unsigned value) {
  out.push_back(uint8_t(value >> 8));
  out.push_back(uint8_t(value));
}

void name(Packet& out, const std::string& text) {
  size_t from = 0;
  while (from < text.size()) {
    size_t to = text.find('.', from);
    if (to == std::string::npos) to = text.size();
    out.push_back(uint8_t(to - from));
    out.insert(out.end(), text.begin() + from, text.begin() + to);
    from = to + 1;
  }
  out.push_back(0);
}

Packet head(unsigned questions, unsigned id = 0, unsigned flags = 0) {
  Packet out;
  for (unsigned value : {id, flags, questions, 0u, 0u, 0u}) number(out, value);
  return out;
}

Packet ask(const std::string& text, unsigned type, unsigned group = 1, unsigned id = 0) {
  Packet out = head(1, id, id ? 0x0100 : 0);
  name(out, text);
  number(out, type);
  number(out, group);
  return out;
}

Query read(const Packet& packet, bool ownPort = false) {
  return readQuery(Bytes{packet}, kHost, ownPort);
}
uint8_t asked(const std::string& text, unsigned type, unsigned group = 1) {
  return read(ask(text, type, group)).records;
}

// One record of an answer, read back.
struct Found {
  std::string name;
  unsigned type, group;
  uint32_t life;
  Packet data;
};
struct Answer {
  unsigned id, flags, questions, answers, extra;
  std::vector<Found> records;
};

// Reads an answer back; everything in it must add up.
Answer decode(const Packet& packet) {
  const Bytes in{packet};
  Answer out{};
  out.id = unsigned(readNumber(in, 0));
  out.flags = unsigned(readNumber(in, 2));
  out.questions = unsigned(readNumber(in, 4));
  out.answers = unsigned(readNumber(in, 6));
  out.extra = unsigned(readNumber(in, 10));
  size_t at = kHeadSize;
  char text[kNameSize];
  for (unsigned i = 0; i < out.questions; i++) at = readName(in, at, text) + 4;
  while (at < packet.size()) {
    at = readName(in, at, text);
    assert(at);
    Found one{text, unsigned(readNumber(in, at)), unsigned(readNumber(in, at + 2)),
              uint32_t(readNumber(in, at + 4)) << 16 | uint32_t(readNumber(in, at + 6)), {}};
    const size_t size = size_t(readNumber(in, at + 8));
    at += 10;
    assert(at + size <= packet.size());
    one.data.assign(packet.begin() + at, packet.begin() + at + size);
    at += size;
    out.records.push_back(one);
  }
  assert(out.records.size() == out.answers + out.extra);
  return out;
}

Packet forAll(uint8_t records, const char* host = kHost) {
  Packet out(kReplySize, 0xEE);
  out.resize(Reply(out.data(), host, kIp).forAll(records));
  return out;
}

std::string nameIn(const Packet& data, size_t at = 0) {
  char text[kNameSize];
  assert(readName(Bytes{data}, at, text) == data.size());
  return text;
}

void testQuestions() {
  const std::string host = std::string(kHost) + ".local", page = std::string(kHost) + "._http._tcp.local";
  assert(asked(host, kTypeA) == kAddress);
  assert(asked("USP-Ultra-4D5E6F.LOCAL", kTypeA) == kAddress);   // letter case plays no part
  assert(asked(host, kTypeAny) == kAddress);
  assert(asked(host, kTypeA, kClassAny) == kAddress);
  assert(asked(host, kTypeAaaa) == 0);      // the panel has no IPv6 address
  assert(asked(host, kTypeA, 3) == 0);      // not the internet class
  assert(asked(page, kTypeSrv) == kPlace);
  assert(asked(page, kTypeTxt) == kDetails);
  assert(asked(page, kTypeAny) == (kPlace | kDetails));
  assert(asked("_http._tcp.local", kTypePtr) == kPointer);
  assert(asked("_services._dns-sd._udp.local", kTypePtr) == kServices);
  // Other names, also those that begin or end like the own one
  for (const char* other : {"usp-ultra-4d5e6.local", "usp-ultra-4d5e6f0.local", "usp-ultra-4d5e6f", "local",
                            "x.usp-ultra-4d5e6f.local", "usp-ultra-4d5e6f.local.com", "._http._tcp.local", ""})
    assert(asked(other, kTypeAny) == 0);
  assert(asked(std::string(60, 'a') + "." + host, kTypeA) == 0);   // longer than the memory for it
}

// A name made of these parts as they are, whatever bytes they have.
uint8_t askedParts(const std::vector<std::string>& parts) {
  Packet packet = head(1);
  for (const std::string& part : parts) {
    packet.push_back(uint8_t(part.size()));
    packet.insert(packet.end(), part.begin(), part.end());
  }
  packet.push_back(0);
  number(packet, kTypeAny);
  number(packet, 1);
  return read(packet).records;
}

// Only the borders of the parts count, not a dot or a zero byte inside.
void testPartsOfAName() {
  const std::string host = kHost, zero(1, '\0');
  assert(askedParts({host, "local"}) == kAddress);
  assert(askedParts({"_http", "_tcp", "local"}) == kPointer);
  for (const std::vector<std::string>& other : std::vector<std::vector<std::string>>{
           {host + ".local"}, {host + "._http", "_tcp", "local"}, {"_http._tcp", "local"},
           {host, "local" + zero + "junk"}, {host, "local" + zero}, {host + zero, "local"},
           {host + zero + "x", "local"}, {"_http", "_tcp", "local" + zero + "x"}})
    assert(askedParts(other) == 0);
}

// The longest name of DNS has 255 bytes. After a longer one reading stops.
void testLengthLimit() {
  const std::string part(63, 'a'), own = std::string(kHost) + ".local";
  for (const size_t last : {61, 62}) {   // 3 * 64 + 1 + last + 1: 255 and 256
    Packet packet = head(2);
    name(packet, part + "." + part + "." + part + "." + std::string(last, 'a'));
    number(packet, kTypeA);
    number(packet, 1);
    name(packet, own);
    number(packet, kTypeA);
    number(packet, 1);
    assert(read(packet).records == (last == 61 ? kAddress : 0));
  }
}

void testWhoGetsTheAnswer() {
  const std::string host = std::string(kHost) + ".local";
  assert(!read(ask(host, kTypeA)).direct);
  assert(read(ask(host, kTypeA, 0x8001)).direct);
  assert(read(ask(host, kTypeA), true).direct);
  // The wish counts only in a question for this panel
  Packet two = head(2);
  name(two, "printer.local");
  number(two, kTypeA);
  number(two, 0x8001);
  name(two, host);
  number(two, kTypeA);
  number(two, 1);
  assert(read(two).records == kAddress && !read(two).direct);
}

// The second name points into the first one, as real programs write it.
void testShortenedName() {
  Packet packet = head(2);
  name(packet, "printer.local");   // "local" stands at 12 + 1 + 7
  number(packet, kTypeA);
  number(packet, 1);
  packet.push_back(uint8_t(strlen(kHost)));
  packet.insert(packet.end(), kHost, kHost + strlen(kHost));
  number(packet, 0xC000 | 20);
  number(packet, kTypeA);
  number(packet, 1);
  assert(read(packet).records == kAddress);
}

void testAnswers() {
  Answer got = decode(forAll(kAddress));
  assert(got.id == 0 && got.flags == 0x8400 && got.questions == 0 && got.answers == 1 && got.extra == 0);
  const Found& address = got.records[0];
  assert(address.name == std::string(kHost) + ".local" && address.type == kTypeA);
  assert(address.group == 0x8001 && address.life == kLifeSec);
  assert(address.data == Packet(kIp, kIp + 4));

  // Who looks for web pages gets all that is needed to open this one
  got = decode(forAll(kPointer));
  assert(got.answers == 1 && got.extra == 3);
  assert(got.records[0].name == "_http._tcp.local" && got.records[0].type == kTypePtr);
  assert(got.records[0].group == 1);   // others have such pages too
  assert(nameIn(got.records[0].data) == std::string(kHost) + "._http._tcp.local");
  assert(got.records[1].type == kTypeA);
  const Packet& place = got.records[2].data;
  assert(got.records[2].type == kTypeSrv && place[4] == 0 && place[5] == 80);
  assert(nameIn(place, 6) == std::string(kHost) + ".local");
  assert(got.records[3].type == kTypeTxt && got.records[3].data == Packet{0});

  got = decode(forAll(kServices));
  assert(got.answers == 1 && got.extra == 0 && nameIn(got.records[0].data) == "_http._tcp.local");
  assert(decode(forAll(kPlace)).extra == 1);
  assert(decode(forAll(kAllNews)).answers == 4);
}

// nslookup, dig and small programs: the number and the question come back.
void testProgramsWithOwnPort() {
  const Packet packet = ask(std::string(kHost) + ".local", kTypeA, 1, 0x1234);
  const Query query = read(packet, true);
  Packet out(kReplySize);
  out.resize(Reply(out.data(), kHost, kIp).forOwnPort(query, Bytes{packet}));
  const Answer got = decode(out);
  assert(got.id == 0x1234 && got.questions == 1 && got.answers == 1);
  assert(Packet(packet.begin() + 12, packet.end()) == Packet(out.begin() + 12, out.begin() + packet.size()));
  assert(got.records[0].life == kShortLifeSec && got.records[0].group == 1);
}

void testLongestName() {
  const std::string host(31, 'w');
  const Packet out = forAll(kAllNews | kServices, host.c_str());
  assert(out.size() < kReplySize - (host.size() + 23));   // with room for a repeated question
  assert(decode(out).answers == 5);
}

void testBrokenPackets() {
  const Packet good = ask(std::string(kHost) + ".local", kTypeA);
  for (size_t size = 0; size < good.size(); size++)
    assert(read(Packet(good.begin(), good.begin() + size)).records == 0);
  assert(read(head(1, 0, 0x8400)).records == 0);   // an answer of somebody else
  Packet circle = head(1);
  number(circle, 0xC000 | 12);   // a name that points at itself
  number(circle, kTypeA);
  number(circle, 1);
  assert(read(circle).records == 0);

  // Many questions that all point at one endless name: little work
  Packet heavy = head(65535);
  for (int i = 0; i < 300; i++) {
    number(heavy, 0xC000 | 800);
    number(heavy, kTypeA);
  }
  while (heavy.size() < 1400) heavy.push_back(heavy.size() % 2 ? 1 : 'a');
  const Bytes counted{heavy};
  assert(readQuery(counted, kHost, false).records == 0);
  assert(counted.reads < 32 * 400);

  std::mt19937 random(1);
  for (int round = 0; round < 20000; round++) {
    Packet noise(random() % 1400);
    for (uint8_t& byte : noise) byte = uint8_t(random() % 3 ? random() % 64 : random());
    if (noise.size() > 2) noise[2] = 0;
    const Bytes in{noise};
    readQuery(in, kHost, false);
    assert(in.reads < 10000);
  }
}

void testPace() {
  Pace pace;
  assert(pace.take(kAddress, 5000));
  assert(!pace.take(kAddress, 5999));
  assert(pace.take(kAddress | kPointer, 5999));   // something new is in it
  assert(pace.take(kAddress, 6999));
  Pace wrap;   // millis() starts again from 0
  assert(wrap.take(kAddress, 0xFFFFFF00u) && !wrap.take(kAddress, 100) && wrap.take(kAddress, 1000));
}

}  // namespace

int main() {
  testQuestions();
  testPartsOfAName();
  testLengthLimit();
  testWhoGetsTheAnswer();
  testShortenedName();
  testAnswers();
  testProgramsWithOwnPort();
  testLongestName();
  testBrokenPackets();
  testPace();
  puts("mini mdns: ok");
  return 0;
}
