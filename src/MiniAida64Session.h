#pragma once

#include "MiniAida64Stream.h"

namespace uspmini {

enum class Aida64Link : uint8_t { Off, Waiting, Connecting, Streaming };
enum class Aida64Connect : uint8_t { Pending, Ready, Failed };

// Transport contract: begin may have a short bounded connect wait;
// poll/read must not wait for network I/O.
// Ready means the HTTP GET request has been fully transmitted.
class Aida64Port {
 public:
  virtual ~Aida64Port() = default;
  virtual Aida64Connect begin() = 0;
  virtual Aida64Connect poll() = 0;
  virtual int read() = 0;  // -1: no byte immediately available
  virtual bool connected() = 0;
  virtual void close() = 0;
};

class Aida64Session {
 public:
  static constexpr uint32_t kStaleMs = 15000;
  static constexpr uint32_t kConnectMs = 3000;
  static constexpr uint32_t kRetryMs = 5000;
  static constexpr size_t kReadBudget = 128;

  void service(uint32_t now, bool enabled, Aida64Port& port, bool connectFits = true, bool readFits = true) {
    if (!enabled) {
      if (link_ != Aida64Link::Off) reset(port);
      link_ = Aida64Link::Off;
      return;
    }
    if (link_ == Aida64Link::Off ||
        (link_ == Aida64Link::Waiting && now - since_ >= kRetryMs)) {
      if (!connectFits) return;
      since_ = now;
      link_ = Aida64Link::Connecting;
      advance(now, port, port.begin());
    } else if (link_ == Aida64Link::Connecting) {
      if (now - since_ >= kConnectMs) retry(now, port);
      else if (readFits) advance(now, port, port.poll());
    }
    if (link_ != Aida64Link::Streaming) return;
    if (!port.connected() || now - last_ >= kStaleMs) { retry(now, port); return; }
    if (!readFits) return;
    for (size_t i = 0; i < kReadBudget; ++i) {
      const int c = port.read();
      if (c < 0) break;
      if (parser_.feed(char(c), sample_)) {
        last_ = now;
        received_ = true;
        ++frames_;
      }
      if (parser_.takeReload()) { retry(now, port); return; }
    }
    if (!port.connected() || now - last_ >= kStaleMs) retry(now, port);
  }

  bool fresh(uint32_t now) const {
    return received_ && now - last_ < kStaleMs;
  }
  const Aida64Sample& sample() const { return sample_; }
  Aida64Link link() const { return link_; }
  uint32_t frames() const { return frames_; }
  uint32_t retries() const { return retries_; }
  uint32_t ageMs(uint32_t now) const { return received_ ? now - last_ : UINT32_MAX; }

 private:
  void reset(Aida64Port& port) {
    port.close();
    parser_.reset();
    sample_ = {};
    received_ = false;
  }
  void retry(uint32_t now, Aida64Port& port) {
    ++retries_;
    reset(port);
    since_ = now;
    link_ = Aida64Link::Waiting;
  }
  void advance(uint32_t now, Aida64Port& port, Aida64Connect result) {
    if (result == Aida64Connect::Failed) retry(now, port);
    else if (result == Aida64Connect::Ready) {
      link_ = Aida64Link::Streaming;
      last_ = now;
    }
  }

  Aida64Stream parser_;
  Aida64Sample sample_;
  uint32_t since_ = 0, last_ = 0;
  uint32_t frames_ = 0, retries_ = 0;
  Aida64Link link_ = Aida64Link::Off;
  bool received_ = false;
};

}  // namespace uspmini
