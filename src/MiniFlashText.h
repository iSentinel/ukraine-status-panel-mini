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
#pragma once
#include <stdio.h>
#include <string.h>
#ifdef ARDUINO
#include <pgmspace.h>
#define USP_SNPRINTF(out, size, format, ...) snprintf_P(out, size, PSTR(format), __VA_ARGS__)
#define USP_TEXT_IS(text, word) (strcmp_P(text, PSTR(word)) == 0)
#else
#define USP_SNPRINTF(out, size, format, ...) snprintf(out, size, format, __VA_ARGS__)
#define USP_TEXT_IS(text, word) (strcmp(text, word) == 0)
#endif
