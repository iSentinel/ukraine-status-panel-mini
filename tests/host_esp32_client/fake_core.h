// Stand-in for the parts of the ESP32 network library (arduino-esp32
// 3.3.13) that the panel's clients use, with TLS and without, for the test of its time limits
// (client_cases.cpp). Time is a counter that only the stand-ins move. The
// waits follow the core's own code: which limit it uses for each step, and
// that a line of the headers waits for every byte separately.
#pragma once
#include <cerrno>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

// ---- time ------------------------------------------------------------------
inline uint32_t clockMs = 0;
void networkTask();   // gives the late answers of the lookup, see below
inline uint32_t millis() { return clockMs; }
inline void delay(uint32_t ms) {
  while (ms--) {
    ++clockMs;
    networkTask();
  }
}

// ---- what the network does in a case ---------------------------------------
constexpr uint32_t kNever = UINT_MAX;
struct Network {
  bool addressKnown = true;    // the library still has the address
  uint32_t lookupMs = 0;       // time until the answer, kNever: no answer
  bool nameExists = true;
  uint32_t tcpMs = 0;
  uint32_t tlsMs = 0;
  uint32_t writeMs = 0;
  size_t sendRoom = SIZE_MAX;   // without TLS: bytes the connection takes at once
  uint32_t roomMs = kNever;     // time until it has that much room again
  uint32_t sentAt = 0;          // when it took bytes last
  size_t sentBytes = 0;
  int sendError = 0;            // the connection is broken: this error
  uint32_t handshakes = 0;     // how many were started
  std::string answer;          // the bytes of the answer
  uint32_t byteMs = 0;         // time between two of them
  size_t stopsAfter = SIZE_MAX;   // then the server says nothing more
};
inline Network net;

// ---- lookup of an address --------------------------------------------------
struct ip_addr_t {
  uint32_t value;
};
struct IPAddress {
  uint32_t value = 0;
  IPAddress() = default;
  explicit IPAddress(const ip_addr_t* from) : value(from->value) {}
};
using esp_err_t = int;
using err_t = int;
constexpr int ESP_OK = 0, ERR_OK = 0, ERR_INPROGRESS = -5;
using DnsAnswer = void (*)(const char*, const ip_addr_t*, void*);

// The answers that are still on their way.
struct Pending {
  DnsAnswer call = nullptr;
  void* arg = nullptr;
  uint32_t at = 0;
  ip_addr_t ip{};
};
inline Pending pending[4];
inline uint32_t nextAddress = 1;   // every question gets another address

inline err_t dns_gethostbyname(const char*, ip_addr_t* known, DnsAnswer call, void* arg) {
  const ip_addr_t ip{nextAddress++};
  if (net.addressKnown) {
    *known = ip;
    return ERR_OK;
  }
  if (net.lookupMs == kNever) return ERR_INPROGRESS;
  for (Pending& slot : pending) {
    if (slot.call) continue;
    slot = Pending{call, arg, clockMs + net.lookupMs, ip};
    return ERR_INPROGRESS;
  }
  return -1;
}
inline void networkTask() {
  for (Pending& slot : pending) {
    if (!slot.call || int32_t(clockMs - slot.at) < 0) continue;
    const Pending due = slot;
    slot = Pending{};
    due.call("", net.nameExists ? &due.ip : nullptr, due.arg);
  }
}
inline esp_err_t esp_netif_tcpip_exec(esp_err_t (*run)(void*), void* arg) { return run(arg); }

// ---- TLS client ------------------------------------------------------------
struct sslclient_context {
  unsigned long socket_timeout = 0;
  unsigned long handshake_timeout = 120000;
  int last_error = 0;
};
/** Wait for a step of the given length, at most `limit` ms. */
inline bool passes(uint32_t takes, uint32_t limit) {
  delay(takes < limit ? takes : limit);
  return takes < limit;
}
inline int ssl_starttls_handshake(sslclient_context* ssl) {
  ++net.handshakes;
  return passes(net.tlsMs, ssl->handshake_timeout) ? 1 : -1;
}

class Stream {
 public:
  virtual ~Stream() = default;
  virtual int read() = 0;
  void setTimeout(unsigned long ms) { _timeout = ms; }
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
      delay(1);   // here the core only turns round
    } while (millis() - begun < _timeout);
    return -1;
  }
  unsigned long _timeout = 1000;
};

// The socket call that sends without waiting: takes what there is room for.
constexpr int MSG_DONTWAIT = 0x08;
inline int send(int, const void*, size_t size, int) {
  const bool full = net.sentBytes && (net.roomMs == kNever || millis() - net.sentAt < net.roomMs);
  if (net.sendError || full || !net.sendRoom) {
    errno = net.sendError ? net.sendError : EAGAIN;
    return -1;
  }
  const size_t taken = size < net.sendRoom ? size : net.sendRoom;
  net.sentAt = millis();
  net.sentBytes += taken;
  return int(taken);
}

// The client without TLS.
class NetworkClient : public Stream {
 public:
  uint32_t address = 0;   // of the last connection
  bool open = false;

  virtual void setConnectionTimeout(uint32_t ms) { _timeout = int(ms); }
  virtual int connect(const char*, uint16_t, int32_t) { return 0; }
  virtual int connect(IPAddress ip, uint16_t, int32_t limit) {
    address = ip.value;
    // A connection made in the very last moment is still good for the core.
    open = passes(net.tcpMs, uint32_t(limit)) || net.tcpMs == uint32_t(limit);
    got_ = 0;
    answerAt_ = millis();
    return open;
  }
  virtual void stop() { open = false; }
  virtual int fd() const { return open ? 3 : -1; }
  virtual size_t write(uint8_t) { return 0; }
  virtual size_t write(const uint8_t*, size_t) { return 0; }
  virtual int available() { return open && ready() ? 1 : 0; }
  virtual uint8_t connected() { return open; }
  int read() override { return available() ? uint8_t(net.answer[got_++]) : -1; }
  virtual int read(uint8_t* to, size_t) {
    const int c = NetworkClient::read();
    if (c < 0) return -1;
    *to = uint8_t(c);
    return 1;
  }
  virtual int peek() { return available() ? uint8_t(net.answer[got_]) : -1; }

 protected:
  bool ready() const {
    return got_ < net.answer.size() && got_ < net.stopsAfter &&
           millis() - answerAt_ >= uint32_t(got_ + 1) * net.byteMs;
  }
  int _timeout = 0;   // hides the one of Stream, as in the core

 private:
  size_t got_ = 0;
  uint32_t answerAt_ = 0;
};

class NetworkClientSecure : public NetworkClient {
 public:
  using NetworkClient::connect;
  int connect(IPAddress ip, uint16_t port, const char*, const char*, const char*, const char*) {
    const uint32_t limit = _timeout <= 0 ? 30000 : _timeout;
    sslclient->socket_timeout = limit;
    NetworkClient::connect(ip, port, int32_t(limit));
    if (!_stillinPlainStart) sslclient->last_error = ssl_starttls_handshake(sslclient.get());
    return open;
  }
  void setPlainStart() { _stillinPlainStart = true; }
  int lastError(char*, size_t) { return sslclient->last_error; }
  size_t write(const uint8_t*, size_t size) override {
    return passes(net.writeMs, sslclient->socket_timeout) ? size : 0;
  }

 protected:
  std::shared_ptr<sslclient_context> sslclient = std::make_shared<sslclient_context>();
  bool _stillinPlainStart = false;
  const char* _CA_cert = nullptr;
  const char* _cert = nullptr;
  const char* _private_key = nullptr;
};
