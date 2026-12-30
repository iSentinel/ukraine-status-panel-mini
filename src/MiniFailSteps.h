#pragma once
// At which step the panel's HTTPS requests failed since it started (issue
// 518). miniFails in /api/status tells which source failed; these counts
// tell where most of the requests ended: at the name of the server, at the
// connection, at the encryption or at the answer.
//
// Every failed request is counted once, at the first step that failed. A
// good request is not counted and clears nothing. The Shelly, SvitloBot,
// MQTT and AIDA64 use no HTTPS and are not here. The counts are only in RAM:
// a restart clears them.
// Only plain C++ here, so the host test can check it
// (tests/test_fail_steps.cpp).
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

namespace uspmini {

enum class FailStep : uint8_t {
  Name,        // the address of the server was not found
  Connection,  // the server did not take the connection
  Tls,         // the encryption was not set up: certificate, silence, time
  Answer,      // no answer, or one that broke off, was too old or not valid
  Refused,     // the server answered with an error, for example 429 or 503
  Wifi,        // the panel had no Wi-Fi when the request ended
  PutOff,      // the panel itself had no memory for the request or for its
               // answer, or no time of day
};
constexpr uint8_t kFailStepCount = uint8_t(FailStep::PutOff) + 1;
// Their names in /api/status, kept in flash.
constexpr char kFailStepNames[kFailStepCount][11] USP_FLASH = {
    "name", "connection", "tls", "answer", "refused", "wifi", "putOff"};

// BearSSL::getLastSSLError() of the ESP8266 core: no memory for the encryption.
constexpr int kTlsNoMemory = -1000;

/**
 * The step at which a request failed.
 *
 * @param online   Wi-Fi is connected now.
 * @param reached  the last step that the request started.
 * @param status   its HTTP code; negative without an answer, 0: not sent.
 * @param good     that code is one the request asked for, and it came in time.
 * @param tls      its TLS error, 0 for none.
 */
constexpr FailStep failStep(bool online, FailStep reached, int status, bool good, int tls) {
  return !online                                        ? FailStep::Wifi
         : !status || (status < 0 && tls == kTlsNoMemory) ? FailStep::PutOff
         : status > 0 && !good                          ? FailStep::Refused
                                                        : reached;
}

class FailSteps {
 public:
  void note(FailStep step) {
    uint16_t& count = counts_[uint8_t(step)];
    if (count < UINT16_MAX) ++count;   // stops there, never starts again from 0
  }
  uint16_t of(FailStep step) const { return counts_[uint8_t(step)]; }

 private:
  uint16_t counts_[kFailStepCount] = {};
};

}  // namespace uspmini
