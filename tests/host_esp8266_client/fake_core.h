// Stand-in for the parts of the ESP8266 core 3.1.2 that the panel's TLS
// client uses, for the test of its time limits (client_cases.cpp). Time is
// a counter that only the stand-ins move. timedRead() follows the core's own
// code: it waits for every byte of a line separately.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "MiniFailSteps.h"

// ---- time ------------------------------------------------------------------
inline uint32_t clockMs = 0;
inline uint32_t millis() { return clockMs; }

// ---- what the server does in a case ----------------------------------------
struct Server {
  std::string answer;     // the bytes of the answer
  uint32_t firstMs = 0;   // the first byte comes so long after the connection
  uint32_t byteMs = 0;    // time between two bytes
};
inline Server server;

class Stream {
 public:
  virtual ~Stream() = default;
  virtual int read() = 0;
  void setTimeout(unsigned long ms) { _timeout = ms; }
  unsigned long getTimeout() const { return _timeout; }
  std::string readStringUntil(char end) {
    std::string line;
    for (int c = timedRead(); c >= 0 && c != end; c = timedRead()) line += char(c);
    return line;
  }

 protected:
  int timedRead() {
    const uint32_t begun = millis();
    do {
      const int c = read();
      if (c >= 0) return c;
      if (_timeout == 0) return -1;
      ++clockMs;   // here the core only turns round
    } while (millis() - begun < _timeout);
    return -1;
  }
  unsigned long _timeout = 1000;
};

/** The connection without TLS; the one with TLS reads the same way. */
class WiFiClient : public Stream {
 public:
  virtual std::unique_ptr<WiFiClient> clone() const { return nullptr; }
  using Stream::read;
  virtual int connect(const char*, uint16_t) {
    opened_ = millis();
    got_ = 0;
    return 1;
  }
  virtual int available() { return int(came() - got_); }
  virtual uint8_t connected() { return 1; }
  int read() override { return available() ? uint8_t(server.answer[got_++]) : -1; }
  virtual int read(uint8_t* to, size_t size) {
    size_t n = 0;
    while (n < size && available()) to[n++] = uint8_t(read());
    return n ? int(n) : -1;
  }
  virtual int peek() { return available() ? uint8_t(server.answer[got_]) : -1; }
  virtual size_t peekAvailable() { return size_t(available()); }
  virtual size_t write(uint8_t) { return 1; }
  virtual size_t write(const uint8_t*, size_t size) { return size; }
  virtual int availableForWrite() { return 1; }

 private:
  /** How many bytes of the answer have arrived by now. */
  size_t came() const {
    const uint32_t passed = millis() - opened_;
    if (passed < server.firstMs) return 0;
    const size_t all = server.answer.size();
    if (!server.byteMs) return all;
    const size_t n = (passed - server.firstMs) / server.byteMs + 1;
    return n < all ? n : all;
  }
  uint32_t opened_ = 0;
  size_t got_ = 0;
};

/** The core's own TLS connection, which has a time limit of its own. */
struct TlsConnection {
  unsigned long timeout = 5000;
  void setTimeout(unsigned long ms) { timeout = ms; }
  unsigned long getTimeout() const { return timeout; }
};

namespace BearSSL {
class WiFiClientSecure : public WiFiClient {
 public:
  int getLastSSLError() { return 0; }

 protected:
  TlsConnection tls_;
  TlsConnection* _owned = &tls_;
};
}  // namespace BearSSL

// The limit of the handshake, applied inside the core's calls in the panel.
struct HandshakeLimit {
  TlsConnection* transport;
  uint32_t start;
  uint32_t budget;
  uspmini::FailStep* step;
};
inline const HandshakeLimit* handshakeLimit = nullptr;
