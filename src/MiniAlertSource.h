#pragma once
// Which server the panel asks for the alerts of a chosen region.
//
// One server is the first one: siren.pp.ua for most places, NEPTUN for the
// others (SirenUse). When it does not answer, or its answer cannot be used,
// the next check goes to the other server, and the first one gets another try
// two minutes later, or sooner when the other one fails as well.
// A failed check is never taken as an all-clear: only the rules of
// MiniRegionalState.h end an alert, whichever server the lists came from.
//
// Only plain C++ here: tests/test_alert_source.cpp.
#include <stdint.h>

namespace uspmini {
/** The servers of the alert checks. Kyiv has a server of its own. */
enum class AlertServer : uint8_t { Kyiv, Siren, Neptun };
/** One bit for each server, for a set of servers. */
constexpr uint8_t serverBit(AlertServer server) { return uint8_t(1u<<uint8_t(server)); }

/** What siren.pp.ua is for the chosen place (sirenUse()): it does not know
 *  the place, it stands in for NEPTUN, or it is the first server. */
enum class SirenUse : uint8_t { None, StandIn, First };

/** How an alert check ended. */
struct AlertCheckEnd {
  bool ok=false;         // the answer was read and understood
  int status=0;          // HTTP code; negative without an answer, 0: not sent
  bool noMemory=false;   // not sent for lack of memory
  bool tooLarge=false;   // the same server is asked again with a larger buffer
};

class AlertSource {
 public:
  static constexpr uint32_t kReturnMs=120000;       // on the second server before the first is tried
  static constexpr uint32_t kRestMs=120000;         // no check after an answer 403 or 429
  static constexpr uint32_t kSoonMs=5000;           // the pause before the other server
  static constexpr uint8_t kMemorySkips=2;          // checks without memory before the change

  /** Start again with a new place.
   *  A server that asked for a pause keeps it: it counts our requests, not
   *  our places. */
  void reset(SirenUse use) {
    use_=use;
    server_=first();
    failing_=false;
    skips_=0;
  }
  /** The server in use now. */
  AlertServer server() const { return server_; }
  /** True when siren.pp.ua is the first server for the place. */
  bool sirenFirst() const { return use_==SirenUse::First; }
  /** All servers that know the place (serverBit()). */
  uint8_t servers() const {
    return uint8_t(serverBit(AlertServer::Neptun)|(sirenKnows()?serverBit(AlertServer::Siren):0));
  }

  /** True when some server may be asked now. Call it on every pass of the
   *  main loop: it also forgets pauses that are over. */
  bool ready(uint32_t now) {
    siren_.tick(now);
    neptun_.tick(now);
    return usable(AlertServer::Siren)||usable(AlertServer::Neptun);
  }

  /** The server for a check that starts now. Only after ready(). */
  AlertServer choose(uint32_t now) {
    const bool firstAgain=server_!=first()&&uint32_t(now-since_)>=kReturnMs;
    if((firstAgain||!usable(server_))&&usable(other()))server_=other();
    return server_;
  }

  /**
   * Note the end of a check.
   *
   * @param usual the usual pause after such an end, in ms
   * @return the pause before the next check, in ms. It is short when this
   *         was the first failure in a row and the other server is next, and
   *         never ends before the next server may be asked.
   */
  uint32_t finish(const AlertCheckEnd& end,uint32_t now,uint32_t usual) {
    ready(now);
    if(end.ok) { skips_=0; failing_=false; return usual; }
    if(end.noMemory) {
      if(++skips_<kMemorySkips)return usual;
    } else if(!end.status||end.tooLarge) return usual;
    const bool first=!failing_;
    skips_=0;
    failing_=true;
    if(end.status==403||end.status==429)restOf(server_).start(now);
    if(usable(other())) {
      server_=other();
      since_=now;
      return first?kSoonMs:usual;
    }
    // The other one cannot help now. When both rest, wait for the first of them.
    if(!usable(server_)&&sirenKnows()&&restOf(other()).left(now)<restOf(server_).left(now)) {
      server_=other();
      since_=now;
    }
    const uint32_t left=restOf(server_).left(now);
    return left?left:usual;
  }

 private:
  /** The pause that a server asked for. */
  struct Rest {
    bool on=false;
    uint32_t at=0;
    void start(uint32_t now) { on=true; at=now; }
    void tick(uint32_t now) { if(on&&uint32_t(now-at)>=kRestMs)on=false; }
    uint32_t left(uint32_t now) const { return on?kRestMs-uint32_t(now-at):0; }
  };
  bool sirenKnows() const { return use_!=SirenUse::None; }
  AlertServer first() const { return sirenFirst()?AlertServer::Siren:AlertServer::Neptun; }
  AlertServer other() const {
    return server_==AlertServer::Siren?AlertServer::Neptun:AlertServer::Siren;
  }
  Rest& restOf(AlertServer server) { return server==AlertServer::Siren?siren_:neptun_; }
  bool usable(AlertServer server) {
    return !restOf(server).on&&(server!=AlertServer::Siren||sirenKnows());
  }
  AlertServer server_=AlertServer::Neptun;
  SirenUse use_=SirenUse::StandIn;
  bool failing_=false;    // the last check failed
  uint8_t skips_=0;       // checks in a row without memory
  uint32_t since_=0;      // when the server was changed last
  Rest siren_,neptun_;    // each server has a pause of its own
};
}  // namespace uspmini
