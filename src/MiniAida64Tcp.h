#pragma once

#include "MiniAida64Session.h"

#ifndef USP_MINI_AIDA64
#define USP_MINI_AIDA64 0
#endif

#if USP_MINI_AIDA64
#include "Platform.h"
#include <new>

namespace uspmini {

// Numeric IPv4 only. Opening may wait briefly in the Arduino network core;
// polling and reading do not wait for a remote response.
class Aida64Tcp final : public Aida64Port {
 public:
  Aida64Tcp(const IPAddress& address, uint16_t port) : address_(address), port_(port) {}
  ~Aida64Tcp() override { close(); }
  Aida64Tcp(const Aida64Tcp&) = delete;
  Aida64Tcp& operator=(const Aida64Tcp&) = delete;

  bool matches(const IPAddress& address, uint16_t port) const {
    return port_ == port && address_ == address;
  }

  Aida64Connect begin() override;
  Aida64Connect poll() override;
  int read() override;
  size_t read(uint8_t* out, size_t capacity) override {
    if (!client_ || !capacity) return 0;
    const int available = client_->available();
    if (available <= 0) return 0;
    const size_t count = capacity < size_t(available) ? capacity : size_t(available);
    const int received = client_->read(out, count);
    return received > 0 ? size_t(received) : 0;
  }
  bool connected() override;
  void close() override;

 private:
  NetClient* client_ = nullptr;
  IPAddress address_;
  uint16_t port_;
  uint8_t requestSent_ = 0;
};

}  // namespace uspmini
#endif
