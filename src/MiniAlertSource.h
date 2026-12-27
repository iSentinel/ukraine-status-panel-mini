#pragma once
// Which server the panel asks for the alerts of a chosen region.
//
// siren.pp.ua is asked first. When it does not answer, or its answer cannot
// be used, the next check goes to NEPTUN, and siren.pp.ua gets another try
// five minutes later, or sooner when NEPTUN fails as well. A failed check is
// never taken as an all-clear: only the rules of MiniRegionalState.h end an
// alert, whichever server the lists came from.
//
// Only plain C++ here: tests/test_alert_source.cpp.
#include <stdint.h>

namespace uspmini {
/** The servers of the alert checks. Kyiv has a server of its own. */
enum class AlertServer : uint8_t { Kyiv, Siren, Neptun };

/** How an alert check ended. */
struct AlertCheckEnd {
  bool ok=false;         // the answer was read and understood
  int status=0;          // HTTP code; negative without an answer, 0: not sent
  bool noMemory=false;   // not sent for lack of memory
  bool tooLarge=false;   // the same server is asked again with a larger buffer
};

class AlertSource {
 public:
  static constexpr uint32_t kSirenRetryMs=300000;   // on NEPTUN before siren.pp.ua is tried
  static constexpr uint32_t kRefusedMs=120000;      // no request after an answer 403 or 429
  static constexpr uint8_t kMemorySkips=2;          // checks without memory before the change

  /** Start again with a new place. `sirenKnowsPlace`: see sirenDistrict(). */
  void reset(bool sirenKnowsPlace) {
    *this=AlertSource{};
    sirenKnows_=sirenKnowsPlace;
    if(!sirenKnows_)server_=AlertServer::Neptun;
  }
  /** The server in use now. */
  AlertServer server() const { return server_; }

  /** The server for a check that starts now. */
  AlertServer choose(uint32_t now) {
    if(server_==AlertServer::Neptun&&sirenKnows_&&uint32_t(now-since_)>=kSirenRetryMs)
      server_=AlertServer::Siren;
    return server_;
  }

  /**
   * Note the end of a check.
   *
   * @return true when the next check goes to the other server soon, without
   *         the usual pause after an error: this was the first failure in a
   *         row. When both servers fail, the usual pauses stay.
   */
  bool finish(const AlertCheckEnd& end,uint32_t now) {
    const bool first=!failing_;
    if(end.ok) { skips_=0; failing_=false; return false; }
    if(end.noMemory) {
      if(++skips_<kMemorySkips)return false;
    } else if(!end.status||end.tooLarge) return false;
    skips_=0;
    failing_=true;
    if(end.status==403||end.status==429) {
      refused_=server_;
      refusedAt_=now;
    }
    return change(now)&&first;
  }

 private:
  /** Go to the other server, unless it asked for a pause or cannot help. */
  bool change(uint32_t now) {
    const auto other=server_==AlertServer::Siren?AlertServer::Neptun:AlertServer::Siren;
    if(other==AlertServer::Siren&&!sirenKnows_)return false;
    if(refused_==other&&uint32_t(now-refusedAt_)<kRefusedMs)return false;
    server_=other;
    since_=now;
    return true;
  }
  AlertServer server_=AlertServer::Siren;
  AlertServer refused_=AlertServer::Kyiv;   // the last one that refused; Kyiv: none
  bool sirenKnows_=true;
  bool failing_=false;                      // the last check failed
  uint8_t skips_=0;                         // checks in a row without memory
  uint32_t since_=0,refusedAt_=0;
};
}  // namespace uspmini
