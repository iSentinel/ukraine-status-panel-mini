// MiniJsonText.h — checks for the text values of the settings JSON.
//
// The settings keep names and rules in fixed-size char arrays. Before a
// value is copied in, it is checked: it must fit (with its end mark) and
// pass a check of its characters. Used by Settings.cpp and by the world
// clock settings (MiniZoneClockJson.h), and tested on a computer.
#pragma once
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace uspmini {

/**
 * True when `text` (of `size` bytes) is well-formed UTF-8 without control
 * characters. Used for names that are shown on the screen.
 */
inline bool validUtf8Text(const char* text, size_t size) {
  if (!text || strlen(text) != size) return false;
  const auto* data = reinterpret_cast<const uint8_t*>(text);
  for (size_t i = 0; i < size;) {
    const uint8_t a = data[i++];
    if (a < 0x20 || a == 0x7f) return false;
    if (a < 0x80) continue;
    if (a < 0xc2 || a > 0xf4) return false;
    const size_t n = a < 0xe0 ? 1 : a < 0xf0 ? 2 : 3;
    if (size - i < n) return false;
    const uint8_t b = data[i];
    if ((a == 0xe0 && b < 0xa0) || (a == 0xed && b >= 0xa0) ||
        (a == 0xf0 && b < 0x90) || (a == 0xf4 && b >= 0x90)) return false;
    for (size_t k = 0; k < n; ++k)
      if ((data[i++] & 0xc0) != 0x80) return false;
  }
  return true;
}

/** Printable ASCII only (no spaces): POSIX time zone rules and IANA names. */
inline bool printableAscii(const char* text, size_t size) {
  if (strlen(text) != size) return false;
  for (size_t i = 0; i < size; i++)
    if (text[i] < 0x21 || text[i] > 0x7e) return false;
  return true;
}

/**
 * True when the JSON string `v` fits in `N` bytes (with its end mark) and
 * passes `ok`. Nothing is copied, so no extra stack space is needed.
 */
template <size_t N, class Check>
bool fitsChecked(const char (&)[N], JsonVariantConst v, Check ok) {
  const auto text = v.as<JsonString>();
  return text.c_str() && text.size() < N && ok(text.c_str(), text.size());
}

/** Copy a JSON string that fitsChecked() has accepted. */
template <size_t N>
void copyText(char (&out)[N], JsonVariantConst v) {
  const auto text = v.as<JsonString>();
  memcpy(out, text.c_str(), text.size() + 1);
}

}  // namespace uspmini
