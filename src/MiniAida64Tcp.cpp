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
  static_assert(size <= UINT8_MAX, "HTTP request offset must fit in uint8_t");
  if (requestSent_ == size) return Aida64Connect::Ready;
  const size_t remaining = size - requestSent_;
#if defined(ARDUINO_ARCH_ESP32)
  const int sent = ::send(client_->fd(), kRequest + requestSent_, remaining, MSG_DONTWAIT);
  if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
    return Aida64Connect::Pending;
  if (sent <= 0) return Aida64Connect::Failed;
#else
  const int writable = client_->availableForWrite();
  if (writable <= 0) return Aida64Connect::Pending;
  const size_t count = remaining < size_t(writable) ? remaining : size_t(writable);
  const size_t sent = client_->write(
      reinterpret_cast<const uint8_t*>(kRequest + requestSent_), count);
  if (!sent) return Aida64Connect::Pending;
#endif
  if (size_t(sent) > remaining) return Aida64Connect::Failed;
  requestSent_ += sent;
  return requestSent_ == size ? Aida64Connect::Ready : Aida64Connect::Pending;
}

int Aida64Tcp::read() {
  return client_ && client_->available() > 0 ? client_->read() : -1;
}

bool Aida64Tcp::connected() {
  return client_ && netConnected() && ESP.getFreeHeap() >= kMinHeap &&
      client_->connected();
}

void Aida64Tcp::close() {
  requestSent_ = 0;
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
