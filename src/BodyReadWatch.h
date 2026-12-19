// BodyReadWatch.h - a check that runs when the ESP8266 web server starts to
// read the body of a request (ESP8266 only).
//
// Why: the web server of the ESP8266 core 3.1.2 reads the headers of a
// request and then, at once, the whole body into memory, as long as its
// Content-Length says (Parsing-impl.h, readBytesWithTimeout). It offers no
// place to look at the headers before that read. The ESP32 core does
// (canRaw, see WebPortal.cpp).
//
// How: the body is read with one call, client.sendSize(), which ends in
// Stream::sendGeneric(). The link step sends every call of that function
// through BodyReadWatch.cpp first (-Wl,--wrap, in platformio.ini). The web
// page names the connection to watch at the start of each request
// (watch()); when that connection is the one being read from, the check
// runs once, with the headers already in place. When the check says no,
// the read does not happen: the core sees a short body and drops the
// request. When it says yes, the body is read here, not by the core: the
// core's loop waits its full read timeout (5 s) when the text it reads into
// cannot grow (no free memory), and the panel does nothing else meanwhile.
// This read stops at once instead and reports it (Stop), so the page can
// answer 503. It also stops a body that takes longer than kBodyTotalMs in
// all, however slowly its bytes keep coming, so the page can answer 408
// (issue #95).
//
// Any other use of sendGeneric (answers sent by the web server, secure
// connections) passes straight through, and so does everything while
// nothing is watched. The loader links this file too, and never watches.
#pragma once
#include <Arduino.h>
#include "BodyCopy.h"

namespace bodyread {

// The longest time for a whole watched body, from its first try. An 8 KB
// settings body, the largest the page takes, arrives in well under 100 ms
// on a home network; 3 s leaves room for a weak Wi-Fi link and still keeps
// alert checks from waiting long.
constexpr uint32_t kBodyTotalMs = 3000;

// Called once, before a watched body is read. `client` is the connection,
// `length` the number of bytes the core is about to read, as the core
// passes it: a Content-Length such as "-5" arrives here below zero. Returns
// true to let the read go ahead; false when the request has been answered
// and its connection closed.
using Check = bool (*)(Stream& client, int length);

// Called when a watched body was cut short by the panel: `why` is
// bodycopy::End::Full (the text it is read into could not take more, no
// free memory) or bodycopy::End::Late (the body took longer than
// kBodyTotalMs). Answers the request and closes it.
using Stop = void (*)(Stream& client, bodycopy::End why);

// Runs `check` before the next body read from `client`, and `stop` if that
// read is cut short. A new call replaces the previous one; nullptr stops
// watching.
void watch(Stream* client, Check check, Stop stop);

}  // namespace bodyread
