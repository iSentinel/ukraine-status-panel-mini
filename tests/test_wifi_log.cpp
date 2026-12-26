// Host test for WifiLog.h: the Wi-Fi event journal kept across restarts
// (issue 42).
#include <cassert>
#include <cstdio>
#include <cstring>

#include "WifiLog.h"

namespace wl = wifilog;

// Stand-in for the RTC words: a plain array that keeps its contents
// between "boots" as long as the test does not touch it.
struct ArrayStore {
  uint32_t w[wl::kWords] = {};
  uint32_t read(unsigned i) { return w[i]; }
  void write(unsigned i, uint32_t v) { w[i] = v; }
};

// The 128 RTC user words of the ESP8266 and a view of them that starts at
// one word, as Platform.cpp gives the journal words 43..75.
static const unsigned kJournalWord = 43;   // Platform.cpp, WIFI_LOG_WORD
static const unsigned kFlagWord = 42;      // spare word, used by later code
static const unsigned kCrashWord = 76;     // CrashRecord.h, CRASH_RTC_WORD
static const uint32_t kOldMagic = 0x574C4731;   // layout 1, words 42..75

struct RtcView {
  uint32_t* rtc;
  unsigned first;
  uint32_t read(unsigned i) { return rtc[first + i]; }
  void write(unsigned i, uint32_t v) { rtc[first + i] = v; }
};

// Packing and unpacking give back the same fields; long uptimes stop at 65535 s.
static void packRoundTrip() {
  const uint32_t w = wl::pack(1234, wl::kDisc, 5, 15);
  assert(wl::seconds(w) == 1234 && wl::type(w) == wl::kDisc);
  assert(wl::boot(w) == 5 && wl::value(w) == 15);
  assert(wl::seconds(wl::pack(200000, wl::kBoot, 0, 0)) == 0xFFFF);
}

// Random RTC contents (after a power cut) start an empty journal at boot 0.
static void randomContentsStartEmpty() {
  ArrayStore st;
  for (auto& v : st.w) v = 0xA5A5A5A5;
  assert(!wl::valid(st) && wl::count(st) == 0);
  assert(wl::begin(st) == 0);
  assert(wl::valid(st) && wl::count(st) == 0);
}

// Without begin() nothing is written, so random RTC words stay untouched.
static void addWithoutBeginWritesNothing() {
  ArrayStore st;
  wl::add(st, 1, wl::kBoot, 0);
  for (auto v : st.w) assert(v == 0);
}

// Events survive a restart; the boot number goes up and wraps after 7.
static void eventsSurviveRestart() {
  ArrayStore st;
  wl::begin(st);
  wl::add(st, 0, wl::kBoot, 4);
  wl::add(st, 30, wl::kFail, 10);
  assert(wl::begin(st) == 1);   // the "restart": same words, new boot
  wl::add(st, 0, wl::kBoot, 4);
  assert(wl::count(st) == 3);
  assert(wl::boot(wl::at(st, 0)) == 0 && wl::boot(wl::at(st, 2)) == 1);
  for (int i = 0; i < 6; i++) wl::begin(st);
  assert(wl::begin(st) == 0);   // 1 + 7 boots wraps to 0
}

// With more than kSlots events the oldest are dropped, order stays oldest first.
static void ringKeepsNewest() {
  ArrayStore st;
  wl::begin(st);
  for (unsigned i = 0; i < wl::kSlots + 5; i++) wl::add(st, i, wl::kDisc, uint8_t(i));
  assert(wl::count(st) == wl::kSlots);
  assert(wl::value(wl::at(st, 0)) == 5);
  assert(wl::value(wl::at(st, wl::kSlots - 1)) == wl::kSlots + 4);
}

// The text for /api/status names the boot, the time, the event and the value.
static void textLine() {
  char buf[wl::kTextSize];
  wl::text(wl::pack(12, wl::kDisc, 3, 4), buf, sizeof(buf));
  assert(strcmp(buf, "b3 +12s disc 4") == 0);
  wl::text(wl::pack(65535, wl::kApClient, 7, 255), buf, sizeof(buf));
  assert(strcmp(buf, "b7 +65535s apclient 255") == 0);
  wl::text(wl::pack(2, wl::kFound, 1, 14), buf, sizeof(buf));
  assert(strcmp(buf, "b1 +2s found 14") == 0);
  wl::text(wl::pack(190, wl::kKeep, 1, 31), buf, sizeof(buf));
  assert(strcmp(buf, "b1 +190s keep 31") == 0);
  wl::text(wl::pack(1, 31, 0, 0), buf, sizeof(buf));
  assert(strcmp(buf, "b0 +1s ? 0") == 0);
}

// The filter writes a disconnect only when its reason changes, but counts all.
static void filterSkipsRepeats() {
  wl::AttemptFilter f;
  assert(f.disconnect(4));
  assert(!f.disconnect(4));
  assert(f.disconnect(15));
  assert(f.disconnects == 3);
  assert(f.associated(3) && !f.associated(3) && f.associated(1));
  for (int i = 0; i < 300; i++) f.disconnect(15);
  assert(f.disconnects == 255);   // stops, does not wrap to 0
  f.reset();
  assert(f.disconnects == 0 && f.disconnect(15));
}

// A store that loses every write after the first `left` ones: a reset in
// the middle of add().
struct CutStore : ArrayStore {
  int left = 1000;
  void write(unsigned i, uint32_t v) {
    if (left-- > 0) w[i] = v;
  }
};

// A reset between the event word and the state word loses only that event.
static void cutAddKeepsJournalValid() {
  CutStore st;
  wl::begin(st);
  wl::add(st, 1, wl::kBoot, 4);
  st.left = 1;   // the event word is written, the state word is not
  wl::add(st, 2, wl::kJoin, 0);
  assert(wl::valid(st) && wl::count(st) == 1);
  assert(wl::type(wl::at(st, 0)) == wl::kBoot);
}

// The same with all slots used: the journal stays valid and full, the new
// event takes the oldest one's place.
static void cutAddOnFullRing() {
  CutStore st;
  wl::begin(st);
  for (unsigned i = 0; i < wl::kSlots; i++) wl::add(st, i, wl::kDisc, uint8_t(i));
  st.left = 1;
  wl::add(st, 99, wl::kFail, 7);
  assert(wl::valid(st) && wl::count(st) == wl::kSlots);
  assert(wl::type(wl::at(st, 0)) == wl::kFail);
  assert(wl::value(wl::at(st, 1)) == 1);
}

// The magic has the unused event type 31, so no stored event equals it.
static void magicIsNeverAnEvent() {
  assert(wl::type(wl::kMagic) == 31 && wl::kMagic != kOldMagic);
  assert(kJournalWord + wl::kWords <= kCrashWord);
}

// After an update from layout 1 (journal at word 42) the journal at word 43
// is not valid and starts empty, whatever the old events were.
static void oldLayoutStartsEmpty() {
  uint32_t rtc[128] = {};
  RtcView old{rtc, kFlagWord};
  old.write(0, kOldMagic);
  old.write(1, wl::state(5, 2, 5));
  for (unsigned i = 0; i < wl::kSlots + 1; i++) old.write(2 + i, wl::pack(i, wl::kDisc, 2, 15));
  RtcView now{rtc, kJournalWord};
  assert(!wl::valid(now));
  wl::begin(now);
  assert(wl::valid(now) && wl::count(now) == 0);
}

// Going back to a layout 1 build: its check (magic in word 42, next slot
// below 32) does not accept the layout 2 journal, so it starts empty too.
static void rollbackSeesNoJournal() {
  uint32_t rtc[128] = {};
  rtc[kFlagWord] = kOldMagic;   // left over from before the update
  RtcView now{rtc, kJournalWord};
  wl::begin(now);
  const uint32_t oldState = rtc[kFlagWord + 1];   // the new magic
  assert(!(rtc[kFlagWord] == kOldMagic && wl::stateNext(oldState) < 32));
}

// The journal writes only words 43..75: a value in the spare word 42 and
// the crash record from word 76 stay as they were, and 42 does not upset it.
static void journalKeepsToItsWords() {
  uint32_t rtc[128];
  for (auto& v : rtc) v = 0x5A5A5A5A;
  rtc[kFlagWord] = 1;
  RtcView now{rtc, kJournalWord};
  wl::begin(now);
  for (unsigned i = 0; i < 3 * wl::kSlots; i++) {
    wl::add(now, i, wl::kJoin, uint8_t(i));
    rtc[kFlagWord] = i;   // other code writes word 42 in between
  }
  wl::begin(now);
  assert(wl::valid(now) && wl::count(now) == wl::kSlots);
  for (unsigned i = 0; i < 128; i++)
    if (i < kJournalWord || i >= kJournalWord + wl::kWords)
      assert(i == kFlagWord || rtc[i] == 0x5A5A5A5A);
}

// Restart causes are kept in the journal across restarts and read by
// tools/wifi_log_check.py, so each number must stay what it was.
static_assert(wl::kByWebPage == 1, "restart cause 1 changed");
static_assert(wl::kByRetry == 2, "restart cause 2 changed");
static_assert(wl::kByRescue == 3, "restart cause 3 changed");
static_assert(wl::kByDeadLink == 4, "restart cause 4 changed");
static_assert(wl::kByLinkLost == 5, "restart cause 5 changed");

int main() {
  packRoundTrip();
  randomContentsStartEmpty();
  addWithoutBeginWritesNothing();
  eventsSurviveRestart();
  ringKeepsNewest();
  textLine();
  filterSkipsRepeats();
  cutAddKeepsJournalValid();
  cutAddOnFullRing();
  magicIsNeverAnEvent();
  oldLayoutStartsEmpty();
  rollbackSeesNoJournal();
  journalKeepsToItsWords();
  puts("test_wifi_log: all passed");
  return 0;
}
