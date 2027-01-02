// MiniFlashText.h: format texts that stay in flash on the panel.
//
// On the ESP8266 a plain text constant takes RAM all the time, and that
// RAM is needed for the secure requests (TlsGate.h). USP_SNPRINTF() works
// like snprintf(), but keeps the format text in flash. The format must be
// written in the call itself, in quotes, and needs at least one value
// after it. On a computer (the host tests) it is the usual snprintf().
//
// USP_TEXT_IS(text, "word") is true when `text` is exactly that word. The
// word, written in the call itself in quotes, stays in flash as well.
//
// USP_FLASH after the name of a constant text keeps that text in flash
// (`constexpr char kUrl[] USP_FLASH = "https://...";`). Such a text must
// only be read with the *_P functions or through FPSTR(), never with
// strlen(), strcmp() and the like. On a computer it changes nothing.
//
// USP_KEY("name") is a JSON key for ArduinoJson (`doc[USP_KEY("tz")]`).
// On the ESP8266 the key stays in flash (F()), so it takes no RAM all the
// time; ArduinoJson reads it from there. Elsewhere (the ESP32 boards and
// the host tests) it is the usual text, as RAM and flash are the same there.
//
// USP_KEY_IN_FLASH(text) is the same for a key that lies in a table in flash.
//
// Error reasons ("" = no error, else a short English text such as
// "HTTP status") may be texts in flash (PSTR()) or in RAM. Check them only
// with uspmini::textEmpty() and uspmini::textStartsWith(), never with
// text[0] or strcmp(): on the ESP8266 a plain read of a flash text stops
// the panel. Both helpers read RAM texts as well.
#pragma once
#include <stdio.h>
#include <string.h>
#ifdef ARDUINO
#include <pgmspace.h>
#define USP_SNPRINTF(out, size, format, ...) snprintf_P(out, size, PSTR(format), __VA_ARGS__)
#define USP_TEXT_IS(text, word) (strcmp_P(text, PSTR(word)) == 0)
#define USP_FLASH PROGMEM
#else
#define USP_SNPRINTF(out, size, format, ...) snprintf(out, size, format, __VA_ARGS__)
#define USP_TEXT_IS(text, word) (strcmp(text, word) == 0)
#define USP_FLASH
#ifndef PSTR
#define PSTR(s) (s)   // on a computer (the host tests)
#endif
#ifndef memcpy_P
#define memcpy_P memcpy
#endif
#endif

#if defined(ARDUINO) && defined(ARDUINO_ARCH_ESP8266)
#include <WString.h>   // F()
#define USP_KEY(name) F(name)
#define USP_KEY_IN_FLASH(text) FPSTR(text)
#else
#define USP_KEY(name) name
// As a pointer: of an array ArduinoJson takes every character up to its size.
#define USP_KEY_IN_FLASH(text) static_cast<const char*>(text)
#endif

#ifdef ARDUINO
// One byte of a text in flash or in RAM.
#define USP_TEXT_BYTE(text, at) pgm_read_byte((text) + (at))
#else
#define USP_TEXT_BYTE(text, at) (static_cast<unsigned char>((text)[at]))
#endif

namespace uspmini {
/** One part of a row of a table in flash: flashPart(&row->fetch). */
template <class Part> Part flashPart(const Part* part) {
  Part value;
  memcpy_P(&value, part, sizeof(value));
  return value;
}

/** True when `text` (in flash or in RAM) is missing or "". */
inline bool textEmpty(const char* text) {
  return !text || USP_TEXT_BYTE(text, 0) == 0;
}

/**
 * True when `text` (in flash or in RAM) begins with `prefix` (in RAM).
 * A missing text begins with nothing.
 */
inline bool textStartsWith(const char* text, const char* prefix) {
  if (!text) return false;
  for (size_t at = 0; prefix[at]; at++) {
    if (USP_TEXT_BYTE(text, at) != static_cast<unsigned char>(prefix[at])) return false;
  }
  return true;
}
}  // namespace uspmini
