// ConnectionEnds.h - remembers the web page connections that ended badly
// (issue #330, test builds only).
//
// Why: now and then the Ultra closes a firmware upload near its start and
// the sender gets no answer. The panel can let go of a connection in several
// places, and from outside they all look the same. This list says which
// place it was, how far the request had come and how busy the panel was.
//
// Only builds with USP_MINI_PORTAL_DIAG=1 use this file. The list goes out
// with /api/status (statusConnectionEnds() in WebPortal.cpp). It keeps the
// last kKept entries in memory and no text of any request.
//
// No Arduino types, so that tests/test_connection_ends.cpp builds it on a
// computer.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace connends {

// Why the panel let go of a connection.
enum class Why : uint8_t {
  None = 0,
  NothingSent = 1,    // no byte of a request came in time (15 s)
  // 2 was "made way for another client": such a connection is now put aside
  // (SilentClient.h)
  ClientLeft = 3,     // it was gone before its request was complete
  FormStart = 4,      // the form ended before its file started
  FileCut = 5,        // it was gone in the middle of the firmware file
  Refused = 6,        // refused with an answer (`code`); a client that is
                      // still sending may not get to see that answer
  RequestBroken = 7,  // the web server could not read the request
};

// The state of the connection when the panel let go of it.
enum class Link : uint8_t {
  Open = 0,    // the panel closed it
  Closed = 1,  // the client had closed its side
  Lost = 2,    // reset, or dropped by the network library
};

// One connection that ended badly.
struct End {
  uint32_t atMs = 0;     // when it ended (millis())
  uint32_t openMs = 0;   // how long the panel had been busy with it
  uint32_t awayMs = 0;   // the longest pause between two looks at it, with
                         // the pause just before the panel took it
  uint32_t bytes = 0;    // bytes of the firmware file that had arrived
  uint32_t heap = 0;     // free memory, in bytes
  uint32_t block = 0;    // the largest free piece, in bytes
  uint16_t port = 0;     // the port of the client: tells its attempts apart
  uint16_t code = 0;     // the status code of the answer, 0 for none
  Why why = Why::None;
  Link link = Link::Open;
  char download = '-';   // what ran in that pause (LoopDiag.h)
};

// What is known about the connection in hand, and the last bad ends.
class Log {
 public:
  static constexpr uint8_t kKept = 4;

  // One look of the panel at its web page: notes how long the last pause
  // was. `download` is the last download before this look.
  void look(uint32_t now, char download) {
    const uint32_t away = now - lastLook_;
    lastLook_ = now;
    if (inHand_ && away <= current_.awayMs) return;
    current_.awayMs = away;
    current_.download = download;
  }

  // The panel takes the next connection, from port `port` of the client.
  void take(uint32_t now, uint16_t port) {
    inHand_ = true;
    current_.port = port;
    takenAt_ = now;
  }

  // The panel is done with the connection, whichever way it ended.
  void drop() {
    inHand_ = false;
    current_ = End();
  }

  // The connection ended badly. Only the first reason of a connection
  // counts: the ones after it are its consequences. `at` carries what the
  // caller knows: why, link, code, bytes, heap and block.
  void note(uint32_t now, const End& at) {
    if (!inHand_ || current_.why != Why::None) return;
    const End known = current_;
    current_ = at;
    current_.port = known.port;
    current_.awayMs = known.awayMs;
    current_.download = known.download;
    current_.atMs = now;
    current_.openMs = now - takenAt_;
    kept_[count_ % kKept] = current_;
    ++count_;
  }

  // Bad ends since the panel started.
  uint32_t count() const { return count_; }
  // How many of them are kept.
  uint8_t size() const { return count_ < kKept ? uint8_t(count_) : kKept; }
  // A kept one: 0 is the newest.
  const End& newest(uint8_t back) const { return kept_[(count_ - 1 - back) % kKept]; }

 private:
  End kept_[kKept];
  End current_;             // the connection in hand
  uint32_t count_ = 0;
  uint32_t takenAt_ = 0;
  uint32_t lastLook_ = 0;
  bool inHand_ = false;
};

}  // namespace connends
