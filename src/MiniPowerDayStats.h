#pragma once
// Today's totals of the observed mains, for the "Plan vs actual" layouts
// of the Power screen (audit F01 and F02).
//
// The totals come from the five-minute history that the panel already keeps
// (MiniPowerHistory.h); nothing new is polled or written to flash.
// The history keeps only the last reading of each five-minute step, so the
// totals are estimates in five-minute steps, not measured minutes; the
// screen marks every length with "~". Rules:
//   - a minute without a clear answer (no reply, no Wi-Fi, the panel was off
//     or not yet started) is "unknown", never "off";
//   - a step counts for its whole five minutes (several readings in one
//     step: the last one wins), except the step of the last reading, which
//     counts only up to that reading; minutes after it are "unknown";
//   - with the "Plan and IP estimate" layout "off" means "the router did
//     not answer for the set delay", an estimate, not a measured voltage;
//     the screen then says "IP ESTIMATE" in place of "DATA";
//   - "off plan" counts only minutes with a known state and a clear plan
//     ("off" or "no outage"); "possible outage", plan gaps and unknown
//     minutes are left out, so it is not a share of the whole day;
//   - on the two days a year when the clocks change, the history is not
//     kept, so the whole day is "unknown".
// Plain code with no screen calls, tested on a computer
// (tests/test_power_day_stats.cpp).
#include "MiniCities.h"        // Language
#include "MiniFlashLabel.h"    // MINI_LABEL_LITERAL()
#include "MiniFlashText.h"     // USP_SNPRINTF()
#include "MiniPowerHistory.h"

// 0 leaves the totals out of a build that has no room for them (NM-TV-154,
// C2 and SDC2, set in platformio.ini); the "Plan vs actual" screen then
// works as before.
#ifndef USP_MINI_POWER_TOTALS
#define USP_MINI_POWER_TOTALS 1
#endif

namespace uspmini {

/** Minutes of today, from midnight up to and including the current one. */
struct PowerDayStats {
  uint16_t on = 0;         // mains seen on
  uint16_t off = 0;        // mains seen off
  uint16_t unknown = 0;    // no clear answer
  uint16_t asPlanned = 0;  // known minutes that agree with a clear plan
  uint16_t offPlan = 0;    // known minutes that disagree with a clear plan

  /** All minutes counted so far today. */
  unsigned total() const { return unsigned(on) + off + unknown; }

  /** Share of today's minutes with a known state, 0 to 100 (rounded down). */
  unsigned coverage() const {
    return total() ? (unsigned(on) + off) * 100u / total() : 0;
  }

  /** True when at least one minute could be compared with the plan. */
  bool compared() const { return asPlanned + offPlan > 0; }
};

/** Adds `length` minutes of one history bin to the totals. */
inline void addPowerBin(PowerDayStats& stats, MeterSample sample, PowerSlot plan,
                        uint16_t length) {
  if (sample == MeterSample::On) stats.on += length;
  else if (sample == MeterSample::Low) stats.off += length;
  else stats.unknown += length;  // Empty or NoReply: not seen, so not "off"
  const auto match = comparePower(plan, sample);
  if (match == PlanMatch::Same) stats.asPlanned += length;
  else if (match == PlanMatch::Different) stats.offPlan += length;
}

/**
 * Totals of day `date` (YYYYMMDD, Kyiv time) from midnight up to minute
 * `minute` (0..1439, the current minute counts in full).
 *
 * `plan` is today's checked plan, or nullptr when it is not known; then
 * nothing is compared. The plan of a bin is the plan at the bin's first
 * minute (outage plans change on whole half hours, bins are 5 minutes).
 */
inline PowerDayStats powerDayStats(const PowerHistory& history, uint32_t date,
                                   int minute, const PowerDay* plan) {
  PowerDayStats stats;
  if (minute < 0 || minute >= 1440) return stats;
  const int step = PowerHistory::minutes;
  // Minute of the last reading today, or -1 when there is none.
  const int last = history.date && history.date == date ? history.latest : -1;
  for (int bin = 0; bin <= minute / step; ++bin) {
    const int start = bin * step;
    // The current step has only run up to the current minute.
    const int end = minute + 1 - start < step ? minute + 1 : start + step;
    // Nothing is known after the last reading, even inside its own step.
    const bool lastStep = last >= 0 && bin == last / step;
    const int known = lastStep && last + 1 < end ? last + 1 : end;
    addPowerBin(stats, history.at(date, bin), plannedAt(plan, start), uint16_t(known - start));
    stats.unknown += uint16_t(end - known);
  }
  return stats;
}

/**
 * What the bottom line of the "Plan vs actual" layouts shows. It takes
 * turns every 8 seconds: the reading now, today's totals, then the time
 * off plan with the share of minutes with data. One small line at a time,
 * so the two lines of totals never crowd each other or the alert footer.
 */
enum class CompareLine : uint8_t { Now, Totals, Plan };

/**
 * The line for second `second` of the day (-1 when the clock is not set).
 * Without the totals in the build (`totals` false) it is always "now".
 */
inline CompareLine compareLine(int second, bool totals) {
  if (!totals || second < 0) return CompareLine::Now;
  return CompareLine((second / 8) % 3);
}

/** Words of the totals lines, in flash on the panel. */
enum class DayWord : uint8_t { On, Off, Unknown, OffPlan, Data, IpEstimate };

/** One word of the totals lines in `lang` (a flash string on the panel). */
inline const char* dayWord(Language lang, DayWord word) {
  const bool uk = lang == Language::Uk, ru = lang == Language::Ru;
  switch (word) {
    case DayWord::On:
      return uk ? MINI_LABEL_LITERAL("Є") : ru ? MINI_LABEL_LITERAL("ЕСТЬ")
                                              : MINI_LABEL_LITERAL("ON");
    case DayWord::Off:
      return uk ? MINI_LABEL_LITERAL("НЕМАЄ") : ru ? MINI_LABEL_LITERAL("НЕТ")
                                                  : MINI_LABEL_LITERAL("OFF");
    case DayWord::Unknown:
      return uk ? MINI_LABEL_LITERAL("НЕВІДОМО") : ru ? MINI_LABEL_LITERAL("НЕЯСНО")
                                                     : MINI_LABEL_LITERAL("UNKNOWN");
    case DayWord::OffPlan:
      return uk ? MINI_LABEL_LITERAL("ПОЗА ПЛАНОМ") : ru ? MINI_LABEL_LITERAL("ВНЕ ПЛАНА")
                                                        : MINI_LABEL_LITERAL("OFF PLAN");
    case DayWord::IpEstimate:
      return uk ? MINI_LABEL_LITERAL("ОЦІНКА IP") : ru ? MINI_LABEL_LITERAL("ОЦЕНКА IP")
                                                      : MINI_LABEL_LITERAL("IP ESTIMATE");
    default:
      return uk ? MINI_LABEL_LITERAL("ДАНІ") : ru ? MINI_LABEL_LITERAL("ДАННЫЕ")
                                                 : MINI_LABEL_LITERAL("DATA");
  }
}

/** Copies one word of the totals lines into `out` (RAM). */
template <size_t N>
void copyDayWord(char (&out)[N], Language lang, DayWord word) {
  copyFlashLabel(out, dayWord(lang, word));
}

/**
 * Writes an estimated length of time as "~H:MM", for example "~9:05" or
 * "~24:00". The "~" says it is counted in five-minute steps.
 */
inline void formatDayLength(char* out, size_t size, unsigned minutes) {
  USP_SNPRINTF(out, size, "~%u:%02u", minutes / 60, minutes % 60);
}

/** First line, for example "Є ~9:10 НЕМАЄ ~3:05 НЕВІДОМО ~2:00". */
inline void formatDayTotals(char* out, size_t size, const PowerDayStats& stats,
                            Language lang) {
  char on[8], off[8], unknown[8], onWord[12], offWord[16], unknownWord[20];
  formatDayLength(on, sizeof(on), stats.on);
  formatDayLength(off, sizeof(off), stats.off);
  formatDayLength(unknown, sizeof(unknown), stats.unknown);
  copyDayWord(onWord, lang, DayWord::On);
  copyDayWord(offWord, lang, DayWord::Off);
  copyDayWord(unknownWord, lang, DayWord::Unknown);
  USP_SNPRINTF(out, size, "%s %s %s %s %s %s", onWord, on, offWord, off,
               unknownWord, unknown);
}

/**
 * Second line, for example "ПОЗА ПЛАНОМ ~0:40  ДАНІ 89%", or with
 * `ipEstimate` (the "Plan and IP estimate" layout) "... ОЦІНКА IP 89%".
 * A dash stands in for the time off plan when no minute could be compared.
 */
inline void formatDayPlan(char* out, size_t size, const PowerDayStats& stats,
                          Language lang, bool ipEstimate) {
  char offPlan[8], planWord[24], dataWord[20];
  if (stats.compared()) formatDayLength(offPlan, sizeof(offPlan), stats.offPlan);
  else USP_SNPRINTF(offPlan, sizeof(offPlan), "%s", "-");
  copyDayWord(planWord, lang, DayWord::OffPlan);
  copyDayWord(dataWord, lang, ipEstimate ? DayWord::IpEstimate : DayWord::Data);
  USP_SNPRINTF(out, size, "%s %s  %s %u%%", planWord, offPlan, dataWord,
               stats.coverage());
}

}  // namespace uspmini
