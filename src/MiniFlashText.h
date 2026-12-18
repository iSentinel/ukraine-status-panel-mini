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
// USP_KEY("name") is the name of a JSON field, kept in flash:
// `root[USP_KEY("title")]`. On a computer it is the plain text.
#pragma once
#include <stdio.h>
#include <string.h>
#ifdef ARDUINO
#include <pgmspace.h>
#include <WString.h>   // F()
#define USP_KEY(name) F(name)
#define USP_SNPRINTF(out, size, format, ...) snprintf_P(out, size, PSTR(format), __VA_ARGS__)
#define USP_TEXT_IS(text, word) (strcmp_P(text, PSTR(word)) == 0)
#define USP_FLASH PROGMEM
#else
#define USP_SNPRINTF(out, size, format, ...) snprintf(out, size, format, __VA_ARGS__)
#define USP_TEXT_IS(text, word) (strcmp(text, word) == 0)
#define USP_FLASH
#define USP_KEY(name) name
#endif
