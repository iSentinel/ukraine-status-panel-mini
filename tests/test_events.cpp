// Events and reminders of the owner (src/MiniEvents.h): the list format,
// the next time of every kind of event, and which reminder is due.
//
// Run: python3 tools/run_host_tests.py (needs no libraries).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include "../src/MiniEvents.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool good) {
  if (good) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

/** The time of a day and an hour in Kyiv. */
static time_t at(int year, int month, int day, int hour = 0, int minute = 0) {
  return eventTime(year, month, day, hour * 60 + minute);
}
static bool valid(const std::string& list) { return validEventList(list.c_str()); }
static PanelEvent event(const char* line) {
  PanelEvent out;
  if (!readEventLine(line, strlen(line), out)) check(line, false);
  return out;
}

static void testFormat() {
  const PanelEvent e = event("2027-01-05 18:30 w 30 Стоматолог, каб. 5");
  check("all fields are read", e.year == 2027 && e.month == 1 && e.day == 5 && e.minute == 1110 &&
        e.repeat == 'w' && e.before == 30 && std::string(e.text) == "Стоматолог, каб. 5");
  const PanelEvent whole = event("2027-03-08 --:-- y - Mother's birthday");
  check("a whole day without a reminder", whole.minute == -1 && whole.before == -1);
  check("the shortest line", valid("2027-01-05 18:30 n - X"));
  check("no events", valid(""));
  check("two events, with and without the last line end",
        valid("2027-01-05 18:30 n - X\n2027-01-05 18:30 n 0 Y") &&
        valid("2027-01-05 18:30 n - X\n2027-01-05 18:30 n 0 Y\n"));
  const char* const wrong[] = {
      "\n", "text", "2027-01-05 18:30 n -", "2027-01-05 18:30 n - ", "2027-01-05 18:30 n  X",
      "2027-02-29 18:30 n - X", "2027-13-01 18:30 n - X", "2027-00-01 18:30 n - X",
      "2027-04-31 18:30 n - X", "2019-01-05 18:30 n - X", "2100-01-05 18:30 n - X",
      "2027-01-05 24:00 n - X", "2027-01-05 18:60 n - X", "2027-01-05 1 :30 n - X",
      "2027-01-05 18:30 q - X", "2027-01-05 18:30 n 10081 X", "2027-01-05 18:30 n 100000 X",
      "2027-01-05 18:30 n -5 X", "2027-01-05 18:30 n 5m X", "2027-01-05 18:30 n - X\r",
      "2027-01-05 18:30 n - \xff\xff", "2027-01-05 18:30 n - X\n\n2027-01-05 18:30 n - X"};
  for (const char* line : wrong) check(line, !valid(line));
  check("no list at all", !validEventList(nullptr));
  check("the longest reminder", valid("2027-01-05 18:30 n 10080 X"));
  const std::string start = "2027-01-05 18:30 n - ";
  check("a text of 48 bytes", valid(start + std::string(48, 'x')));
  check("a text of 49 bytes is too long", !valid(start + std::string(49, 'x')));
  std::string eight;
  for (int i = 0; i < 8; ++i) eight += start + "X\n";
  check("eight events", valid(eight));
  check("nine events are too many", !valid(eight + start + "X"));
  std::string big;
  for (int i = 0; i < 8; ++i) big += start + std::string(48, 'x') + "\n";
  check("more than 512 bytes", big.size() > kEventListBytes && !valid(big));
}

// The list that tools/calendar_push.py made in its own test
// (tests/test_calendar_push.py): both sides agree on the format.
static void testSample() {
  const std::string here = __FILE__;
  std::ifstream in(here.substr(0, here.rfind('/')) + "/samples/events.txt");
  const std::string list((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  NextEvent out[4];
  check("the list of calendar_push.py is taken", !list.empty() && valid(list) &&
        nextEvents("", list.c_str(), at(2027, 1, 5, 12), out) == 3 && out[1].wholeDay);
}

static void testOnce() {
  const PanelEvent e = event("2027-01-05 18:30 n - X");
  check("before it", eventStart(e, at(2027, 1, 1)) == at(2027, 1, 5, 18, 30));
  check("over at its start", eventStart(e, at(2027, 1, 5, 18, 30)) == 0);
  const PanelEvent whole = event("2027-01-05 --:-- n - X");
  check("a whole day lasts until its end",
        eventStart(whole, at(2027, 1, 5, 23, 59)) == at(2027, 1, 5) &&
        eventStart(whole, at(2027, 1, 6)) == 0);
}

static void testRepeats() {
  const PanelEvent day = event("2027-01-05 18:30 d - X");
  check("daily: not before the first day", eventStart(day, at(2026, 12, 1)) == at(2027, 1, 5, 18, 30));
  check("daily: later today", eventStart(day, at(2027, 5, 9, 18, 29)) == at(2027, 5, 9, 18, 30));
  check("daily: tomorrow, over the end of a year",
        eventStart(day, at(2027, 12, 31, 18, 30)) == at(2028, 1, 1, 18, 30));
  // Summer time in Kyiv begins on 28.03.2027.
  check("daily: the same hour after the change of the clocks",
        eventStart(day, at(2027, 3, 27, 19)) == at(2027, 3, 28, 18, 30));
  const PanelEvent week = event("2027-01-05 18:30 w - X");   // a Tuesday
  check("weekly: the same day of the week",
        eventStart(week, at(2027, 5, 9)) == at(2027, 5, 11, 18, 30));
  check("weekly: a week later once it is over",
        eventStart(week, at(2027, 5, 11, 18, 30)) == at(2027, 5, 18, 18, 30));
  const PanelEvent month = event("2027-01-31 --:-- m - X");
  check("monthly: a month without the 31st is left out",
        eventStart(month, at(2027, 2, 1)) == at(2027, 3, 31));
  check("monthly: over the end of a year", eventStart(month, at(2028, 1, 1)) == at(2028, 1, 31));
  const PanelEvent middle = event("2027-06-15 10:00 m - X");
  check("monthly: next month, over the end of a year",
        eventStart(middle, at(2027, 12, 15, 10)) == at(2028, 1, 15, 10));
  const PanelEvent year = event("2020-03-08 --:-- y - X");
  check("yearly: this year", eventStart(year, at(2027, 3, 8, 12)) == at(2027, 3, 8));
  check("yearly: next year", eventStart(year, at(2027, 3, 9)) == at(2028, 3, 8));
  const PanelEvent leap = event("2024-02-29 --:-- y - X");
  check("29 February: in the next leap year", eventStart(leap, at(2025, 1, 1)) == at(2028, 2, 29));
  const PanelEvent later = event("2030-03-08 --:-- y - X");
  check("yearly: not before the first year", eventStart(later, at(2027, 1, 1)) == at(2030, 3, 8));
}

static void testNext() {
  NextEvent out[4];
  const char* own = "2027-01-09 10:00 n - C\n2027-01-05 18:30 n - A\n2027-01-01 10:00 n - old";
  const char* home = "2027-01-06 --:-- n - B\n2027-02-01 10:00 n - E\n2027-01-20 10:00 n - D";
  const int count = nextEvents(own, home, at(2027, 1, 5, 19, 29), out);
  check("four nearest of both lists, in order", count == 4 && out[0].text[0] == 'A' &&
        out[1].text[0] == 'B' && out[2].text[0] == 'C' && out[3].text[0] == 'D');
  check("a whole day is marked", !out[0].wholeDay && out[1].wholeDay);
  check("an hour after its start an event is gone",
        nextEvents(own, "", at(2027, 1, 5, 19, 30), out) == 1 && out[0].text[0] == 'C');
  check("no events", nextEvents("", "", at(2027, 1, 5), out) == 0);
}

static void testReminders() {
  ReminderMark mark;
  const time_t start = at(2027, 1, 5, 18, 30);
  const auto due = [&](time_t now) { return ReminderSearch(mark, now).offer(start, 30, "Dentist"); };
  check("not yet", !due(start - 1801));
  check("due", due(start - 1800));
  check("still due while nothing showed it", due(start + 299));
  check("too late", !due(start + 300));
  ReminderSearch search(mark, start - 100);
  check("nothing found before the first offer", !search.found());
  check("due again", search.offer(start, 30, "Dentist") && search.found());
  search.shown();
  check("shown only once", !due(start - 90));

  check("no reminder wanted", !ReminderSearch(mark, start).offer(start + 60, -1, "Dentist"));

  ReminderMark later;   // switched on after the moment of the reminder
  check("nothing from before the panel was switched on",
        !ReminderSearch(later, start - 600).offer(start, 30, "X"));
  ReminderMark exact;   // switched on just at it
  check("due at the first search", ReminderSearch(exact, start - 1800).offer(start, 30, "X"));
  ReminderMark early;
  ReminderSearch(early, start - 7200);
  ReminderSearch order(early, start);
  check("the earliest one comes first",
        order.offer(start + 600, 20, "B") && order.offer(start + 600, 30, "A") &&
        !order.offer(start + 600, 15, "C"));
}

// One look at the lists, as MiniMode::remindEvents() does it: the reminder
// of `now` is shown. All events of these tests start at half past six and
// are reminded of at six. Returns its text, "" when there is none.
static std::string remind(ReminderMark& mark, std::initializer_list<const char*> events) {
  const time_t start = at(2027, 1, 5, 18, 30);
  ReminderSearch search(mark, start - 1800);
  std::string shown;
  for (const char* text : events) if (search.offer(start, 30, text)) shown = text;
  if (search.found()) search.shown();
  return shown;
}

// Reminders of the same moment while the lists change in between: each
// event is reminded of once, whatever its place in the lists.
static void testChangedLists() {
  ReminderMark both;
  check("two at the same moment, one after the other",
        remind(both, {"A", "B"}) == "A" && remind(both, {"A", "B"}) == "B" &&
        remind(both, {"A", "B"}).empty());
  ReminderMark order;
  check("another order of the list",
        remind(order, {"A", "B", "C"}) == "A" && remind(order, {"C", "B", "A"}) == "C" &&
        remind(order, {"B", "A", "C"}) == "B" && remind(order, {"C", "A", "B"}).empty());
  ReminderMark removed;
  check("an event that was shown is removed",
        remind(removed, {"A", "B", "C"}) == "A" && remind(removed, {"B", "C"}) == "B" &&
        remind(removed, {"C"}) == "C" && remind(removed, {"A", "B", "C"}).empty());
  ReminderMark added;
  check("an event is added in front of those shown",
        remind(added, {"B"}) == "B" && remind(added, {"A", "B"}) == "A" &&
        remind(added, {"A", "B"}).empty());
  ReminderMark twice;
  check("the same event in both lists comes once",
        remind(twice, {"A", "A"}) == "A" && remind(twice, {"A", "A"}).empty());
  ReminderMark many;
  // All that can be due together: 8 + 8 events, a session and 4 matches.
  const std::initializer_list<const char*> full = {
      "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K",
      "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U"};
  std::string all;
  for (int i = 0; i < 25; ++i) all += remind(many, full);
  check("all of one moment, none twice", full.size() == kReminderSameMoment &&
        all == "ABCDEFGHIJKLMNOPQRSTU");
  check("no room left: a new one is left out, none is repeated",
        remind(many, {"V", "A", "U"}).empty());
  const time_t start = at(2027, 1, 5, 18, 31);
  check("the next moment has room again",
        ReminderSearch(many, start).offer(start, 30, "1"));
}

// The same text at another time is another event: a changed start, or the
// next day of one that repeats.
static void testMovedEvent() {
  const time_t start = at(2027, 1, 5, 18, 30);
  ReminderMark mark;
  ReminderSearch first(mark, start);
  check("an event at its start", first.offer(start, 0, "Pill"));
  first.shown();
  check("moved to a later start",
        !ReminderSearch(mark, start + 60).offer(start, 0, "Pill") &&
        ReminderSearch(mark, start + 60).offer(start + 600, 10, "Pill"));
  check("the next day again", ReminderSearch(mark, start + 86400).offer(start + 86400, 0, "Pill"));
}

/**
 * Every reminder of the event `line` between two times, as "day hour:minute"
 * by the panel's clock. The panel looks once a minute, but not in the
 * `alert` hours of day `alertDay`.
 */
static std::string reminded(const char* line, time_t from, time_t until, int alertDay = 0,
                            int alertFrom = 0, int alertUntil = 0) {
  const PanelEvent e = event(line);
  ReminderMark mark;
  std::string all;
  for (time_t now = from; now <= until; now += 60) {
    struct tm local;
    localtime_r(&now, &local);
    if (local.tm_mday == alertDay && local.tm_hour >= alertFrom && local.tm_hour < alertUntil)
      continue;
    ReminderSearch search(mark, now);
    const time_t start = search.offerEvent(e);
    if (!start) continue;
    struct tm day;
    localtime_r(&start, &day);
    char text[48];
    snprintf(text, sizeof(text), "%d %02d:%02d for %d %02d:%02d; ", local.tm_mday, local.tm_hour,
             local.tm_min, day.tm_mday, day.tm_hour, day.tm_min);
    all += text;
    search.shown();
  }
  return all;
}

/** Check the reminders of one event; name those that came when they differ. */
static void checkReminded(const char* what, const std::string& came, const char* wanted) {
  check(what, came == wanted);
  if (came != wanted) std::printf("  came:   %s\n  wanted: %s\n", came.c_str(), wanted);
}

// A reminder as long before as the event repeats, or longer: the one of the
// next time is due while this time is not over yet.
static void testLongReminders() {
  checkReminded("a whole day, daily, a day before",
                reminded("2027-01-02 --:-- d 1440 X", at(2027, 1, 1), at(2027, 1, 4)),
                "1 09:00 for 2 09:00; 2 09:00 for 3 09:00; 3 09:00 for 4 09:00; ");
  checkReminded("a time, daily, a day before",
                reminded("2027-01-02 15:00 d 1440 X", at(2027, 1, 1), at(2027, 1, 4)),
                "1 15:00 for 2 15:00; 2 15:00 for 3 15:00; 3 15:00 for 4 15:00; ");
  checkReminded("daily, a week before",
                reminded("2027-01-02 15:00 d 10080 X", at(2027, 1, 3), at(2027, 1, 5)),
                "3 15:00 for 10 15:00; 4 15:00 for 11 15:00; ");
  checkReminded("weekly, a week before",
                reminded("2027-01-05 --:-- w 10080 X", at(2027, 1, 1), at(2027, 1, 20)),
                "5 09:00 for 12 09:00; 12 09:00 for 19 09:00; 19 09:00 for 26 09:00; ");
  checkReminded("two were due during an alert: the one still to come is shown",
                reminded("2027-01-02 15:00 d 1440 X", at(2027, 1, 1), at(2027, 1, 3), 2, 14, 20),
                "1 15:00 for 2 15:00; 2 20:00 for 3 15:00; ");
  checkReminded("not from before the panel was switched on",
                reminded("2027-01-02 --:-- d 1440 X", at(2027, 1, 5, 9, 1), at(2027, 1, 6, 9)),
                "6 09:00 for 7 09:00; ");
  checkReminded("no reminder wanted",
                reminded("2027-01-02 --:-- d - X", at(2027, 1, 1), at(2027, 1, 4)), "");
}

// The clocks change on 28.03.2027 and 31.10.2027 in the night: the reminder
// of a whole day keeps its hour, before the change and after it.
static void testRemindersOfClockChange() {
  checkReminded("summer time begins",
                reminded("2027-03-28 --:-- n 0 X", at(2027, 3, 27), at(2027, 3, 29)),
                "28 09:00 for 28 09:00; ");
  checkReminded("summer time ends",
                reminded("2027-10-31 --:-- n 0 X", at(2027, 10, 30), at(2027, 11, 1)),
                "31 09:00 for 31 09:00; ");
  checkReminded("a day before summer time begins",
                reminded("2027-03-28 --:-- n 1440 X", at(2027, 3, 26), at(2027, 3, 29)),
                "27 09:00 for 28 09:00; ");
  checkReminded("a day before summer time ends",
                reminded("2027-10-31 --:-- n 1440 X", at(2027, 10, 29), at(2027, 11, 1)),
                "30 09:00 for 31 09:00; ");
  checkReminded("a week before, daily, over the change",
                reminded("2027-03-20 --:-- d 10080 X", at(2027, 3, 26), at(2027, 3, 29)),
                "26 09:00 for 2 09:00; 27 09:00 for 3 09:00; 28 09:00 for 4 09:00; ");
}

// eventTime() gives what mktime() gives, on every hour of two years. The
// hours a clock change skips or repeats have no single answer: left out.
static void testTimeOfZones() {
  const char* const zones[] = {"EET-2EEST,M3.5.0/3,M10.5.0/4", "UTC0", "IST-5:30",
                               "EST5EDT,M3.2.0,M11.1.0", "AEST-10AEDT,M10.1.0,M4.1.0/3",
                               "<+14>-14", "<-11>11"};
  int wrong = 0;
  for (const char* zone : zones) {
    setenv("TZ", zone, 1);
    tzset();
    for (int hour = 0; hour < 2 * 366 * 24; ++hour) {
      struct tm local = {};
      local.tm_year = 2027 - 1900;
      local.tm_mday = 1;
      local.tm_hour = hour;
      local.tm_isdst = -1;
      const time_t right = mktime(&local);
      struct tm before, after;
      const time_t earlier = right - 7200, later = right + 7200;
      localtime_r(&earlier, &before);
      localtime_r(&later, &after);
      if (before.tm_isdst != after.tm_isdst) continue;
      wrong += eventTime(2027, 1, 1, hour * 60) != right;
    }
  }
  check("eventTime() is mktime() in seven zones", !wrong);
}

int main() {
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();
  testFormat();
  testSample();
  testOnce();
  testRepeats();
  testNext();
  testReminders();
  testChangedLists();
  testMovedEvent();
  testLongReminders();
  testRemindersOfClockChange();
  testTimeOfZones();
  if (failed) std::printf("%d checks failed\n", failed);
  else std::puts("all checks passed");
  return failed ? 1 : 0;
}
