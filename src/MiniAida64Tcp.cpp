#include "MiniAida64Tcp.h"

#if USP_MINI_AIDA64
#include "WifiReserve.h"
#include "Net.h"
#if defined(ARDUINO_ARCH_ESP32)
#include <lwip/sockets.h>
#include <errno.h>
#endif

namespace uspmini {
namespace {
constexpr uint32_t kOpenMs = 100;
constexpr uint32_t kMinHeap = WifiReserveFreeHeap + 4096;
constexpr char kRequest[] =
    "GET /sse HTTP/1.0\r\nAccept: text/event-stream\r\n\r\n";
}

Aida64Connect Aida64Tcp::begin() {
  close();
  if (!port_ || !netConnected() || ESP.getFreeHeap() < kMinHeap)
    return Aida64Connect::Failed;
  client_ = new (std::nothrow) NetClient();
  if (!client_) return Aida64Connect::Failed;
#if defined(ARDUINO_ARCH_ESP32)
  const bool ok = client_->connect(address_, port_, int32_t(kOpenMs));
#else
  client_->setTimeout(kOpenMs);
  const bool ok = client_->connect(address_, port_);
#endif
  if (!ok) { close(); return Aida64Connect::Failed; }
  client_->setNoDelay(true);
  return poll();
}

Aida64Connect Aida64Tcp::poll() {
  if (!connected()) return Aida64Connect::Failed;
  constexpr size_t size = sizeof(kRequest) - 1;
#if defined(ARDUINO_ARCH_ESP32)
  const int sent = ::send(client_->fd(), kRequest, size, MSG_DONTWAIT);
  if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
    return Aida64Connect::Pending;
  return sent == int(size) ? Aida64Connect::Ready : Aida64Connect::Failed;
#else
  if (client_->availableForWrite() < int(size)) return Aida64Connect::Pending;
  return client_->write(reinterpret_cast<const uint8_t*>(kRequest), size) == size
      ? Aida64Connect::Ready : Aida64Connect::Failed;
#endif
}

int Aida64Tcp::read() {
  return client_ && client_->available() > 0 ? client_->read() : -1;
}

bool Aida64Tcp::connected() {
  return client_ && netConnected() && ESP.getFreeHeap() >= kMinHeap &&
      client_->connected();
}

void Aida64Tcp::close() {
  if (!client_) return;
#if defined(ARDUINO_ARCH_ESP32)
  client_->stop();
#else
  client_->abort();
#endif
  delete client_;
  client_ = nullptr;
}

}  // namespace uspmini
#endif
