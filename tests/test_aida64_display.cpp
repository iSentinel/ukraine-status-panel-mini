// Exercise the transient LCD slot together with normal rotation and alerts.
#define USP_MINI_AIDA64 1
#include "MiniAida64Display.h"
#include "MiniRotation.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace uspmini;

static void rotation() {
  Rotation r;
  const uint16_t regular = kTimePageMask | kWeatherPageMask;
  const uint16_t live = regular | kAida64LiveMask;
  assert(savedScreens(live) == regular && visibleScreens(live) == regular);
  assert(screenCount(live) == 3 && screenAt(live, 2) == Page::Aida64);
  assert(r.update(0, regular, 5, false) == Page::Time);
  assert(r.update(5000, regular, 5, false) == Page::Weather);
  assert(r.update(7000, live, 5, false) == Page::Weather);
  assert(r.update(10000, live, 5, false) == Page::Aida64);
  assert(r.update(10001, regular, 5, false) == Page::Time);
  assert(!r.show(10002, regular, Page::Aida64));
  Page page;
  assert(pageByName("aida64", page) && page == Page::Aida64);
  assert(r.show(10003, live, page));
  assert(r.update(10004, live, 5, true) == Page::Alert);
  assert(!r.show(10004, live, page));
  assert(r.update(10005, live, 5, false) == Page::Time);
  assert(r.update(15005, live, 5, false) == Page::Weather);
  const auto alert = rotationScreens(live, Alert::Active, false, true);
  assert(r.update(20005, alert, 5, false) == Page::Alert);
  assert(r.update(25005, alert, 5, false) == Page::Aida64);
  assert(r.update(30005, live, 5, false) == Page::Time);
}

static void values() {
  Aida64Sample sample{{0, -25, 1080, 10000, 4900, 1610, 0}, 127};
  const char* expected[] = {"0%", "-0.25 °C", "10.80 W", "100%", "49 °C",
                            "16.10 KB/s", "0 KB/s"};
  char out[24];
  for (unsigned i = 0; i < kAidaRows; ++i) {
    aidaValue(sample, i, out);
    assert(!strcmp(out, expected[i]));
    assert(!aidaRowChanged(sample, sample, i));
  }
  auto partial = sample;
  partial.valid &= ~1u;
  partial.values[5] = 100;
  assert(aidaRowChanged(sample, partial, 0));
  assert(!aidaRowChanged(sample, partial, 1));
  assert(aidaRowChanged(sample, partial, 5));
  aidaValue(partial, 0, out);
  assert(!strcmp(out, "-"));
  partial.values[6] = 99999;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "999.99 KB/s"));
  partial.values[6] = 100000;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "1 MB/s"));
  partial.values[6] = 1052860;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "10.53 MB/s"));
  // Check every fractional value and both signs against the reference format.
  for (int32_t raw = -1000; raw <= 1000; ++raw) {
    partial.values[1] = raw;
    const unsigned magnitude = raw < 0 ? unsigned(-raw) : unsigned(raw);
    char reference[24];
    if (magnitude % 100)
      std::snprintf(reference, sizeof(reference), "%s%u.%02u °C",
                    raw < 0 ? "-" : "", magnitude / 100, magnitude % 100);
    else
      std::snprintf(reference, sizeof(reference), "%s%u °C",
                    raw < 0 ? "-" : "", magnitude / 100);
    aidaValue(partial, 1, out);
    assert(!strcmp(out, reference));
  }
  partial.values[6] = INT32_MAX;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "21.47 GB/s"));
  partial.values[6] = INT32_MIN;
  aidaValue(partial, 6, out);
  assert(!strcmp(out, "-21.47 GB/s"));
  // Compare all units and sign/rounding boundaries against the old format.
  static const int32_t edges[] = {INT32_MIN, -100000001, -99999500, -100001,
      -100000, -99999, -101, -100, -99, -1, 0, 1, 9, 10, 99, 100, 101,
      99999, 100000, 100001, 99999499, 99999500, 100000000, INT32_MAX};
  for (unsigned i = 0; i < kAidaRows; ++i) {
    partial.valid |= uint8_t(1u << i);
    for (int32_t raw : edges) {
      partial.values[i] = raw;
      unsigned n = raw < 0 ? 0u - unsigned(raw) : unsigned(raw);
      const char* sign = raw < 0 ? "-" : "";
      const char* unit = i == 0 || i == 3 ? "%" : i == 1 || i == 4 ? " °C" :
                        i == 2 ? " W" : " KB/s";
      if (i >= 5 && n >= 100000) {
        n = (n + 500) / 1000;
        unit = " MB/s";
        if (n >= 100000) {
          n = (n + 500) / 1000;
          unit = " GB/s";
        }
      }
      char reference[24];
      if (n % 100)
        std::snprintf(reference, sizeof(reference), "%s%u.%02u%s", sign, n / 100, n % 100, unit);
      else
        std::snprintf(reference, sizeof(reference), "%s%u%s", sign, n / 100, unit);
      aidaValue(partial, i, out);
      assert(!strcmp(out, reference));
    }
  }
  char digits[11];
  *aidaUnsigned(digits, UINT32_MAX) = 0;
  assert(!strcmp(digits, "4294967295"));
  *aidaUnsigned(digits, 0) = 0;
  assert(!strcmp(digits, "0"));
}

static void graphScale() {
  // Every valid FPS peak and point (parser permits 0..10000 FPS).
  for (unsigned peak = 60; peak <= 10000; ++peak) {
    Aida64GraphScale scale{uint16_t(peak)};
    for (unsigned point = 0; point <= peak; ++point)
      assert(scale.height(uint16_t(point)) == point * 36u / peak);
  }
  // Stress the entire ring element range, including maximum legitimate value
  // distinct from the missing sentinel. Include flat and clipped graph edges.
  for (unsigned peak = 10001; peak < UINT16_MAX; ++peak) {
    Aida64GraphScale scale{uint16_t(peak)};
    for (unsigned point : {0u, 1u, peak / 2, peak - 1, peak})
      assert(scale.height(uint16_t(point)) == point * 36u / peak);
  }
  Aida64GraphScale empty{0};
  assert(empty.height(0) == 0 && empty.height(60) == 36);
}

int main() {
  rotation();
  values();
  graphScale();
  std::puts("PASS AIDA64 display, freshness transitions and alert priority");
}
