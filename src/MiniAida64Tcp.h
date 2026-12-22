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
  Aida64Tcp(IPAddress address, uint16_t port) : address_(address), port_(port) {}
  ~Aida64Tcp() override { close(); }
  Aida64Tcp(const Aida64Tcp&) = delete;
  Aida64Tcp& operator=(const Aida64Tcp&) = delete;

  Aida64Connect begin() override;
  Aida64Connect poll() override;
  int read() override;
  bool connected() override;
  void close() override;

 private:
  IPAddress address_;
  uint16_t port_;
  NetClient* client_ = nullptr;
  uint8_t requestSent_ = 0;
};

}  // namespace uspmini
#endif
