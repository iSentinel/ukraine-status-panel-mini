// Reminders to take medicines (src/MiniMeds.h): the list, the state of each
// dose, what the screen gets, and the file with the answers.
//
// Run: python3 tools/run_host_tests.py (tests/host_settings has the files).
#include <LittleFS.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "../src/MiniMeds.h"

HostFs LittleFS;
using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool good) {
  if (good) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}
/** The time of a day in January 2027 in Kyiv; the 4th is a Monday. */
static time_t at(int day, int hour, int minute = 0) {
  return eventTime(2027, 1, day, hour * 60 + minute);
}
static bool valid(const std::string& list) { return validMedList(list.c_str()); }
static const char* const kStart = "1111111 2027-01-01 00:00 ---------- ";
static std::string med(const char* rest) { return std::string(kStart) + rest; }

/** The states of all doses in the order of the list: "ADN". */
static std::string states(const std::string& list, const DoseNotes& notes, time_t now) {
  std::string out;
  DoseWalk walk(list.c_str(), notes, now);
  Dose dose;
  while (walk.next(dose)) out += char(dose.state);
  return out;
}

static void testFormat() {
  const char* line = "1000001 2027-01-05 15:20 2027-01-12 08:00,20:00 Вітамін D|1 таблетка";
  Medicine m;
  char name[kMedTextBytes + 1], dose[kMedTextBytes + 1];
  check("a line is read", readMedLine(line, strlen(line), m));
  m.copy(false, name);
  m.copy(true, dose);
  check("all fields", m.days == 0x41 && m.from == int32_t(dayIndex({2027, 1, 5})) * 1440 + 920 &&
        m.lastDay == dayIndex({2027, 1, 12}) && m.times == 2 && m.minute[1] == 1200 &&
        std::string(name) == "Вітамін D" && std::string(dose) == "1 таблетка");
  check("no medicines", valid(""));
  check("the shortest line, four times", valid(med("08:00 A|")) && valid(med("08:00,09:00,10:00,11:00 A|1")));
  check("the longest texts", valid(med("08:00 ") + std::string(48, 'x') + "|" + std::string(48, 'y')));
  const std::string wrong[] = {
      "\n", "text", med("08:00 A"), med("08:00 |1"), med("08:00 A|1|2"), med("08:00  |"  "\x01"),
      med("24:00 A|1"), med("08:60 A|1"), med("8:00 A|1"), med("08:00, A|1"), med("08:00,08:00 A|1"),
      med("09:00,08:00 A|1"), med("08:00,09:00,10:00,11:00,12:00 A|1"), med("A|1"),
      med("08:00 A|\xff"), med("08:00 A|1\r"), med("08:00 ") + std::string(49, 'x') + "|",
      med("08:00 A|") + std::string(49, 'x'), med("08:00 A|1\n\n") + med("08:00 A|1"),
      "1111112 2027-01-01 00:00 ---------- 08:00 A|1", "1111111 2027-02-29 00:00 ---------- 08:00 A|1",
      "1111111 2027-01-01 00-00 ---------- 08:00 A|1", "1111111 2027-01-01 00:00 2027-13-01 08:00 A|1",
      "1111111 2027-01-01 00:00 --------- 08:00 A|1 "};
  for (const std::string& list : wrong) check(list.c_str(), !valid(list));
  check("no list at all", !validMedList(nullptr));
  std::string eight;
  for (int i = 0; i < 8; ++i) eight += med("08:00 A") + char('0' + i) + "|1\n";
  check("eight medicines, not nine", valid(eight) && !valid(eight + med("08:00 B|1")));
  std::string big;
  for (int i = 0; i < 8; ++i) big += med("08:00 ") + char('0' + i) + std::string(47, 'x') + "|12345\n";
  check("more than 768 bytes", big.size() > kMedListBytes && !valid(big));
}

// An answer names a dose by its time and the key of its name. So two medicines
// with one key must not share a time, whether their names are the same or not.
static void testClash() {
  const std::string one = "Medicine 193", two = "Medicine 263";
  check("two names with one key", doseKey(one.c_str(), one.size()) == doseKey(two.c_str(), two.size()));
  check("not at one time", !valid(med("08:00 Medicine 193|1\n") + med("07:00,08:00 Medicine 263|1")));
  check("nor one name with two doses", !valid(med("08:00 A|1\n") + med("09:00 B|1\n") + med("08:00 A|2")));
  const std::string twice[] = {   // another time, other days, a course after the first one, paused
      med("08:00 A|1\n") + med("20:00 A|2"),
      "1111100 2027-01-01 00:00 ---------- 08:00 A|1\n0000011 2027-01-01 00:00 ---------- 08:00 A|2",
      "1111111 2027-01-01 00:00 2027-01-05 08:00 A|2\n1111111 2027-01-06 00:00 ---------- 08:00 A|1",
      med("08:00 A|1\n") + "0000000 2027-01-01 00:00 ---------- 08:00 A|2"};
  for (const std::string& list : twice) check(list.c_str(), valid(list));
  check("the last day of one is the first of the other",
        !valid("1111111 2027-01-01 00:00 2027-01-05 08:00 A|2\n1111111 2027-01-05 00:00 ---------- 08:00 A|1"));

  // Every dose has its own answer, also after a restart.
  const std::string pairs[] = {med("08:00 Medicine 193|1\n") + med("09:00 Medicine 263|1"), twice[0]};
  const char* const answered[] = {"Medicine 193|1", "A|1"};
  for (int i = 0; i < 2; ++i) {
    check("a list with one key twice", valid(pairs[i]));
    LittleFS = HostFs();
    DoseNotes notes, after;
    DoseWalk walk(pairs[i].c_str(), notes, at(1, 21));
    Dose dose;
    walk.next(dose);
    notes.answer(dose.at, dose.key, DoseState::Taken);
    const std::string now = states(pairs[i], notes, at(1, 21));
    check("the other one is still open", now[0] == 'T' && now.size() == 2 && now[1] != 'T');
    saveAnswer(LittleFS, DoseState::Taken, dose.at, at(1, 21), answered[i]);
    loadAnswers(LittleFS, at(1, 21), after);
    check("the same after a restart", states(pairs[i], after, at(1, 21)) == now);
  }
}

static void testStates() {
  DoseNotes notes;
  const std::string list = med("08:00,14:00,20:00 A|1");
  check("before, at and after the time", states(list, notes, at(1, 7, 59)) == "AAA" &&
        states(list, notes, at(1, 8)) == "DAA" && states(list, notes, at(1, 11, 59)) == "DAA" &&
        states(list, notes, at(1, 12)) == "NAA");
  // The 08:00 of yesterday is older than a day, today's is not confirmed.
  check("a day back, not longer", states(list, notes, at(2, 13, 59)) == "NNNAA");
  check("paused", states("0000000 2027-01-01 00:00 ---------- 08:00 A|1", notes, at(5, 9)).empty());
  const std::string weekday = "1000000 2027-01-01 00:00 ---------- 08:00 A|1";
  check("only on Monday", states(weekday, notes, at(4, 9)) == "D" && states(weekday, notes, at(6, 9)).empty());
  const std::string added = "1111111 2027-01-05 15:20 2027-01-06 08:00,15:20 A|1";
  check("added at 15:20: the morning does not count", states(added, notes, at(5, 16)) == "D");
  check("over after the last day", states(added, notes, at(7, 7)) == "NN" && states(added, notes, at(8, 9)).empty());
}

static void testAnswers() {
  DoseNotes notes;
  const std::string list = med("08:00 A|1\n") + med("08:00 B|1");
  const uint16_t a = doseKey("A", 1);
  notes.later(at(1, 8), a, at(1, 8, 10));
  check("put off for half an hour", states(list, notes, at(1, 8, 39)) == "LD" &&
        states(list, notes, at(1, 8, 40)) == "DD");
  notes.later(at(1, 8), a, at(1, 11, 50));
  check("put off past the four hours: not confirmed", states(list, notes, at(1, 12, 1)) == "NN");
  notes.answer(at(1, 8), a, DoseState::Taken);
  check("only A was taken", states(list, notes, at(1, 9)) == "TD");
  check("the clock is set back: still taken", states(list, notes, at(1, 7)) == "TA");
  notes.answer(at(1, 8), a, DoseState::Skipped);
  check("the answer is corrected", states(list, notes, at(1, 9)) == "SD");
  // 64 later answers push out the oldest one only.
  for (int i = 0; i < 64; ++i) notes.answer(at(2, 0, i), a, DoseState::Taken);
  check("a full list of notes drops the oldest", states(list, notes, at(1, 9)) == "DD");
}

// The clock goes back at 4:00 on 31.10.2027 and forward at 3:00 on 28.03.
static void testClockChange() {
  DoseNotes notes;
  const std::string list = med("03:30 A|1");
  const time_t once = eventTime(2027, 10, 31, 210);
  int fresh = 0;
  time_t shown = 0;
  for (time_t now = once - 7200; now < once + 3 * 3600; now += 60) {
    DoseCheck found;
    checkDoses(list.c_str(), notes, now, shown, found);
    if (found.fresh) { ++fresh; shown = now; }
  }
  check("the hour that comes twice has one dose", fresh == 1);
  check("the hour that is left out has it too",
        states(list, notes, eventTime(2027, 3, 28, 300)).back() == 'D');
}

static void testCheck() {
  DoseNotes notes;
  const std::string list = med("08:00 A|1\n") + med("08:00,08:05 B|2");
  DoseCheck first, again, more, back, late;
  checkDoses(list.c_str(), notes, at(1, 8), 0, first);
  check("two are due and new", first.due == 2 && first.fresh && !first.missed.at);
  checkDoses(list.c_str(), notes, at(1, 8, 1), at(1, 8), again);
  check("shown already", again.due == 2 && !again.fresh);
  checkDoses(list.c_str(), notes, at(1, 8, 5), at(1, 8), more);
  check("another one", more.due == 3 && more.fresh);
  checkDoses(list.c_str(), notes, at(1, 8, 5), at(3, 8), back);
  check("a reminder of the future does not count", back.fresh);
  notes.answer(at(1, 8), doseKey("A", 1), DoseState::Taken);
  checkDoses(list.c_str(), notes, at(1, 12), at(1, 11), late);
  check("one nobody answered", late.missed.at == at(1, 8) && std::string(late.text) == "B|2" && late.due == 1);
}

static void testRows() {
  DoseNotes notes;
  const std::string list = med("08:00,20:00 A|1\n") + med("07:00,13:00,21:00 B|2\n") + med("22:00 C|");
  DoseRow rows[4];
  // 13:30: 13:00 is due, then 20:00, 21:00 and 22:00; the two missed ones
  // of today come last, those of yesterday evening are left out.
  check("the missed ones of today are counted too",
        doseRows(list.c_str(), notes, at(2, 13, 30), false, rows) == 6);
  check("due, then what comes next", rows[0].dose.at == at(2, 13) && rows[1].dose.at == at(2, 20) &&
        rows[2].dose.at == at(2, 21) && rows[3].dose.at == at(2, 22) && *rows[3].line == 'C');
  check("only what is due", doseRows(list.c_str(), notes, at(2, 13, 30), true, rows) == 1);
  notes.answer(at(2, 13), doseKey("B", 1), DoseState::Taken);
  check("an answered one is left out", doseRows(list.c_str(), notes, at(2, 13, 30), true, rows) == 0);
  char line[128];
  DoseWalk walk(list.c_str(), notes, at(1, 8));
  Dose dose;
  walk.next(dose);
  doseLine(dose, walk.medicine(), line, sizeof(line));
  check("a line for the page", std::string(line) == "D " + std::to_string(at(1, 8)) + " " +
        std::to_string(dose.key) + " A|1\n");
}

static void testFile() {
  LittleFS = HostFs();
  const std::string list = med("08:00,09:00,10:00 A|1");
  check("answers are saved", saveAnswer(LittleFS, DoseState::Taken, at(1, 8), at(1, 8, 5), "A|1") &&
        saveAnswer(LittleFS, DoseState::Skipped, at(1, 9), at(1, 9, 5), "A|1"));
  DoseNotes notes;
  loadAnswers(LittleFS, at(1, 10), notes);
  check("and read after a restart", states(list, notes, at(1, 10)) == "TSD");
  // A write that is cut off: not saved, and it does not spoil the next one.
  const size_t before = LittleFS.files["/meds.txt"].size();
  LittleFS.writeLimit = before + 28;
  check("a full disk is noticed", !saveAnswer(LittleFS, DoseState::Taken, at(1, 10), at(1, 10, 5), "A|1"));
  LittleFS.writeLimit = SIZE_MAX;
  DoseNotes cut;
  loadAnswers(LittleFS, at(1, 10, 6), cut);
  check("half a line is no answer", states(list, cut, at(1, 10, 6)) == "TSD");
  check("the next answer", saveAnswer(LittleFS, DoseState::Skipped, at(1, 10), at(1, 10, 7), "A|1"));
  DoseNotes after;
  loadAnswers(LittleFS, at(1, 10, 8), after);
  check("is read", states(list, after, at(1, 10, 8)) == "TSS");
  LittleFS.commits = false;
  check("a write that did not reach the flash",
        !saveAnswer(LittleFS, DoseState::Taken, at(1, 10), at(1, 10, 9), "A|1"));
  LittleFS.commits = true;
  LittleFS.files["/meds.txt"] += "\n\nX 1 2 A|1|\nT\nT x y A|1|\n" + std::string(500, 'T') + "\n";
  DoseNotes junk;
  loadAnswers(LittleFS, at(1, 10, 10), junk);
  check("other lines are left out", states(list, junk, at(1, 10, 10)) == "TSS");
}

static void testFullFile() {
  LittleFS = HostFs();
  const std::string text = std::string(48, 'n') + "|" + std::string(48, 'd');
  int saved = 0;
  while (!LittleFS.exists("/meds-old.txt") && saved < 200)
    saved += saveAnswer(LittleFS, DoseState::Taken, at(1, 0, saved), at(1, 9), text.c_str());
  check("67 of the longest lines fit", saved == 67 && LittleFS.files["/meds-old.txt"].size() <= kMedFileBytes);
  DoseNotes notes;
  loadAnswers(LittleFS, at(1, 9), notes);
  Dose first;
  first.at = at(1, 0, 10);
  first.key = doseKey(text.c_str(), 48);
  notes.look(first, at(1, 9));
  check("both files are read", first.state == DoseState::Taken);
  uint8_t part[100];
  check("parts of a file", readMedFile(LittleFS, true, 0, part, 100) == 100 && part[1] == 'T' &&
        readMedFile(LittleFS, true, kMedFileBytes, part, 100) == 0);
  LittleFS.removesLeft = 1;
  check("a file that stays is noticed", !deleteMedFiles(LittleFS));
  LittleFS.removesLeft = SIZE_MAX;
  check("both are deleted", deleteMedFiles(LittleFS) && LittleFS.files.empty() &&
        readMedFile(LittleFS, false, 0, part, 100) == 0);
}

int main() {
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();
  testFormat();
  testClash();
  testStates();
  testAnswers();
  testClockChange();
  testCheck();
  testRows();
  testFile();
  testFullFile();
  if (failed) std::printf("%d checks failed\n", failed);
  else std::puts("all checks passed");
  return failed ? 1 : 0;
}
