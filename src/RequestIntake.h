// RequestIntake.h - takes in a request to the web page piece by piece,
// without ever waiting for the client (ESP8266 web page).
//
// Why: the web server of the ESP8266 core 3.1.2 reads a request in one go.
// While a client sends its headers or its body slowly, the panel waits and
// does nothing else: an alert check was up to 3 s late (2,648 ms measured on
// an Ultra, issue #95). The limits of the earlier changes made that wait
// shorter; they could not remove it.
//
// How: every round of the main loop, feed() copies the bytes that have
// already arrived into memory and returns at once. The web server is given
// the request only when all of it is there, and then reads it from memory
// (LineReadWatch.cpp for the lines, BodyReadWatch.cpp for the body). A slow
// client now only keeps its own request waiting.
//
// What is kept in memory, and for how long:
//   request line and headers   at most kMaxHeadBytes        else 431
//                              within reqrules::kHeaderMs    else 408
//   body                       at most the receive limit of its address
//                              (`limitOf`), and only when the memory
//                              check of PortalBodyLimit.h passes
//                                                            else 503
//                              within kBodyTotalMs           else 408
// A multipart form (the firmware upload) is not kept: feed() stops right
// after its headers and the web server reads the rest from the connection,
// as before. The same holds for a body that is longer than the limit of its
// address or has no usable Content-Length: no memory is taken for it and
// none of it is waited for, and the web page refuses it at once (issue #79).
// And for a request the web server reads no body after (GET, HEAD,
// OPTIONS): whatever its Content-Length says, no memory is taken and no
// body is waited for, so the web page can refuse it at once (413).
//
// No Arduino types, so that tests/test_request_intake.cpp builds it on a
// computer.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "PortalBodyLimit.h"
#include "RequestRules.h"

// Opt-in Ultra diagnostic for issue #141. Disabled in normal images.
#ifndef USP_MINI_PORTAL_DIAG
#define USP_MINI_PORTAL_DIAG 0
#endif

namespace intake {

// The most bytes kept for the request line and all header lines together.
// A browser sends about 1 KB, with a Digest login about 1.5 KB.
constexpr size_t kMaxHeadBytes = 4096;
// The memory for those lines grows in steps of this size.
constexpr size_t kHeadStep = 512;
// The longest time for a whole body, from the end of the headers. An 8 KB
// settings body arrives in well under 100 ms on a home network. On a weak
// Wi-Fi link a lost packet is sent again after 1 to 3 s, so a shorter limit
// would cut a settings save (issue #95).
constexpr uint32_t kBodyTotalMs = 3000;
// A pause between two feed() calls longer than this means the panel itself
// was busy (a secure request, a slow screen): the time over it is not
// counted against the client.
constexpr uint32_t kAwayMs = 100;

#if USP_MINI_PORTAL_DIAG
struct HeaderTiming {
  uint32_t elapsedMs = 0;
  uint32_t discountedMs = 0;
};
#endif

// What feed() says about the request.
enum class Step : uint8_t {
  Wait,     // not all of it has arrived yet: call feed() again later
  Ready,    // all of it is in memory: the web server may read it now
  Refused,  // it broke a rule: answer with refusal() and close
};

// One request on its way in. One object serves all requests, one after the
// other: release() ends a request and makes room for the next.
class Intake {
 public:
  Intake() = default;
  ~Intake() { release(); }
  Intake(const Intake&) = delete;
  Intake& operator=(const Intake&) = delete;

  // Frees the memory of the request and gets ready for the next one.
  void release() {
    free(head_);
    free(body_);
    head_ = nullptr;
    body_ = nullptr;
    headLen_ = headRoom_ = lineStart_ = readAt_ = 0;
    bodyLen_ = bodyGot_ = 0;
    length_ = 0;
    requestLineLen_ = 0;
    takesBody_ = false;
    headers_ = reqrules::Headers();
    phase_ = Phase::Idle;
#if USP_MINI_PORTAL_DIAG
    headerTiming_ = {};
#endif
  }

  // True once the first byte of a request has arrived.
  bool started() const { return phase_ != Phase::Idle; }

  // True when the request is one that changes something on the panel: a
  // POST, PUT, PATCH or DELETE. Known once the request line has arrived.
  bool takesBody() const { return takesBody_; }

  // Takes the bytes that have arrived so far. Never waits.
  //   from     the connection: peekAvailable() says how many bytes can be
  //            looked at now, peekBuffer() points at them and
  //            peekConsume(n) removes the first n of them.
  //   now      the time in milliseconds (millis()).
  //   limitOf  returns the longest body the address of the request takes,
  //            in bytes, for a reqrules::Target (method word and address);
  //            0 for an address that takes none. Asked once, when the
  //            headers end, and only for a request that may have a body.
  //   room     returns the free memory now (portalbody::Room); asked once,
  //            when the headers end.
  template <class From, class LimitFn, class RoomFn>
  Step feed(From& from, uint32_t now, LimitFn limitOf, RoomFn room) {
    skipTimeAway(now);
    // Checked before any byte is taken: bytes that come after the limit
    // do not complete a request. The time the panel was busy is already
    // taken off (skipTimeAway), so a client is not refused for that.
    if (isLate(now)) refuse(portalbody::Verdict::SlowRequest);
    while (phase_ != Phase::Ready && phase_ != Phase::Refused) {
      const size_t ready = from.peekAvailable();
      if (!ready) break;
      if (phase_ == Phase::Idle) {   // the first byte: the clock starts
        phase_ = Phase::Head;
        start_ = now;
      }
      const uint8_t* data = reinterpret_cast<const uint8_t*>(from.peekBuffer());
      size_t used = 0;
      if (phase_ == Phase::Body) {
        used = takeBody(data, ready);
      } else {
        used = takeHead(data, ready);
        if (headEnded_) endHead(now, limitOf, room());
      }
      from.peekConsume(used);
    }
    return step();
  }

  // The length of a body that is still arriving, in bytes: its memory is
  // taken, but the request is not complete. 0 at any other time.
  size_t arrivingBody() const { return phase_ == Phase::Body ? bodyLen_ : 0; }

  // Why the request was refused (after feed() returned Refused).
  portalbody::Verdict refusal() const { return refusal_; }

#if USP_MINI_PORTAL_DIAG
  // Only header time; freezes when intake moves on to the body or ends.
  HeaderTiming headerTiming() const { return headerTiming_; }
  // The valid declared length, including a body refused before allocation.
  uint32_t declaredBodyBytes() const {
    return takesBody_ && headers_.lengths == 1 && !headers_.lengthBad &&
           length_ <= UINT32_MAX ? uint32_t(length_) : 0;
  }
#endif

  // The next byte of the request line and the headers, or -1 when they
  // have all been read. For the web server, after feed() returned Ready.
  int readHeadByte() { return readAt_ < headLen_ ? head_[readAt_++] : -1; }

  // The body kept in memory: sets `data` and `len` and returns true. False
  // when no body was kept (none sent, or one that is not kept, see above).
  bool body(const uint8_t*& data, size_t& len) const {
    if (phase_ != Phase::Ready || !body_) return false;
    data = body_;
    len = bodyLen_;
    return true;
  }

 private:
  // Where the request is.
  enum class Phase : uint8_t {
    Idle,     // nothing has arrived yet
    Head,     // the request line and the headers are arriving
    Body,     // the headers are in, the body is arriving
    Ready,
    Refused,
  };

  Step step() const {
    if (phase_ == Phase::Ready) return Step::Ready;
    if (phase_ == Phase::Refused) return Step::Refused;
    return Step::Wait;
  }

  void refuse(portalbody::Verdict verdict) {
    refusal_ = verdict;
    phase_ = Phase::Refused;
  }

  // Moves the clock forward by the time the panel was busy. Every pause
  // still counts as kAwayMs, so the limits hold on a slow main loop too.
  void skipTimeAway(uint32_t now) {
    const uint32_t away = now - lastFeed_;
#if USP_MINI_PORTAL_DIAG
    if (phase_ == Phase::Head) {
      headerTiming_.elapsedMs += away;
      if (away > kAwayMs) headerTiming_.discountedMs += away - kAwayMs;
    }
#endif
    if (started() && away > kAwayMs) start_ += away - kAwayMs;
    lastFeed_ = now;
  }

  // True when the part that is arriving has taken longer than it may.
  bool isLate(uint32_t now) const {
    if (phase_ == Phase::Head) return now - start_ >= reqrules::kHeaderMs;
    if (phase_ == Phase::Body) return now - start_ >= kBodyTotalMs;
    return false;
  }

  // Makes room for one more byte of the headers. False when there is none.
  bool growHead() {
    if (headLen_ < headRoom_) return true;
    if (headLen_ >= kMaxHeadBytes) {
      refuse(portalbody::Verdict::HeadersTooLarge);
      return false;
    }
    uint8_t* grown = static_cast<uint8_t*>(realloc(head_, headRoom_ + kHeadStep));
    if (!grown) {
      refuse(portalbody::Verdict::NoMemory);
      return false;
    }
    head_ = grown;
    headRoom_ += kHeadStep;
    return true;
  }

  // Copies bytes of the request line and the headers, and stops right
  // after the line that ends them (headEnded_). Returns how many bytes of
  // `data` were used: never one past the headers.
  size_t takeHead(const uint8_t* data, size_t ready) {
    for (size_t i = 0; i < ready; ++i) {
      if (!growHead()) return i;
      head_[headLen_++] = data[i];
      if (data[i] == '\n' && endLine()) {
        headEnded_ = true;
        return i + 1;
      }
    }
    return ready;
  }

  // A line is complete. Returns true when it ends the headers. As the web
  // server of the core does it: a line is the text up to the first '\r',
  // and the headers end at an empty line or at a line without a colon.
  bool endLine() {
    const char* line = reinterpret_cast<const char*>(head_) + lineStart_;
    size_t len = headLen_ - 1 - lineStart_;   // without the '\n'
    const void* cr = memchr(line, '\r', len);
    if (cr) len = size_t(static_cast<const char*>(cr) - line);
    const bool requestLine = lineStart_ == 0;
    lineStart_ = headLen_;
    if (requestLine) {
      takesBody_ = reqrules::methodTakesBody(line, len);
      requestLineLen_ = len;
      return false;
    }
    if (len == 0 || !memchr(line, ':', len)) return true;
    noteHeader(line, len);
    return false;
  }

  // Notes one header line; keeps the number of a plain Content-Length.
  void noteHeader(const char* line, size_t len) {
    const uint8_t lengthsBefore = headers_.lengths;
    reqrules::addHeader(headers_, line, len);
    if (headers_.lengths == lengthsBefore) return;   // another header
    const char* value = nullptr;
    size_t valueLen = 0;
    reqrules::headerValue(line, len, 14, value, valueLen);
    if (!reqrules::plainNumber(value, valueLen)) return;
    length_ = 0;
    for (size_t i = 0; i < valueLen; ++i) length_ = length_ * 10 + uint64_t(value[i] - '0');
  }

  // The receive limit of the address in the request line, 0 when the line
  // cannot be read.
  template <class LimitFn>
  uint32_t addressLimit(LimitFn limitOf) const {
    reqrules::Target target;
    const char* line = reinterpret_cast<const char*>(head_);
    return reqrules::splitRequestLine(line, requestLineLen_, target) ? limitOf(target) : 0;
  }

  // The headers are complete: is there a body to keep in memory? Only one
  // that its own address takes: a body over that limit must not get memory
  // here that the page then refuses (issue #79).
  template <class LimitFn>
  void endHead(uint32_t now, LimitFn limitOf, portalbody::Room room) {
    headEnded_ = false;
    const bool lengthKnown = headers_.lengths == 1 && !headers_.lengthBad;
    const bool mayKeep = takesBody_ && !headers_.multipart && lengthKnown && length_ > 0;
    if (!mayKeep || length_ > addressLimit(limitOf)) {
      // The web server reads, or refuses, what follows.
      phase_ = Phase::Ready;
      return;
    }
    if (portalbody::hasRoom(int64_t(length_), room)) {
      body_ = static_cast<uint8_t*>(malloc(size_t(length_)));
    }
    if (!body_) {
      refuse(portalbody::Verdict::NoMemory);
      return;
    }
    bodyLen_ = size_t(length_);
    start_ = now;   // the clock of the body starts
    phase_ = Phase::Body;
  }

  // Copies bytes of the body. Returns how many bytes of `data` were used.
  size_t takeBody(const uint8_t* data, size_t ready) {
    size_t wanted = bodyLen_ - bodyGot_;
    if (wanted > ready) wanted = ready;
    memcpy(body_ + bodyGot_, data, wanted);
    bodyGot_ += wanted;
    if (bodyGot_ == bodyLen_) phase_ = Phase::Ready;
    return wanted;
  }

  uint8_t* head_ = nullptr;     // the request line and the header lines
  uint8_t* body_ = nullptr;     // the body, when it is kept
  size_t headLen_ = 0;          // bytes in head_
  size_t headRoom_ = 0;         // bytes head_ can hold
  size_t lineStart_ = 0;        // where the line that is arriving starts
  size_t requestLineLen_ = 0;   // the length of the request line in head_
  size_t readAt_ = 0;           // the next byte readHeadByte() gives
  size_t bodyLen_ = 0;          // the length of the body
  size_t bodyGot_ = 0;          // bytes of it that have arrived
  uint64_t length_ = 0;         // what Content-Length said
  uint32_t start_ = 0;          // when the part that is arriving began
  uint32_t lastFeed_ = 0;       // when feed() ran last
#if USP_MINI_PORTAL_DIAG
  HeaderTiming headerTiming_;
#endif
  reqrules::Headers headers_;   // what the header lines said
  Phase phase_ = Phase::Idle;
  bool takesBody_ = false;      // the web server reads a body after this method
  bool headEnded_ = false;      // takeHead() just saw the end of the headers
  portalbody::Verdict refusal_ = portalbody::Verdict::Accept;
};

// Before an answer: is there anyone left to give it to?
//   clientClosed  the client has already closed its side of the connection
//   takesBody     the request is a POST, PUT, PATCH or DELETE
// No for a read request (GET and the like) of a client that has closed.
// Nobody reads that answer, and the ESP8266 core 3.1.2 cannot even write
// it: its send() keeps trying for one second, and the panel does nothing
// else in that second. A client with a short timeout that asked again and
// again kept the panel busy this way: one second for every request it had
// given up, the waiting list stayed full, and alert checks were skipped
// for lack of memory (Ultra, issue #307). A request that changes something
// is still carried out, as before.
inline bool worthAnswering(bool clientClosed, bool takesBody) {
  return !clientClosed || takesBody;
}

// After an answer: may the panel close the connection at once?
//   keepAlive  the client asked to keep the connection ("keep-alive")
//   moreData   the client has already sent more bytes on it
// Yes when the client did not ask to keep it and sent nothing more. The
// answer then said "Connection: close" anyway. The core's handleClient()
// instead waits up to 2 s for the client to close first, and a client that
// waits for the panel to close (as most scripts do) holds the connection,
// and about 5.5 KB of memory, for those 2 s. An alert check in that time
// was skipped for lack of memory (Ultra, issue #131).
inline bool closeAfterAnswer(bool keepAlive, bool moreData) {
  return !keepAlive && !moreData;
}

}  // namespace intake
