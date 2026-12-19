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
// request. When it says yes, the body is not read from the connection at
// all: it has already arrived and waits in memory (RequestIntake.h), and
// is handed to the core in one piece. So this step never waits for the
// client. When the text the core reads into cannot take the body (no free
// memory), that is reported (Stop), so the page can answer 503.
//
// Any other use of sendGeneric (answers sent by the web server, secure
// connections) passes straight through, and so does everything while
// nothing is watched. The loader links this file too, and never watches.
#pragma once
#include <Arduino.h>

namespace bodyread {

// Called once, before a watched body is read. `client` is the connection,
// `length` the number of bytes the core is about to read, as the core
// passes it: a Content-Length such as "-5" arrives here below zero. Returns
// true to let the read go ahead; false when the request has been answered
// and its connection closed.
using Check = bool (*)(Stream& client, int length);

// Writes the body that waits in memory, `len` bytes long, to `to` (the
// text the core reads into) and frees its memory. Returns how many bytes
// `to` took: all `len`, or fewer when memory ran out or no body of that
// length is kept. The core drops a request whose body came short.
using Body = size_t (*)(Print& to, size_t len);

// Called when the core could not take the whole body (no free memory).
// Answers the request and closes it.
using Stop = void (*)(Stream& client);

// Runs `check` before the next body read from `client`, hands over the
// body that `body` gives, and runs `stop` if the core cannot take it. A
// new call replaces the previous one; nullptr stops watching.
void watch(Stream* client, Check check, Body body, Stop stop);

}  // namespace bodyread
