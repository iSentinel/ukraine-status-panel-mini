// Tries the "new version" reminder (src/MiniUpdateReminder.h) on a computer:
// when it is shown, that it waits while the panel is not quiet (an alert,
// its unknown state, a test alert), that it goes away when such a state
// begins or its version changes, the retry when no memory was free, and
// that its text fits in the four lines of the message card in every
// language (the real font widths and the real line cutting,
// src/MiniNoticeText.h).
// Build: g++ -std=c++17 -Wall -Wextra -I src tests/test_update_reminder.cpp
#include <cstdio>
#include <cstring>
#include "MiniFont.h"         // nextGlyph(): read one UTF-8 character
#include "MiniNoticeText.h"
#include "MiniSmoothFont.h"   // kSmoothText: the font of the message card
#include "MiniUpdateReminder.h"

using uspmini::Alert;
using uspmini::kUpdateReminderMs;
using uspmini::kUpdateReminderRetryMs;
using uspmini::Language;
using uspmini::reminderQuiet;
using uspmini::UpdateReminder;

static int failed = 0;

// Prints one check and counts it when it failed.
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// Ask the reminder at `now` and, when it is due, mark it shown.
static bool show(UpdateReminder& r, uint32_t now, bool quiet, uint32_t revision = 1) {
  if (!r.due(now, true, revision, quiet)) return false;
  r.shown(now);
  return true;
}

// When the reminder is shown, and how alerts hold it back.
static void timing() {
  UpdateReminder r;
  check("no newer version: never shown", !r.due(1000, false, 0, true));
  check("newer version found: shown at once", show(r, 2000, true));
  check("not again a minute later", !show(r, 62000, true));
  const uint32_t next = 2000 + kUpdateReminderMs;
  check("not again a moment before 4 hours", !show(r, next - 1, true));
  check("an alert holds it back", !show(r, next, false));
  check("shown when the alert is over", show(r, next + 60000, true));
  check("the next one counts from then", !show(r, next + kUpdateReminderMs, true));
  check("... and comes 4 hours after it", show(r, next + 60000 + kUpdateReminderMs, true));
}

// A version that goes away, a version found again later, another newer
// version (A -> B), an alert at the moment it is found, the millis() wrap.
static void versions() {
  UpdateReminder r;
  check("shown", show(r, 0, true));
  check("version gone: not shown", !r.due(1000, false, 1, true));
  check("found again: shown at once", show(r, 2000, true, 2));
  check("same version a minute later: not shown", !show(r, 62000, true, 2));
  check("version A -> B: shown at once", show(r, 63000, true, 3));
  UpdateReminder alert;
  check("found during an alert: waits", !show(alert, 0, false));
  check("shown right after the alert", show(alert, 5000, true));
  UpdateReminder wrap;
  check("works across the millis() wrap", show(wrap, 0xFFFFFF00u, true));
  check("... and is not shown again too soon", !show(wrap, 0x100u, true));
}

// No memory for the message: tried again in a minute, not in 4 hours.
static void noMemory() {
  UpdateReminder r;
  check("due", r.due(0, true, 1, true));
  r.failed(0);
  check("not again at once", !r.due(1000, true, 1, true));
  check("tried again after a minute", r.due(kUpdateReminderRetryMs, true, 1, true));
  r.shown(kUpdateReminderRetryMs);
  check("shown: next one in 4 hours", !r.due(2 * kUpdateReminderRetryMs, true, 1, true));
}

// A reminder already on the screen stays only while the panel is quiet
// and its version is still the newer one.
static void whileShown() {
  UpdateReminder r;
  show(r, 0, true, 5);
  const bool clear = reminderQuiet(Alert::Clear, false, false, false);
  check("clear: stays", r.keep(clear, true, 5));
  check("clear -> alert: goes", !r.keep(reminderQuiet(Alert::Active, false, false, false), true, 5));
  check("clear -> old alert: goes", !r.keep(reminderQuiet(Alert::StaleActive, false, false, false), true, 5));
  check("clear -> unknown: goes", !r.keep(reminderQuiet(Alert::Unknown, false, false, false), true, 5));
  check("clear -> test alert: goes", !r.keep(reminderQuiet(Alert::Clear, true, false, false), true, 5));
  check("all clear note: goes", !r.keep(reminderQuiet(Alert::Clear, false, true, false), true, 5));
  check("screen asked: goes", !r.keep(reminderQuiet(Alert::Clear, false, false, true), true, 5));
  check("version gone: goes", !r.keep(clear, false, 5));
  check("another version: goes", !r.keep(clear, true, 6));
}

// Width of `text` in the font of the message card, read from the font
// table (on a computer the table is a plain array). Every character of
// the reminder texts is in the font.
static int cardWidth(const char* text) {
  int width = 0;
  while (*text) {
    const uint16_t cp = uspmini::nextGlyph(text);
    for (unsigned i = 0; i < kSmoothText.count; ++i)
      if (kSmoothText.codes[i] == cp) { width += kSmoothTextGlyphs[i].advance; break; }
  }
  return width;
}

// The longest text of each language fits in a screen message (96 bytes)
// and in the four lines of the card.
static void texts() {
  const char* longest = "999.999.999-dev14-pr";   // 20 characters, the most there is room for
  const uint32_t widest = 0xC0A8FFFEu;            // 192.168.255.254
  const Language langs[] = {Language::Uk, Language::Ru, Language::En};
  const char* names[] = {"Ukrainian", "Russian", "English"};
  for (int i = 0; i < 3; ++i) {
    char out[97], line[97], what[64];
    const int n = uspmini::updateReminderText(langs[i], longest, widest, out, sizeof(out));
    std::snprintf(what, sizeof(what), "%s text fits (%d of 96 bytes)", names[i], n);
    check(what, n > 0 && n <= 96);
    std::snprintf(what, sizeof(what), "%s text fits in 4 lines of the card", names[i]);
    check(what, uspmini::noticeFits(out, line, cardWidth));
  }
  char out[97], line[97];
  uspmini::updateReminderText(Language::Uk, "0.6.2", 0xC0A80114u, out, sizeof(out));
  check("Ukrainian text", !std::strcmp(out, "Нова версія 0.6.2. Оновіть за адресою 192.168.1.20"));
  uspmini::updateReminderText(Language::En, "0.6.2", 0xC0A80132u, out, sizeof(out));
  check("English text", !std::strcmp(out, "New version 0.6.2. Update it at 192.168.1.50"));
  check("width of the first Ukrainian line", cardWidth("Нова версія 0.6.2.") == 176);
  // A line break ends a line that has room for more (the date of an event).
  const char* next = uspmini::noticeLine("29.12 18:54\nA b", line, cardWidth);
  check("a line break ends the line", !std::strcmp(line, "29.12 18:54") && !std::strcmp(next, "A b"));
  // A word wider than the card: kept alone on its line (as /api/notify
  // messages always were drawn), the next word starts the next line, and
  // the text is reported as not fitting.
  const char* wide = "0123456789012345678901234567890123456789 next";
  const char* rest = uspmini::noticeLine(wide, line, cardWidth);
  check("a word wider than the card stays alone on its line",
        !std::strcmp(line, "0123456789012345678901234567890123456789") && !std::strcmp(rest, "next"));
  check("... and is wider than the card", cardWidth(line) > uspmini::kNoticeLineWidth);
  check("a text with a word wider than the card does not fit", !uspmini::noticeFits(wide, line, cardWidth));
  check("a text too long for 4 lines does not fit",
        !uspmini::noticeFits("a b c d e f g h i j k l m n o p q r s t u v w x y z 0 1 2 3 4 5 6 7 8 9 "
                             "aaaa bbbb cccc dddd eeee ffff", line, cardWidth));
}

int main() {
  timing();
  versions();
  noMemory();
  whileShown();
  texts();
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
