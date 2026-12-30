// Tries "What is new" after an update (src/MiniNews.h) on a computer: after
// which versions the news is shown, that the small file remembers what the
// owner has seen, that a file that cannot be written brings the news again,
// and that the message fits on the screen in every language.
// Build: g++ -std=c++17 -Wall -Wextra -I src -I tests/host_settings
//          -I <ArduinoJson folder> tests/test_news.cpp
#include <cstdio>
#include <cstring>
#include <LittleFS.h>
#include "MiniFont.h"         // nextGlyph(): read one UTF-8 character
#include "MiniNews.h"
#include "MiniNoticeText.h"
#include "MiniSmoothFont.h"   // kSmoothText: the font of the message card

HostSerial Serial;
HostFs LittleFS;

using uspmini::Language;
using uspmini::News;
using uspmini::readNews;
using uspmini::saveNews;

static int failed = 0;

// Prints one check and counts it when it failed.
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// What is left to show in version 0.7.0 when the file has the text `stored`.
static News left(const char* stored) {
  LittleFS = HostFs();
  LittleFS.files[USP_NEWS_FILE] = stored;
  return readNews(LittleFS, "0.7.0");
}

// Which text of the file brings which news.
static void versions() {
  LittleFS = HostFs();
  check("no file (update from 0.6.x): all", readNews(LittleFS, "0.7.0") == News::All);
  check("an older version: all", left("0.6.9") == News::All);
  check("an older version, its card never closed: all", left("0.6.9+") == News::All);
  check("numbers are compared, not letters", left("0.10.0") == News::None);
  check("this version, message shown: the card", left("0.7.0+") == News::Card);
  check("this version, card closed: nothing", left("0.7.0") == News::None);
  check("a newer version (went back to an older one): nothing", left("0.7.1+") == News::None);
  check("an empty file: all", left("") == News::All);
  check("not a version: all", left("hello") == News::All);
  check("a file longer than expected: all", left("0.6.0 and a lot more text") == News::All);
}

// The file from an update to the closed card, and the next update.
static void file() {
  LittleFS = HostFs();
  check("message shown: saved", saveNews(LittleFS, "0.7.0", News::Card));
  check("... only the card is left", readNews(LittleFS, "0.7.0") == News::Card);
  check("card closed: saved", saveNews(LittleFS, "0.7.0", News::None));
  check("... nothing is left", readNews(LittleFS, "0.7.0") == News::None);
  check("the next update has news", readNews(LittleFS, "0.7.1") == News::All);
  check("the longest version fits", saveNews(LittleFS, "999.999.999", News::Card) &&
        readNews(LittleFS, "999.999.999") == News::Card);
  LittleFS = HostFs();
  LittleFS.opensLeft = 0;
  check("a file that does not open: not saved", !saveNews(LittleFS, "0.7.0", News::None));
  LittleFS = HostFs();
  LittleFS.writeLimit = 2;
  check("a full disk: not saved", !saveNews(LittleFS, "0.7.0", News::None));
  check("... and the news comes again", readNews(LittleFS, "0.7.0") == News::All);
}

// Width of `text` in the font of the message card.
static int cardWidth(const char* text) {
  int width = 0;
  while (*text) {
    const uint16_t cp = uspmini::nextGlyph(text);
    for (unsigned i = 0; i < kSmoothText.count; ++i)
      if (kSmoothText.codes[i] == cp) { width += kSmoothTextGlyphs[i].advance; break; }
  }
  return width;
}

// The longest message fits in 96 bytes and in the four lines of the card.
static void texts() {
  const uint32_t widest = 0xC0A8FFFEu;   // 192.168.255.254
  char out[97], line[97];
  for (Language lang : {Language::Uk, Language::Ru, Language::En}) {
    const int size = uspmini::newsText(lang, "999.999.999", widest, out, sizeof(out));
    check(out, size > 0 && size <= 96 && uspmini::noticeFits(out, line, cardWidth));
  }
  uspmini::newsText(Language::Uk, "0.7.0", 0xC0A80132u, out, sizeof(out));
  check("Ukrainian text", !std::strcmp(out, "Оновлено до 0.7.0. Що нового: 192.168.1.50"));
}

int main() {
  versions();
  file();
  texts();
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
