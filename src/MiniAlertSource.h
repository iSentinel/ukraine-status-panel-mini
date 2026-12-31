#pragma once
// Which server the panel asks for the alerts of the chosen place.
//
//   place                                  main server     backup
//   the city of Kyiv                       Kyiv Digital    siren.pp.ua
//   any other region or district           siren.pp.ua     NEPTUN
//   a district siren.pp.ua does not know   NEPTUN          none
//
// When the main server does not answer, or its answer cannot be used, the
// next check goes to the backup, and the main one gets another try two
// minutes later, or sooner when the backup fails as well. For Kyiv the backup
// is asked twice before that: siren.pp.ua is often silent for some seconds.
// A failed check is never taken as an all-clear. The lists of siren.pp.ua and
// NEPTUN end an alert only by the rules of MiniRegionalState.h.
//
// Only plain C++ here: tests/test_alert_source.cpp.
#include <stdint.h>

namespace uspmini {
/** The servers of the alert checks. Kyiv is Kyiv Digital, for that city only. */
enum class AlertServer : uint8_t { Kyiv, Siren, Neptun };
/** One bit for each server, for a set of servers. */
constexpr uint8_t serverBit(AlertServer server) { return uint8_t(1u<<uint8_t(server)); }

/** How an alert check ended. */
struct AlertCheckEnd {
  bool ok=false;         // the answer was read and understood
  int status=0;          // HTTP code; negative without an answer, 0: not sent
  bool noMemory=false;   // not sent for lack of memory
  bool tooLarge=false;   // the same server is asked again with a larger buffer
};

class AlertSource {
 public:
  static constexpr uint32_t kReturnMs=120000;       // on the backup before the main one is tried
  static constexpr uint32_t kRestMs=120000;         // no check after an answer 403 or 429
  static constexpr uint32_t kSoonMs=5000;           // the pause before the other server
  static constexpr uint8_t kMemorySkips=2;          // checks without memory before the change

  /** Start again with a new place.
   *  @param main   the server that is asked first
   *  @param backup the one that stands in; the same as `main`: none
   *  A server that asked for a pause keeps it: it counts our requests, not
   *  our places. */
  void reset(AlertServer main,AlertServer backup) {
    main_=server_=main;
    backup_=backup;
    failing_=askedAgain_=false;
    skips_=0;
  }
  /** The server in use now. */
  AlertServer server() const { return server_; }
  /** All servers that know the place (serverBit()). */
  uint8_t servers() const {
    return uint8_t(serverBit(main_)|serverBit(backup_));
  }

  /** True when some server may be asked now. Call it on every pass of the
   *  main loop: it also forgets pauses that are over. */
  bool ready(uint32_t now) {
    for(Rest& rest:rests_)rest.tick(now);
    return usable(main_)||usable(backup_);
  }

  /** True while NEPTUN gets no alert check because it asked for a pause. The
   *  alert map asks the same server and waits too. */
  bool neptunRests(uint32_t now) const {
    const Rest& rest=rests_[uint8_t(AlertServer::Neptun)];
    return rest.on&&uint32_t(now-rest.at)<kRestMs;
  }

  /** The server for a check that starts now. Only after ready(). */
  AlertServer choose(uint32_t now) {
    const bool mainAgain=server_!=main_&&uint32_t(now-since_)>=kReturnMs;
    if((mainAgain||!usable(server_))&&usable(other()))change(now);
    return server_;
  }

  /**
   * Note the end of a check.
   *
   * @param usual the usual pause after such an end, in ms
   * @return the pause before the next check, in ms. It is short when this
   *         was the first failure in a row and the other server is next, or
   *         when the backup of Kyiv is asked again, and never ends before
   *         the next server may be asked.
   */
  uint32_t finish(const AlertCheckEnd& end,uint32_t now,uint32_t usual) {
    ready(now);
    if(end.ok) { skips_=0; failing_=askedAgain_=false; return usual; }
    if(end.noMemory) {
      if(++skips_<kMemorySkips)return usual;
    } else if(!end.status||end.tooLarge) return usual;
    const bool first=!failing_;
    skips_=0;
    failing_=true;
    if(end.status==403||end.status==429)restOf(server_).start(now);
    if(main_==AlertServer::Kyiv&&server_==backup_&&!askedAgain_&&usable(server_)) {
      askedAgain_=true;
      return kSoonMs;
    }
    if(other()!=server_&&usable(other())) {
      change(now);
      return first?kSoonMs:usual;
    }
    // The other one cannot help now. When both rest, wait for the first of them.
    if(!usable(server_)&&restOf(other()).left(now)<restOf(server_).left(now))change(now);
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
  AlertServer other() const { return server_==main_?backup_:main_; }
  /** Go over to the other server. */
  void change(uint32_t now) {
    server_=other();
    since_=now;
    askedAgain_=false;
  }
  Rest& restOf(AlertServer server) { return rests_[uint8_t(server)]; }
  bool usable(AlertServer server) { return !restOf(server).on; }
  AlertServer main_=AlertServer::Kyiv,backup_=AlertServer::Siren,server_=main_;
  bool failing_=false;    // the last check failed
  bool askedAgain_=false; // the backup of Kyiv has had its second try
  uint8_t skips_=0;       // checks in a row without memory
  uint32_t since_=0;      // when the server was changed last
  Rest rests_[3];         // each server has a pause of its own
};
}  // namespace uspmini
