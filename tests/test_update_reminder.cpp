// Tries the "new version" reminder (src/MiniUpdateReminder.h) on a computer:
// when it is shown, that it waits while the panel is not quiet (an alert),
// and that its text fits in a screen message in every language.
// Build: g++ -std=c++17 -Wall -Wextra -I src tests/test_update_reminder.cpp
#include <cstdio>
#include <cstring>
#include "MiniUpdateReminder.h"

using uspmini::kUpdateReminderMs;
using uspmini::Language;
using uspmini::UpdateReminder;

static int failed = 0;

// Prints one check and counts it when it failed.
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// When the reminder is shown, and how alerts hold it back.
static void timing() {
  UpdateReminder r;
  check("no newer version: never shown", !r.due(1000, false, true));
  check("newer version found: shown at once", r.due(2000, true, true));
  check("not again a minute later", !r.due(62000, true, true));
  const uint32_t next = 2000 + kUpdateReminderMs;
  check("not again a moment before 4 hours", !r.due(next - 1, true, true));
  check("an alert holds it back", !r.due(next, true, false));
  check("shown when the alert is over", r.due(next + 60000, true, true));
  check("the next one counts from then", !r.due(next + kUpdateReminderMs, true, true));
  check("... and comes 4 hours after it", r.due(next + 60000 + kUpdateReminderMs, true, true));
}

// A version that goes away (updated, or the notice is out of date) and a
// version found again later; and an alert at the moment it is found.
static void foundAgain() {
  UpdateReminder r;
  check("shown", r.due(0, true, true));
  check("version gone: not shown", !r.due(1000, false, true));
  check("found again: shown at once", r.due(2000, true, true));
  UpdateReminder alert;
  check("found during an alert: waits", !alert.due(0, true, false));
  check("shown right after the alert", alert.due(5000, true, true));
  UpdateReminder wrap;
  check("works across the millis() wrap", wrap.due(0xFFFFFF00u, true, true));
  check("... and is not shown again too soon", !wrap.due(0x100u, true, true));
}

// The longest text of each language fits in a screen message (96 bytes,
// MiniMode::kNoticeSize without the end mark).
static void texts() {
  const char* longest = "999.999.999-dev14-pr";   // 20 characters, the most there is room for
  const uint32_t widest = 0xC0A8FFFEu;            // 192.168.255.254
  const Language langs[] = {Language::Uk, Language::Ru, Language::En};
  const char* names[] = {"Ukrainian", "Russian", "English"};
  for (int i = 0; i < 3; ++i) {
    char out[97];
    const int n = uspmini::updateReminderText(langs[i], longest, widest, out, sizeof(out));
    char what[64];
    std::snprintf(what, sizeof(what), "%s text fits (%d of 96 bytes)", names[i], n);
    check(what, n > 0 && n <= 96);
  }
  char out[97];
  uspmini::updateReminderText(Language::Uk, "0.6.2", 0xC0A88314u, out, sizeof(out));
  check("Ukrainian text", !std::strcmp(out, "Нова версія 0.6.2. Оновіть за адресою 192.168.131.20"));
  uspmini::updateReminderText(Language::En, "0.6.2", 0xC0A80132u, out, sizeof(out));
  check("English text", !std::strcmp(out, "New version 0.6.2. Update it at 192.168.1.50"));
}

int main() {
  timing();
  foundAgain();
  texts();
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
