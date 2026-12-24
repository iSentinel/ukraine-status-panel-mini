// LineReadWatch.h - bounds for the lines of a request to the ESP8266 web
// page: the request line, the header lines and the text lines of a
// multipart form (ESP8266 only; issue #95).
//
// Why: the web server of the ESP8266 core 3.1.2 reads every one of these
// lines with Stream::readStringUntil(), which has no length limit and waits
// up to the read timeout for each byte. A client could make the panel keep a
// line of any length in memory, or hold it for a long time by sending the
// headers one byte at a time.
//
// How: as with the body read (BodyReadWatch.h), the link step sends every
// call of readStringUntil() through LineReadWatch.cpp first (-Wl,--wrap, in
// platformio.ini). For the web page's connection the line is read here
// instead, with the limits of RequestRules.h. The request line and the
// header lines are not read from the connection: they have already arrived
// and wait in memory (RequestIntake.h), so reading them never waits for the
// client. Only the text lines of a multipart form (the firmware upload)
// are read from the connection. Each header line is noted, and when the
// headers end the web page is asked whether they are acceptable. A refused
// request is answered and closed; every later line read of it returns an
// empty line at once, so the core gives up on it.
//
// Every other use of readStringUntil() (secure connections, other clients)
// passes straight through. The loader links this file too, and never
// watches.
#pragma once
#include <Arduino.h>
#include "PortalBodyLimit.h"
#include "RequestRules.h"

namespace lineread {

// Called when the headers of a request have all arrived. Returns true to let
// the request go on; false when it has been answered and closed.
using HeadersDone = bool (*)(Stream& client, const reqrules::Headers& headers);

// Gives the next byte of the request line and the headers that wait in
// memory, or -1 when they have all been read.
using HeadByte = int (*)();

// Called when a line breaks a rule (too long, too many): answers
// the request with the status code of `verdict` and closes it.
using Refuse = void (*)(Stream& client, portalbody::Verdict verdict);

// Watches the lines read from `client`, the web server's connection (its
// address stays the same for every request). `head` gives the request line
// and the headers. nullptr stops watching.
void watch(Stream* client, HeadByte head, HeadersDone done, Refuse refuse);

// The next line read from the watched connection starts a new request.
// Called after every round of the web server (webPortalLoop).
void nextRequest();

}  // namespace lineread
