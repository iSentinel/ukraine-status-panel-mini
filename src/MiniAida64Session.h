#pragma once

#include "MiniAida64Fps.h"
#include "MiniFlashText.h"

namespace uspmini {

enum class Aida64Link : uint8_t { Off, Waiting, Connecting, Streaming };
enum class Aida64Problem : uint8_t { None, Connect, Timeout, Closed, Stale, Reload };

// Only fixed, already quoted JSON values. Read via writeFlash on the panel.
inline const char* aida64ProblemJson(Aida64Problem problem) {
  static constexpr char names[][10] USP_FLASH = {
      "\"\"", "\"connect\"", "\"timeout\"", "\"closed\"", "\"stale\"", "\"reload\""};
  constexpr size_t count = sizeof(names) / sizeof(names[0]);
  static_assert(count == size_t(Aida64Problem::Reload) + 1, "problem list");
  const uint8_t index = uint8_t(problem);
  return names[index < count ? index : 0];
}

enum class Aida64Connect : uint8_t { Pending, Ready, Failed };

// Transport contract: begin may have a short bounded connect wait;
// poll/read must not wait for network I/O.
// Ready means the HTTP GET request has been fully transmitted.
class Aida64Port {
 public:
  virtual Aida64Connect begin() = 0;
  virtual Aida64Connect poll() = 0;
  // Return immediately with at most capacity bytes, or zero when idle.
  virtual size_t read(uint8_t* out, size_t capacity) = 0;
  virtual bool connected() = 0;
  virtual void close() = 0;

 protected:
  // Sessions borrow a port. Only its concrete owner can destroy it.
  ~Aida64Port() = default;
};

// The wait after a failed try to reach the PC. It outlives the session, so a
// connection given up for a moment does not come back before its time.
struct Aida64Retry {
  uint32_t since = 0;      // millis() when the wait began
  uint16_t delayMs = 0;    // how long it is, 0: no try has failed
  Aida64Problem problem = Aida64Problem::None;

  uint32_t leftMs(uint32_t now) const {
    const uint32_t elapsed = now - since;
    return elapsed < delayMs ? delayMs - elapsed : 0;
  }
};

class Aida64Session {
 public:
  static constexpr uint32_t kStaleMs = 15000;
  static constexpr uint32_t kConnectMs = 3000;
  static constexpr uint32_t kRetryMs = 5000;
  static constexpr uint16_t kMaxRetryMs = 30000;
  static constexpr size_t kReadBudget = 128;

  Aida64Session() = default;
  /** Goes on after a session that ended with `earlier`. */
  explicit Aida64Session(const Aida64Retry& earlier)
      : stateTime_(earlier.since), delayMs_(earlier.delayMs), problem_(earlier.problem) {}
  /** The wait to keep when this session is given up; a try that is cut off
   *  or has brought no reading yet counts from its own start. */
  Aida64Retry retryState() const { return {stateTime_, delayMs_, problem_}; }

  void service(uint32_t now, bool enabled, Aida64Port& port, bool connectFits = true, bool readFits = true) {
    if (!enabled) {
      if (link_ != Aida64Link::Off) reset(port);
      clearFailures();
      link_ = Aida64Link::Off;
      return;
    }
    dropOldSample(now);
    if (link_ == Aida64Link::Off ||
        (link_ == Aida64Link::Waiting && !retryInMs(now))) {
      if (!connectFits) return;
      stateTime_ = now;
      link_ = Aida64Link::Connecting;
      advance(now, port, port.begin());
    } else if (link_ == Aida64Link::Connecting) {
      if (now - stateTime_ >= kConnectMs) retry(now, port, Aida64Problem::Timeout);
      else if (readFits) advance(now, port, port.poll());
    }
    if (link_ != Aida64Link::Streaming) return;
    if (!port.connected()) { retry(now, port, Aida64Problem::Closed); return; }
    if (now - stateTime_ >= kStaleMs) { retry(now, port, Aida64Problem::Stale); return; }
    if (!readFits) return;
    uint8_t buffer[32];
    static_assert(kReadBudget <= UINT8_MAX, "compact read budget");
    uint8_t remaining = kReadBudget;
    while (remaining) {
      const uint8_t capacity = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
      const size_t count = port.read(buffer, capacity);
      if (!count) break;
      if (count > capacity) {
        retry(now, port, Aida64Problem::Closed);
        return;
      }
      remaining -= count;
      for (uint8_t i = 0; i < count; ++i) {
        const char c = char(buffer[i]);
        if (parser_.feed(c, sample_)) {
          stateTime_ = sampleTime_ = now;
          clearFailures();
          ++frames_;
          fps_.update(now, sample_);
        }
        if (c == '\n' && parser_.takeReload()) {
          retry(now, port, Aida64Problem::Reload);
          return;
        }
      }
    }
    if (!port.connected()) retry(now, port, Aida64Problem::Closed);
  }

  /**
   * Closes the connection for a moment: a download needs its memory. The next
   * service() opens it again at once. The last readings stay on the screen
   * until they are too old.
   */
  void pause(Aida64Port& port) {
    if (link_ != Aida64Link::Connecting && link_ != Aida64Link::Streaming) return;
    port.close();
    parser_.reset();
    link_ = Aida64Link::Off;
  }

  Aida64Problem problem() const { return problem_; }
  uint32_t retryInMs(uint32_t now) const {
    return link_ == Aida64Link::Waiting ? retryState().leftMs(now) : 0;
  }

  bool fresh(uint32_t now) const {
    return sample_.valid && now - sampleTime_ < kStaleMs;
  }
  const Aida64Sample& sample() const { return sample_; }
  const Aida64FpsHistory& fps() const { return fps_; }
  Aida64Link link() const { return link_; }
  uint32_t frames() const { return frames_; }
  uint32_t retries() const { return retries_; }
  uint32_t ageMs(uint32_t now) const { return sample_.valid ? now - sampleTime_ : UINT32_MAX; }

 private:
  // Readings may outlive their connection (pause()), but not kStaleMs.
  void dropOldSample(uint32_t now) {
    if (!sample_.valid || fresh(now)) return;
    sample_ = {};
    fps_.clear();
  }
  void reset(Aida64Port& port) {
    port.close();
    parser_.reset();
    sample_ = {};
    fps_.clear();
  }
  // A socket alone does not prove RemoteSensor is delivering readings.
  // Clear the delay only on a usable frame or an explicit shutdown.
  void clearFailures() {
    delayMs_ = 0;
    problem_ = Aida64Problem::None;
  }
  void retry(uint32_t now, Aida64Port& port, Aida64Problem why) {
    problem_ = why;
    delayMs_ = !delayMs_ ? kRetryMs : delayMs_ >= kMaxRetryMs / 2
        ? kMaxRetryMs : delayMs_ * 2;
    ++retries_;
    reset(port);
    stateTime_ = now;
    link_ = Aida64Link::Waiting;
  }
  void advance(uint32_t now, Aida64Port& port, Aida64Connect result) {
    if (result == Aida64Connect::Failed) retry(now, port, Aida64Problem::Connect);
    else if (result == Aida64Connect::Ready) {
      link_ = Aida64Link::Streaming;
      stateTime_ = now;
    }
  }

  Aida64Stream parser_{true};
  Aida64Sample sample_;
  Aida64FpsHistory fps_;
  // Retry, connect and stream phases use mutually exclusive timestamps.
  uint32_t stateTime_ = 0;
  uint32_t sampleTime_ = 0;   // when the last usable frame arrived
  uint32_t frames_ = 0, retries_ = 0;
  uint16_t delayMs_ = 0;
  Aida64Problem problem_ = Aida64Problem::None;
  Aida64Link link_ = Aida64Link::Off;
};

}  // namespace uspmini
