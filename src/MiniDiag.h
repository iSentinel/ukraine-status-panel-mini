#pragma once
// The diagnostic firmware: collects the numbers of a report, keeps the
// report in flash and says when it may be sent. The request itself is made
// by MiniClient, in the free time after everything else.
// What is in a report and when it is sent: MiniDiagReport.h. For users:
// docs/DIAG_FIRMWARE.md.

// Only a build with -D USP_MINI_DIAG_REPORTS=1 is the diagnostic firmware.
// Every other build has nothing of this in it.
#ifndef USP_MINI_DIAG_REPORTS
#define USP_MINI_DIAG_REPORTS 0
#endif

#if USP_MINI_DIAG_REPORTS
#include <memory>
#include "MiniDiagReport.h"

struct Settings;

namespace uspmini {

/** The reports. One object for the whole firmware (miniDiag below). */
class MiniDiag {
 public:
  /** Call once at the start, with the files ready: counts this start.
   *  @param crashed  it came after a crash or a watchdog. */
  void begin(bool crashed);
  /** One step, called from the main loop: makes a report when one is due. */
  void service(const Settings& settings);

  /** What to send now. */
  enum class Job : uint8_t { None, Report, Forget };
  Job job(uint32_t now) const;
  /** The request has ended with this HTTP code, a negative number without an
   *  answer, or 0 when it was not sent. */
  void finished(Job job, int status, uint32_t now);

  /** The owner wants the data on the server deleted. The wish is kept in
   *  flash until the server has done it. False: it could not be kept. */
  bool askForget();
  bool forgetting() const { return state_.waiting == kDiagForget; }
  /** Delete everything about the reports: the panel gets a new number at
   *  the next start. False: a file is still there. */
  bool clear();

  const DiagState& state() const { return state_; }
  int lastStatus() const { return status_; }        // 0: nothing sent yet
  /** Seconds since the server took a report, -1: none since the start. */
  int32_t takenAgoSec(uint32_t now) const { return taken_ ? int32_t((now - takenAt_) / 1000) : -1; }

 private:
  void newNumber();
  void saveState();
  bool forgotten();
  bool makeReport(const Settings& settings, uint32_t now);
  void collect(const Settings& settings, DiagData& out);
  void noteHour(uint32_t now);

  DiagState state_ = {};
  DiagTimer timer_;
  DiagCounters before_;          // at the last report
  uint32_t madeSec_ = 0;         // seconds since the start at the last report
  uint32_t reports_ = 0;         // made since the start
  uint32_t takenAt_ = 0, triedAt_ = 0;
  uint32_t hourAt_ = 0, hourDrops_ = 0;   // the hour that is counted now
  int status_ = 0;
  bool unsaved_ = false;         // state_ is not in flash yet: nothing is made or sent
  bool ready_ = false, taken_ = false, tried_ = false, laterHour_ = false;
};
extern MiniDiag miniDiag;

// The file of the last report, as it was or will be sent.
#define USP_DIAG_REPORT_FILE "/diag-report.json"

}  // namespace uspmini
#endif  // USP_MINI_DIAG_REPORTS
