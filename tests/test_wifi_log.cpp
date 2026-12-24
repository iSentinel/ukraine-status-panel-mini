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
  puts("test_wifi_log: all passed");
  return 0;
}
