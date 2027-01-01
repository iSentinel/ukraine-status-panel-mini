#pragma once
// Host-only stand-in for the Arduino core, enough to build Settings.cpp
// (tests/test_settings.cpp) and the screen code (tests/test_screens.py) on
// a computer; never on target include paths.
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

// The settings are built as the ESP8266 build (SmallTV-Ultra) has them.
#ifndef ARDUINO_ARCH_ESP8266
#define ARDUINO_ARCH_ESP8266 1
#endif
#define A0 17
#define PROGMEM
#define PSTR(s) (s)
#define F(s) (s)
#define memcpy_P memcpy
#define strlen_P strlen
#define strcmp_P strcmp
#define snprintf_P snprintf
#define pgm_read_byte(p) (*(const unsigned char*)(p))
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))

/** Text as the Arduino core keeps it; here simply a std::string. */
class String : public std::string {
 public:
  using std::string::string;
  String() {}
  String(const std::string& s) : std::string(s) {}
  /** A test sets this: a copy stays empty, as on a panel short of memory. */
  static inline bool copiesFail = false;
  String(const String& other) : std::string(other, copiesFail ? other.size() : 0) {}
  String(String&&) = default;
  String& operator=(const String&) = default;
  String& operator=(String&&) = default;
  unsigned length() const { return unsigned(size()); }
  bool reserve(unsigned n) { std::string::reserve(n); return true; }
  /** Cut the text off from character `from` on. */
  void remove(unsigned from) { if (from < size()) resize(from); }
  bool isEmpty() const { return empty(); }
  /** The same text when capital and small letters count as equal. */
  bool equalsIgnoreCase(const char* other) const {
    size_t n = 0;
    while (n < size() && other[n] && tolower((*this)[n]) == tolower(other[n])) ++n;
    return n == size() && !other[n];
  }
};

/** Milliseconds since the start. A test moves the time by setting it. */
inline unsigned long hostMillis = 0;
inline unsigned long millis() { return hostMillis; }
inline uint64_t micros64() { return uint64_t(hostMillis) * 1000; }
inline void delay(unsigned long) {}
inline void configTime(const char*, const char*, const char*) {}

// Pins: a computer has none, so setting them does nothing.
#define LOW 0
#define HIGH 1
#define OUTPUT 1
inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t, uint8_t) {}

/** Copy `s` into `d` of `n` bytes, always ending in 0; returns strlen(s). */
inline size_t strlcpy(char* d, const char* s, size_t n) {
  const size_t len = strlen(s);
  if (n) {
    const size_t keep = len < n - 1 ? len : n - 1;
    memcpy(d, s, keep);
    d[keep] = 0;
  }
  return len;
}

/** The serial port: what the firmware prints is dropped. */
struct HostSerial {
  template <class T> void println(const T&) {}
  template <class T> void print(const T&) {}
  template <class... T> void printf(const char*, const T&...) {}
};
extern HostSerial Serial;

struct rst_info;
/** The chip: a fixed chip number and the start of the file system area. */
struct HostEsp {
  uint32_t chipId = 0x00a1b2c3;
  // The test's switches for the flash read at boot:
  bool flashReads = true;     // false: the flash cannot be read
  bool volumeHeader = false;  // true: a LittleFS volume header is found
  int restarts = 0;           // how often restart() was called
  void restart() { ++restarts; }
  uint32_t getChipId() { return chipId; }
  uint32_t randomNext = 4, randomStep = 0;   // a test may ask for different numbers
  uint32_t random() { return randomNext += randomStep; }
  uint32_t freeHeap = 40000;  // a test sets the free memory
  uint32_t getFreeHeap() { return freeHeap; }
  uint32_t maxFreeBlock = 30000;   // a test may take the memory away
  uint32_t blockWalks = 0;         // how often it was looked for
  uint32_t getMaxFreeBlockSize() { ++blockWalks; return maxFreeBlock; }
  uint32_t getFreeContStack() { return 3000; }
  String getResetReason() { return "Power On"; }
  rst_info* getResetInfoPtr() { return nullptr; }
  bool flashRead(uint32_t, uint32_t* out, size_t n) {
    memset(out, 0xff, n);   // blank flash
    if (volumeHeader && n >= 16) memcpy(reinterpret_cast<char*>(out) + 8, "littlefs", 8);
    return flashReads;
  }
};
extern HostEsp ESP;
