#pragma once
// The panel's name in the home network: http://usp-ultra-4d5e6f.local
//
// A phone or a computer asks everybody in the network "who is this name?"
// and the panel answers with its address (mDNS, RFC 6762). Programs that
// look for web pages in the network ask for "_http._tcp.local" and find the
// panel too (RFC 6763).
//
// Only the texts of questions and answers, no network calls: tested on a
// computer (tests/test_mini_mdns.cpp). MiniMdnsLwip.h sends and receives.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "MiniFlashText.h"   // PSTR(), USP_TEXT_BYTE()
#ifndef ARDUINO
#include <strings.h>
#define strlen_P strlen
#define strcasecmp_P strcasecmp
#endif

namespace minimdns {

constexpr uint16_t kPort = 5353;
constexpr uint16_t kWebPort = 80;
// How long others may remember an answer. A program that does not know mDNS
// and asks from a port of its own gets a shorter time (RFC 6762, 6.7).
constexpr uint32_t kLifeSec = 120;
constexpr uint32_t kShortLifeSec = 10;
// The longest own name has 48 letters: 31 of the panel and "._http._tcp.local".
constexpr size_t kNameSize = 64;
// All records with the longest name take about 420 bytes.
constexpr size_t kReplySize = 512;
constexpr size_t kHeadSize = 12;
// Limits for a broken or hostile question.
constexpr uint8_t kMaxJumps = 8;
constexpr size_t kLongestName = 255;   // of any name, with the length bytes (RFC 1035)
constexpr uint16_t kMaxQuestions = 32;

// What the panel can tell about itself, as bits.
enum Record : uint8_t {
  kAddress = 1,    // A: the address of the panel
  kPointer = 2,    // PTR: the panel has a web page
  kPlace = 4,      // SRV: the name and the port of the web page
  kDetails = 8,    // TXT: more about the page, always empty
  kServices = 16,  // PTR: the kinds of services the panel has
};
constexpr uint8_t kAllNews = kAddress | kPointer | kPlace | kDetails;

enum Type : uint16_t { kTypeA = 1, kTypePtr = 12, kTypeTxt = 16, kTypeSrv = 33, kTypeAny = 255 };
constexpr uint16_t kClassIn = 1;
constexpr uint16_t kClassAny = 255;
// The top bit of the class. In a question: "answer only me". In an answer:
// "forget what you knew before".
constexpr uint16_t kTopBit = 0x8000;

// The own names without the name of the panel, in flash.
inline const char* homeEnd() { return PSTR(".local"); }
inline const char* webEnd() { return PSTR("._http._tcp.local"); }
inline const char* servicesEnd() { return PSTR("._services._dns-sd._udp.local"); }

/** What a received packet asks the panel for. */
struct Query {
  uint16_t id = 0;
  uint8_t records = 0;       // nothing of the panel was asked for: 0
  bool direct = false;       // answer only the one who asks
  size_t questionEnd = 0;    // the place behind the first question
};

/** Two bytes of the packet as a number; `in` gives -1 behind the end. */
template <class Bytes>
int32_t readNumber(const Bytes& in, size_t at) {
  const int high = in(at), low = in(at + 1);
  return high < 0 || low < 0 ? -1 : high << 8 | low;
}

/**
 * Reads the name at `at` as a text with dots. A longer name than any own one
 * is cut, so it is not taken for an own one. A dot or a zero byte inside a
 * part of the name becomes "?", which no own name has.
 *
 * @return the place behind the name, 0 when the name is broken
 */
template <class Bytes>
size_t readName(const Bytes& in, size_t at, char (&name)[kNameSize]) {
  size_t used = 0, behind = 0, length = 1;   // 1: the zero at the end
  uint8_t jumps = 0;
  while (true) {
    const int size = in(at);
    if (size < 0) return 0;
    if (size == 0) break;
    if (size >= 0xC0) {   // the rest of the name stands at another place
      const int32_t to = readNumber(in, at);
      if (to < 0 || ++jumps > kMaxJumps) return 0;
      if (!behind) behind = at + 2;
      at = size_t(to) & 0x3FFF;
      continue;
    }
    if (size > 63) return 0;
    length += size + 1;
    if (length > kLongestName) return 0;
    if (used && used < kNameSize - 1) name[used++] = '.';
    for (int i = 1; i <= size; i++) {
      const int letter = in(at + i);
      if (letter < 0) return 0;
      if (used < kNameSize - 1) name[used++] = letter && letter != '.' ? char(letter) : '?';
    }
    at += size + 1;
  }
  name[used] = 0;
  return behind ? behind : at + 1;
}

/** True when `name` is `host` and then `end` (in flash), in any letter case. */
inline bool isName(const char* name, const char* host, const char* end) {
  const size_t size = strlen(host);
  return !strncasecmp(name, host, size) && !strcasecmp_P(name + size, end);
}

/** The records that answer a question for `name` of this type. */
inline uint8_t recordsFor(const char* name, uint16_t type, const char* host) {
  const auto asked = [type](Type wanted, Record record) {
    return uint8_t(type == wanted || type == kTypeAny ? record : 0);
  };
  if (isName(name, host, homeEnd())) return asked(kTypeA, kAddress);
  if (isName(name, host, webEnd())) return asked(kTypeSrv, kPlace) | asked(kTypeTxt, kDetails);
  // These two names have nothing in front, not even the dot
  if (isName(name, "", webEnd() + 1)) return asked(kTypePtr, kPointer);
  if (isName(name, "", servicesEnd() + 1)) return asked(kTypePtr, kServices);
  return 0;
}

/**
 * Reads the questions of a packet.
 *
 * @param in        in(place) gives the byte at this place, -1 behind the end
 * @param host      name of the panel, without ".local"
 * @param ownPort   the packet came from a port of the asker's own: a program
 *                  that does not know mDNS, its answer repeats the question
 */
template <class Bytes>
Query readQuery(const Bytes& in, const char* host, bool ownPort) {
  Query query;
  const int32_t flags = readNumber(in, 2);
  int32_t questions = readNumber(in, 4);
  if (flags < 0 || (flags & 0xF800) || questions < 1) return query;   // not a question
  if (questions > kMaxQuestions) questions = kMaxQuestions;
  if (ownPort) questions = 1;   // such programs ask one thing at a time
  query.id = uint16_t(readNumber(in, 0));
  query.direct = ownPort;
  size_t at = kHeadSize;
  char name[kNameSize];
  while (questions-- > 0) {
    at = readName(in, at, name);
    const int32_t type = at ? readNumber(in, at) : -1;
    const int32_t group = at ? readNumber(in, at + 2) : -1;
    if (type < 0 || group < 0) break;
    at += 4;
    if (!query.questionEnd) query.questionEnd = at;
    const uint16_t plain = uint16_t(group) & ~kTopBit;
    const uint8_t records =
        plain == kClassIn || plain == kClassAny ? recordsFor(name, uint16_t(type), host) : 0;
    query.records |= records;
    if (records && (group & kTopBit)) query.direct = true;
  }
  return query;
}

/** Puts an answer together in the given memory. */
class Reply {
 public:
  /**
   * @param out      memory of kReplySize bytes
   * @param host     name of the panel, without ".local"
   * @param address  its address, four bytes in the usual order
   */
  Reply(uint8_t* out, const char* host, const uint8_t* address)
      : out_(out), host_(host), address_(address) {}

  /** The records `records` for everybody. Returns the length. */
  size_t forAll(uint8_t records) { return write(records, 0, 0); }

  /**
   * The answer for a program that asks from a port of its own: with the
   * number and the text of its question.
   */
  template <class Bytes>
  size_t forOwnPort(const Query& query, const Bytes& in) {
    life_ = kShortLifeSec;
    newest_ = 0;
    used_ = kHeadSize;
    for (size_t at = kHeadSize; at < query.questionEnd; at++) put(uint8_t(in(at)));
    return write(query.records, query.id, 1);
  }

 private:
  void put(uint8_t value) {
    if (used_ < kReplySize) out_[used_++] = value;
  }
  void number(uint16_t value) {
    put(uint8_t(value >> 8));
    put(uint8_t(value));
  }

  // A name: each part has its length in front. `end` is kept in flash and
  // has a dot before every part.
  void name(const char* host, const char* end) {
    if (*host) {
      put(uint8_t(strlen(host)));
      while (*host) put(uint8_t(*host++));
    }
    for (size_t left = strlen_P(end); left;) {
      size_t size = 0;
      while (size + 1 < left && USP_TEXT_BYTE(end, 1 + size) != '.') size++;
      put(uint8_t(size));
      for (size_t i = 1; i <= size; i++) put(USP_TEXT_BYTE(end, i));
      end += size + 1;
      left -= size + 1;
    }
    put(0);
  }

  // What is the same in every record. Returns the place of its length,
  // which finish() fills in.
  size_t start(const char* host, const char* end, Type type, uint16_t top) {
    name(host, end);
    number(type);
    number(kClassIn | top);
    number(0);
    number(uint16_t(life_));
    number(0);
    return used_;
  }
  void finish(size_t from) {
    const size_t size = used_ - from;
    out_[from - 2] = uint8_t(size >> 8);
    out_[from - 1] = uint8_t(size);
  }

  void record(uint8_t which) {
    size_t from = 0;
    switch (which) {
      case kAddress:
        from = start(host_, homeEnd(), kTypeA, newest_);
        for (uint8_t i = 0; i < 4; i++) put(address_[i]);
        break;
      case kPointer:   // other devices have a web page too: not "forget the others"
        from = start("", webEnd(), kTypePtr, 0);
        name(host_, webEnd());
        break;
      case kPlace:
        from = start(host_, webEnd(), kTypeSrv, newest_);
        number(0);
        number(0);
        number(kWebPort);
        name(host_, homeEnd());
        break;
      case kDetails:
        from = start(host_, webEnd(), kTypeTxt, newest_);
        put(0);
        break;
      case kServices:
        from = start("", servicesEnd(), kTypePtr, 0);
        name("", webEnd());
        break;
      default:
        return;
    }
    finish(from);
  }

  // Writes the records of one part of the answer and returns their number.
  uint16_t part(uint8_t records) {
    uint16_t count = 0;
    for (uint8_t bit = kAddress; bit <= kServices; bit <<= 1) {
      if (!(records & bit)) continue;
      record(bit);
      count++;
    }
    return count;
  }

  size_t write(uint8_t records, uint16_t id, uint16_t questions) {
    // Who finds the web page needs its port and address next
    uint8_t more = 0;
    if (records & kPointer) more = kPlace | kDetails | kAddress;
    if (records & kPlace) more |= kAddress;
    more &= uint8_t(~records);
    if (used_ < kHeadSize) used_ = kHeadSize;
    const uint16_t answers = part(records);
    const uint16_t extra = part(more);
    const size_t size = used_;
    used_ = 0;
    number(id);
    number(0x8400);   // an answer, from the owner of the name
    number(questions);
    number(answers);
    number(0);
    number(extra);
    return size;
  }

  uint8_t* out_;
  const char* host_;
  const uint8_t* address_;
  size_t used_ = 0;
  uint32_t life_ = kLifeSec;
  uint16_t newest_ = kTopBit;
};

/**
 * Keeps an answer for everybody from being sent twice within a second: all
 * have heard it already (RFC 6762, 6).
 */
class Pace {
 public:
  /** True when `records` may be sent now; remembers them as sent. */
  bool take(uint8_t records, uint32_t now) {
    if (now - at_ >= 1000) sent_ = 0;
    if (!(records & ~sent_)) return false;
    sent_ |= records;
    at_ = now;
    return true;
  }

 private:
  uint32_t at_ = 0;
  uint8_t sent_ = 0;
};

}  // namespace minimdns
