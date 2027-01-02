#pragma once
// GET /api/status, written straight to the client in small pieces.
//
// Every value is written the moment it is known, through a PieceWriter, so
// only the piece buffer (128 bytes) and one tiny document for the single
// value being written are alive. Building the whole reply first took about
// 1.5 KB of heap in small blocks, which the ESP8266 may not have.
//
// Call order: writeStatusHead(), then writeStatusCrash() if there is a crash
// record, the other writers below, and writeStatusEnd().
#include "JsonStream.h"
#include "CrashRecord.h"   // CrashSnapshot: the record of the last crash, written as it is

#include "MiniTlsAdmission.h"
#include "MiniAlertSkip.h"
#include "MiniFailSteps.h"
#include "MiniLinkWatch.h"
#include "WifiDrops.h"
#include "MiniAlertSuccess.h"
#include "MiniSourceFails.h"

namespace smalltv {
/** What the whole reply is written through. */
using StatusOut = PieceWriter<128>;
// The values behind the first part of the reply. Strings are borrowed: they
// must live until writeStatusHead() returns.
struct StatusData {
  const char *fw = "", *version = "", *variant = "";
  const char* repo = "";        // may be kept in flash
  const char* build = "";       // source commit (BuildId.h)
  const char *mode = "", *ssid = "", *ip = "", *hostname = "";
  const char* wifiFail = "";    // left out when empty
  const char* reset = "";
  const char* time = "";        // left out when empty
  const char* tz = "";
  const char* sun = "";         // today's sunrise-sunset; left out when empty
  bool connected = false, synced = false, night = false, nightHeld = false, clockFresh = false;
  int rssi = 0;
  int bl = 0;                   // backlight level now, 0..255
  uint32_t heap = 0, maxblk = 0, contstk = 0, uptime = 0;
};
namespace statusout {
// `,"key":` (the key is a PSTR literal with its comma and quotes), then the value.
template <class Out> void member(Out& out, const char* key, const char* v) {
  jsonout::raw(out, key);
  jsonout::text(out, v);
}
// The same for an error reason, which may be in flash (MiniFlashText.h).
template <class Out> void memberReason(Out& out, const char* key, const char* v) {
  jsonout::raw(out, key);
  jsonout::reason(out, v);
}
template <class Out, class T> void member(Out& out, const char* key, T v) {
  jsonout::raw(out, key);
  jsonout::value(out, v);
}
// `"0x40201234"` as a JSON string, lower case, at least `minDigits` digits
// (8: `"0x%08x"`, 1: `"0x%x"`). The digits are computed, not looked up or
// formatted: no string constant takes RAM on the ESP8266, and no stack buffer
// is bigger than the one value.
template <class Out> void hex(Out& out, uint32_t v, unsigned minDigits = 8) {
  unsigned n = 1;   // the digits of v without leading zeros
  while (n < 8 && (v >> (4 * n))) n++;
  if (n < minDigits) n = minDigits < 8 ? minDigits : 8;
  char text[12];
  text[0] = '"';
  text[1] = '0';
  text[2] = 'x';
  for (unsigned i = 0; i < n; i++) {
    const unsigned d = (v >> (4 * (n - 1 - i))) & 15;
    text[3 + i] = char(d < 10 ? '0' + d : 'a' + d - 10);
  }
  text[3 + n] = '"';
  out.write(reinterpret_cast<const uint8_t*>(text), 4 + n);
}
}

template<class Out> void writeAdmission(Out& out,const char* key,
    const uspmini::TlsGateReceipt& a,const char* profile) {
  using statusout::member;
  member(out,key,uspmini::admissionName(a.stage));
  member(out,PSTR(",\"preFree\":"),a.preFree);
  member(out,PSTR(",\"preBlock\":"),a.preBlock);
  member(out,PSTR(",\"preNeed\":"),a.preNeed);
  member(out,PSTR(",\"blockNeed\":"),a.blockNeed);
  member(out,PSTR(",\"postFree\":"),a.postFree);
  member(out,PSTR(",\"postBlock\":"),a.postBlock);
  member(out,PSTR(",\"postNeed\":"),a.postNeed);
  member(out,PSTR(",\"roots\":"),a.roots);
  member(out,PSTR(",\"profile\":"),profile);
  jsonout::raw(out,PSTR("}"));
}

template<class Out> void writePowerAdmission(Out& out,const uspmini::TlsAdmission& a) {
  writeAdmission(out,PSTR(",\"miniPowerTlsAdmission\":{\"stage\":"),a,
                 uspmini::powerTrustName(a.profile));
}
template<class Out> void writeWeatherAdmission(Out& out,const uspmini::WeatherAdmission& a) {
  writeAdmission(out,PSTR(",\"miniWeatherTlsAdmission\":{\"stage\":"),a,
                 uspmini::weatherTrustName(a.profile));
}

// The first part of the reply. No ArduinoJson document holds more
// than the one value being written: a document with an object in it takes a
// 1 KB block of heap in one piece, which the ESP8266 may not have.
template <class Out> void writeStatusHead(Out& out, const StatusData& d) {
  using statusout::member;
  using statusout::memberReason;
  member(out, PSTR("{\"fw\":"), d.fw);
  member(out, PSTR(",\"version\":"), d.version);
  member(out, PSTR(",\"build\":"), d.build);
  member(out, PSTR(",\"variant\":"), d.variant);
  memberReason(out, PSTR(",\"repo\":"), d.repo);
  member(out, PSTR(",\"mode\":"), d.mode);
  member(out, PSTR(",\"connected\":"), d.connected);
  member(out, PSTR(",\"ssid\":"), d.ssid);
  member(out, PSTR(",\"ip\":"), d.ip);
  if(d.hostname[0])member(out,PSTR(",\"hostname\":"),d.hostname);
  member(out, PSTR(",\"rssi\":"), d.rssi);
  if (d.wifiFail[0]) member(out, PSTR(",\"wifiFail\":"), d.wifiFail);
  member(out, PSTR(",\"heap\":"), d.heap);
  member(out, PSTR(",\"maxblk\":"), d.maxblk);
  member(out, PSTR(",\"contstk\":"), d.contstk);
  member(out, PSTR(",\"uptime\":"), d.uptime);
  member(out, PSTR(",\"reset\":"), d.reset);
  member(out, PSTR(",\"synced\":"), d.synced);
  if (d.time[0]) member(out, PSTR(",\"time\":"), d.time);
  member(out, PSTR(",\"tz\":"), d.tz);
  member(out, PSTR(",\"night\":"), d.night);
  member(out, PSTR(",\"nightHeld\":"), d.nightHeld);
  member(out, PSTR(",\"clockFresh\":"), d.clockFresh);
  if (d.sun[0]) member(out, PSTR(",\"sun\":"), d.sun);
  member(out, PSTR(",\"bl\":"), d.bl);
}

// `,"lastCrash":{...}`.
// The record is read where it is, no copy of it is made: the registers are
// written as hex digits here (the cause as `0x%x`, the addresses as `0x%08x`),
// and each detail value is left out when it was not measured, never made up as 0.
template <class Out> void writeStatusCrash(Out& out, const CrashSnapshot& k) {
  using statusout::member;
  const char* const reason = k.reason;   // not the array: member() takes a const char* here
  const char* const fw = k.fw;
  member(out, PSTR(",\"lastCrash\":{\"reason\":"), reason);
  member(out, PSTR(",\"fw\":"), fw);
  if (k.hasRegisters) {
    jsonout::raw(out, PSTR(",\"exccause\":"));
    statusout::hex(out, k.exccause, 1);
    jsonout::raw(out, PSTR(",\"epc\":"));
    statusout::hex(out, k.epc1);
    jsonout::raw(out, PSTR(",\"addr\":"));
    statusout::hex(out, k.excvaddr);
  }
  if (k.uptimeKnown) member(out, PSTR(",\"uptime\":"), k.uptimeS);
  if (k.hasDetail) {   // added after 3.5.0; the keys above are unchanged
    member(out, PSTR(",\"heap\":"), k.heap);
    if (k.hasBlock) member(out, PSTR(",\"maxBlock\":"), k.maxBlock);
    if (k.failSize) {
      member(out, PSTR(",\"failSize\":"), k.failSize);
      jsonout::raw(out, PSTR(",\"failAddr\":"));
      statusout::hex(out, k.failAddr);
    }
    if (k.hasLows) {
      member(out, PSTR(",\"lowHeap\":"), k.lowHeap);
      member(out, PSTR(",\"lowBlk\":"), k.lowBlk);
    }
    jsonout::raw(out, PSTR(",\"trace\":["));
    bool first = true;
    for (uint32_t t : k.trace) {
      if (!t) continue;
      if (!first) jsonout::raw(out, PSTR(","));
      first = false;
      statusout::hex(out, t);
    }
    jsonout::raw(out, PSTR("]"));
  }
  // Outside the detail block: a record made from the hardware watchdog has no
  // detail but still knows how many crashes came before it.
  if (k.more) member(out, PSTR(",\"more\":"), k.more);
  jsonout::raw(out, PSTR("}"));
}

// `,"tlsGate":{"free":N,"block":N,"skipped":N}`: what the TLS heap check
// (TlsGate.h) saw at the last handshake it was asked about, and how many it
// skipped since boot. Nothing before the first check (`free` 0).
template <class Out> void writeStatusTls(Out& out, uint32_t free, uint32_t block, uint16_t skipped) {
  if (!free) return;
  using statusout::member;
  member(out, PSTR(",\"tlsGate\":{\"free\":"), free);
  member(out, PSTR(",\"block\":"), block);
  member(out, PSTR(",\"skipped\":"), skipped);
  jsonout::raw(out, PSTR("}"));
}

// Live sampled heap and largest-block minima since boot or crash clear.
// UINT32_MAX means no sample yet; the corresponding key is omitted.
// Reading status does not reset the sampler.
template <class Out> void writeStatusLows(Out& out, uint32_t heap, uint32_t blk) {
  if (heap != UINT32_MAX) statusout::member(out, PSTR(",\"lowHeap\":"), heap);
  if (blk != UINT32_MAX) statusout::member(out, PSTR(",\"lowBlk\":"), blk);
}

// Valid alert answers (MiniAlertSuccess.h, review A02): their count always;
// the seconds since the last one only while alerts are on (`enabled`) and a
// valid answer is known for the current alert place. No answer is never
// shown as an age of 0.
template <class Out>
void writeAlertSuccess(Out& out, bool enabled, const uspmini::AlertSuccess& s, uint32_t now) {
  statusout::member(out, PSTR(",\"miniAlertGoodChecks\":"), s.count);
  if (enabled && s.known)
    statusout::member(out, PSTR(",\"miniAlertGoodAgeSec\":"), s.ageSec(now));
}

// The last alert check that was not sent for lack of memory
// (MiniAlertSkip.h, issue #307): when (seconds since the start), at which
// of the two memory checks, what it saw, and how long the next good check
// took. Nothing before the first skip; no "goodAfterMs" before a good check
// or when the alert place changed first.
// `uptime` is the panel's uptime in seconds and `now` its millis(), which
// starts again from 0 after 49.7 days, so the moment is counted back from now.
template <class Out>
void writeAlertSkip(Out& out, const uspmini::AlertSkip& s, uint32_t uptime, uint32_t now) {
  if (!s.known) return;
  using statusout::member;
  member(out, PSTR(",\"miniAlertSkip\":{\"at\":"), uptime - (now - s.at) / 1000);
  member(out, PSTR(",\"stage\":"),
         uspmini::admissionName(s.afterTrust ? uspmini::TlsAdmissionStage::PostTrust
                                             : uspmini::TlsAdmissionStage::PreTrust));
  member(out, PSTR(",\"free\":"), s.free);
  member(out, PSTR(",\"block\":"), s.block);
  if (s.goodAfterMs) member(out, PSTR(",\"goodAfterMs\":"), s.goodAfterMs);
  jsonout::raw(out, PSTR("}"));
}

// Times in which the connection worked only partly (MiniLinkWatch.h, issue
// #436). Nothing before the first one; "ms" is missing while the last
// check has no answer. `uptime` and `now` as for writeAlertSkip().
template <class Out>
void writeLinkWatch(Out& out, const uspmini::LinkWatch& link, uint32_t uptime, uint32_t now) {
  if (!link.times()) return;
  using statusout::member;
  using statusout::memberReason;
  const auto& last = link.last();
  memberReason(out, PSTR(",\"miniLink\":{\"state\":"),
               uspmini::kLinkStateNames[uint8_t(link.state(now))]);
  member(out, PSTR(",\"times\":"), link.times());
  member(out, PSTR(",\"degraded\":"), link.degraded());
  member(out, PSTR(",\"joins\":"), link.joins());
  member(out, PSTR(",\"joinsRefused\":"), link.refusedJoins());
  member(out, PSTR(",\"longestMs\":"), link.longestMs());
  member(out, PSTR(",\"last\":{\"at\":"), uptime - (now - last.at) / 1000);
  if (last.ms) member(out, PSTR(",\"ms\":"), last.ms);
  member(out, PSTR(",\"checks\":"), last.checks);
  member(out, PSTR(",\"internet\":"), last.internet);
  member(out, PSTR(",\"home\":"), last.home);
  jsonout::raw(out, PSTR("}}"));
}

// Losses of the Wi-Fi (WifiDrops.h), nothing before the first one.
// `uptime` and `now` as for writeAlertSkip().
template <class Out>
void writeWifiDrops(Out& out, const uspmini::WifiDrops& drops, uint32_t uptime, uint32_t now) {
  if (!drops.count()) return;
  using statusout::member;
  member(out, PSTR(",\"miniWifiDrops\":{\"count\":"), drops.count());
  member(out, PSTR(",\"longestMs\":"), drops.longestMs());
  jsonout::raw(out, PSTR(",\"last\":["));
  for (uint8_t i = 0; i < drops.kept(); ++i) {
    const auto& drop = drops.at(i);
    if (i) jsonout::raw(out, PSTR(","));
    member(out, PSTR("{\"at\":"), uptime - (now - drop.at) / 1000);
    member(out, PSTR(",\"ms\":"), drop.ms);
    member(out, PSTR(",\"addressMs\":"), drop.addressMs);
    member(out, PSTR(",\"reason\":"), drop.reason);
    member(out, PSTR(",\"lastReason\":"), drop.lastReason);
    member(out, PSTR(",\"fails\":"), drop.fails);
    member(out, PSTR(",\"joins\":"), drop.joins);
    member(out, PSTR(",\"moves\":"), drop.moves);
    jsonout::raw(out, PSTR("}"));
  }
  jsonout::raw(out, PSTR("]}"));
}

// One number for each of `names`, without the zeros:
// `,"key":{"weather":3,"fuel":1}`. `key` opens the object, `valueOf` gives
// the number of a name by its place in the list.
template <class Out, size_t kCount, size_t kSize, class ValueOf>
void writeNumbers(Out& out, const char* key, const char (&names)[kCount][kSize],
                  ValueOf valueOf) {
  jsonout::raw(out, key);
  bool first = true;
  for (uint8_t i = 0; i < kCount; ++i) {
    const unsigned number = valueOf(i);
    if (!number) continue;
    jsonout::raw(out, first ? PSTR("\"") : PSTR(",\""));
    jsonout::raw(out, names[i]);
    statusout::member(out, PSTR("\":"), number);
    first = false;
  }
  jsonout::raw(out, PSTR("}"));
}

// The sources that failed since the start and how often, then the ones that
// do not answer now and the pause before their next request, in minutes,
// then how many requests the panel did not send (MiniSourceFails.h).
template <class Out> void writeSourceFails(Out& out, const uspmini::SourceFails& fails) {
  using uspmini::Source;
  writeNumbers(out, PSTR(",\"miniFails\":{"), uspmini::kSourceNames,
               [&fails](uint8_t i) { return fails.of(Source(i)); });
  writeNumbers(out, PSTR(",\"miniPauses\":{"), uspmini::kSourceNames,
               [&fails](uint8_t i) { return fails.pauseMinutes(Source(i)); });
  statusout::member(out, PSTR(",\"miniUnsent\":"), fails.unsent());
}

// The steps at which HTTPS requests failed since the start (MiniFailSteps.h).
template <class Out> void writeFailSteps(Out& out, const uspmini::FailSteps& steps) {
  writeNumbers(out, PSTR(",\"miniFailSteps\":{"), uspmini::kFailStepNames,
               [&steps](uint8_t i) { return steps.of(uspmini::FailStep(i)); });
}

// Closes the object and sends the last piece.
template <class Out> void writeStatusEnd(Out& out) {
  jsonout::raw(out, PSTR("}"));
  out.flush();
}
}
