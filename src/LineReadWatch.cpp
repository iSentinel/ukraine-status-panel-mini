// LineReadWatch.cpp - see LineReadWatch.h. ESP8266 only: the ESP32 builds
// compile this file to nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#include "LineReadWatch.h"

namespace {

// Where the watched connection is in its request.
enum class Phase : uint8_t {
  RequestLine,  // the next line is the request line ("GET /path HTTP/1.1")
  Headers,      // header lines, until an empty line
  Body,         // after the headers: the lines of a multipart form
  Refused,      // the request has been answered and closed
};

Stream* g_client = nullptr;              // the web server's connection
lineread::HeadersDone g_done = nullptr;  // asked when the headers end
lineread::Refuse g_refuse = nullptr;     // answers a refused request
Phase g_phase = Phase::RequestLine;
reqrules::Headers g_headers;             // what the header lines said so far
uint32_t g_deadline = 0;                 // by when the headers must be in

// Answers the request with `verdict`, once, and ignores the rest of it.
void refuse(Stream& client, portalbody::Verdict verdict) {
  g_phase = Phase::Refused;
  g_refuse(client, verdict);
}

// Notes one complete line of the header part; may end the headers.
void noteHeaderLine(Stream& client, const String& line) {
  // The core stops reading headers at an empty line or at a line without a
  // colon; the headers end there for the rules too.
  if (line.isEmpty() || line.indexOf(':') < 0) {
    g_phase = Phase::Body;
    if (!g_done(client, g_headers)) g_phase = Phase::Refused;
    return;
  }
  reqrules::addHeader(g_headers, line.c_str(), line.length());
  if (g_headers.count > reqrules::kMaxHeaders) {
    refuse(client, portalbody::Verdict::HeadersTooLarge);
  }
}

// The answer for a line read that broke a rule.
portalbody::Verdict refusalOf(reqrules::LineEnd end) {
  switch (end) {
    case reqrules::LineEnd::TooLong:  return portalbody::Verdict::HeadersTooLarge;
    case reqrules::LineEnd::Late:     return portalbody::Verdict::SlowRequest;
    default:                          return portalbody::Verdict::NoMemory;
  }
}

// Reads one line of the watched connection under the rules of
// RequestRules.h. `mark` is the byte the core reads up to ('\r' for a line,
// '\n' for the rest of its line end).
String readWatchedLine(Stream& client, char mark) {
  String line;
  if (g_phase == Phase::Refused) return line;
  const bool requestLine = g_phase == Phase::RequestLine && mark == '\r';
  if (requestLine) {   // a new request: the clock for its headers starts
    g_headers = reqrules::Headers();
    g_deadline = uint32_t(millis()) + reqrules::kHeaderMs;
    if (!g_deadline) g_deadline = 1;   // 0 means "no deadline"
    g_phase = Phase::Headers;
  }
  const uint32_t deadline = g_phase == Phase::Headers ? g_deadline : 0;
  const reqrules::LineEnd end = reqrules::readLine(
      client, mark, reqrules::kMaxLine, client.getTimeout(), deadline, line,
      [] { return uint32_t(millis()); }, [] { yield(); });
  if (end != reqrules::LineEnd::Found && end != reqrules::LineEnd::Quiet) {
    refuse(client, refusalOf(end));
    return String();
  }
  // Header lines are read up to '\r'; the request line is not a header.
  if (g_phase == Phase::Headers && mark == '\r' && !requestLine) {
    noteHeaderLine(client, line);
    if (g_phase == Phase::Refused) return String();
  }
  return line;
}

}  // namespace

void lineread::watch(Stream* client, HeadersDone done, Refuse refuse) {
  g_client = client;
  g_done = done;
  g_refuse = refuse;
  g_phase = Phase::RequestLine;
}

void lineread::nextRequest() {
  g_phase = Phase::RequestLine;
}

// The name below is how the compiler spells
//   String Stream::readStringUntil(char terminator)
// of the pinned core 3.1.2 (Stream.h). --wrap makes every call of it reach
// __wrap_<name>, and __real_<name> the original (see BodyReadWatch.cpp).
extern "C" String __real__ZN6Stream15readStringUntilEc(Stream* self, char mark);

extern "C" String __wrap__ZN6Stream15readStringUntilEc(Stream* self, char mark) {
  if (self != g_client || !g_done || !g_refuse) {
    return __real__ZN6Stream15readStringUntilEc(self, mark);
  }
  return readWatchedLine(*self, mark);
}

#endif  // ARDUINO_ARCH_ESP8266
