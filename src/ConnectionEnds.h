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
  MadeWay = 2,        // it had sent nothing and was aside (SilentClient.h):
                      // another silent client or an alert check needed the
                      // room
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
  uint32_t openMs = 0;   // how long ago the panel had first taken it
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

// What is known about the connections the panel holds, and the last bad ends.
class Log {
 public:
  static constexpr uint8_t kKept = 4;

  // One look of the panel at its web page: notes how long the last pause
  // was. `download` is the last download before this look.
  void look(uint32_t now, char download) {
    const uint32_t away = now - lastLook_;
    lastLook_ = now;
    notePause(hand_, away, download);
    if (aside_.held) notePause(aside_, away, download);
  }

  // The panel takes the next connection, from port `port` of the client.
  void take(uint32_t now, uint16_t port) {
    hand_.held = true;
    hand_.port = port;
    hand_.takenAt = now;
  }

  // The connection in hand is put aside (SilentClient.h). drop() follows.
  void putAside() { aside_ = hand_; }

  // The panel takes the connection that is aside in hand again.
  void takeBack() {
    hand_ = aside_;
    aside_ = Held();
  }

  // The connection in hand and the one aside change places.
  void swapAside() {
    const Held hand = hand_;
    hand_ = aside_;
    aside_ = hand;
  }

  // The panel is done with the connection in hand, whichever way it ended.
  void drop() { hand_ = Held(); }

  // The connection in hand ended badly. Only its first reason counts: the
  // ones after it are its consequences. `at` carries what the caller knows:
  // why, link, code, bytes, heap and block.
  void note(uint32_t now, const End& at) {
    if (!hand_.held || hand_.noted) return;
    hand_.noted = true;
    keep(now, at, hand_);
  }

  // The same for the connection that is aside; it is closed with this.
  void noteAside(uint32_t now, const End& at) {
    if (aside_.held) keep(now, at, aside_);
    aside_ = Held();
  }

  // Bad ends since the panel started.
  uint32_t count() const { return count_; }
  // How many of them are kept.
  uint8_t size() const { return count_ < kKept ? uint8_t(count_) : kKept; }
  // A kept one: 0 is the newest.
  const End& newest(uint8_t back) const { return kept_[(count_ - 1 - back) % kKept]; }

 private:
  // A connection the panel holds.
  struct Held {
    uint32_t takenAt = 0;
    uint32_t awayMs = 0;
    uint16_t port = 0;
    char download = '-';
    bool held = false;
    bool noted = false;
  };

  static void notePause(Held& one, uint32_t away, char download) {
    if (one.held && away <= one.awayMs) return;
    one.awayMs = away;
    one.download = download;
  }

  // Adds an entry: what the caller knows and what is known about `one`.
  void keep(uint32_t now, const End& at, const Held& one) {
    End& end = kept_[count_ % kKept];
    end = at;
    end.port = one.port;
    end.awayMs = one.awayMs;
    end.download = one.download;
    end.atMs = now;
    end.openMs = now - one.takenAt;
    ++count_;
  }

  End kept_[kKept];
  Held hand_;
  Held aside_;
  uint32_t count_ = 0;
  uint32_t lastLook_ = 0;
};

}  // namespace connends
