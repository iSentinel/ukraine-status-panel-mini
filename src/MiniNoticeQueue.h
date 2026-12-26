// MiniNoticeQueue.h — the waiting line of the short messages (F15).
//
// Every message that comes over MQTT (MiniNotice.h), and one sent to
// /api/notify with a priority, a lifetime or a name, waits here for its
// turn on the screen:
//
//   - the most important message goes first; among equals the oldest one;
//   - at most kNoticeWaitMax messages wait. In a full line a more important
//     message takes the place of the last one; any other is refused (Full);
//   - a message that is still waiting when its "ttl" is over is dropped;
//   - a message with the name of a waiting one replaces it;
//   - the same message as the last one shown is refused for five minutes;
//   - after every message the usual screen stays for kNoticePauseMs, so a
//     sender that never stops cannot hide the state of the alerts;
//   - a more important message does not wait for the end of the one on the
//     screen: it takes over once that one was shown for kNoticeSeenMs.
//
// Alerts come first: during an alert or the test alert nothing is shown,
// and the messages wait (their "ttl" goes on). A message taken off the
// screen before kNoticeSeenMs goes back to the line and is shown again.
//
// The memory of a message is taken when it comes and freed after its turn:
// about 110 bytes each, so an unused line costs almost nothing.
//
// Plain C++ without the chip: tested on a computer
// (tests/test_notice_queue.cpp).
#pragma once
#include <memory>
#include <new>
#include <string.h>
#include <utility>
#include "MiniNotice.h"

namespace uspmini {

constexpr uint8_t kNoticeWaitMax = 4;         // messages that may wait
constexpr uint32_t kNoticePauseMs = 10000;    // the usual screen between two
constexpr uint32_t kNoticeSeenMs = 3000;      // shown this long: was seen
constexpr uint32_t kNoticeRepeatMs = 300000;  // the same one: not within 5 min

class NoticeQueue {
 public:
  /** What the screen needs of a message. */
  struct Item {
    uint32_t key;   // noticeKey()
    uint32_t at;    // millis() when it came
    uint16_t ttl;
    uint8_t sec;
    NoticePriority priority;
    char text[kNoticeTextBytes + 1];
  };

  /** Take a message into the line; None when it was taken. */
  NoticeError add(const Notice& notice, uint32_t now) {
    expire(now);
    const uint32_t key = noticeKey(notice);
    const uint8_t same = find(key);
    if (same == count_) {
      if (known_ && key == lastKey_) return NoticeError::Repeat;
      if (full() && waiting_[count_ - 1]->priority >= notice.priority) return NoticeError::Full;
    }
    std::unique_ptr<Item> item(new (std::nothrow) Item);
    if (!item) return NoticeError::NoMemory;   // the line stays as it was
    item->key = key;
    item->at = now;
    item->ttl = notice.ttl;
    item->sec = notice.sec;
    item->priority = notice.priority;
    memcpy(item->text, notice.text, sizeof(item->text));
    if (same < count_) {
      remove(same);
    } else if (full()) {
      remove(count_ - 1);
      ++lost_;
    }
    insert(std::move(item), false);
    return NoticeError::None;
  }

  /**
   * One step; call it on every screen update.
   *
   * @param busy something that comes first is on the screen: an alert, the
   *             test alert or a message that did not go through this line.
   * @return the message to put on the screen now, or nullptr when nothing
   *         changes. It is valid until the next call.
   */
  const Item* step(uint32_t now, bool busy) {
    expire(now);
    if (busy) {
      interrupt(now);
      rest(now);
      return nullptr;
    }
    if (current_ && now - shownAt_ >= uint32_t(current_->sec) * 1000u) {
      current_.reset();
      rest(now);
    }
    if (!count_ || !mayStart(now)) return nullptr;
    current_ = std::move(waiting_[0]);
    remove(0);
    shownAt_ = now;
    lastKey_ = current_->key;
    known_ = true;
    return current_.get();
  }

  /** Drop every waiting message and free its memory. */
  void clear() {
    lost_ += count_;
    while (count_) remove(count_ - 1);
  }

  /** Messages that wait for their turn. */
  uint8_t waiting() const { return count_; }
  /** Messages taken since start that were dropped without being shown. */
  uint16_t lost() const { return lost_; }

 private:
  bool full() const { return count_ >= kNoticeWaitMax; }

  /** Place of the waiting message with `key`; count_ when there is none. */
  uint8_t find(uint32_t key) const {
    uint8_t i = 0;
    while (i < count_ && waiting_[i]->key != key) ++i;
    return i;
  }

  /** May the first waiting message go on the screen now? */
  bool mayStart(uint32_t now) const {
    if (!current_) return !resting_;
    return waiting_[0]->priority > current_->priority && now - shownAt_ >= kNoticeSeenMs;
  }

  /** The usual screen stays from `now` on for kNoticePauseMs. */
  void rest(uint32_t now) {
    resting_ = true;
    restAt_ = now;
  }

  /** The message on the screen had to go. Not seen yet: it waits again. */
  void interrupt(uint32_t now) {
    if (!current_) return;
    if (now - shownAt_ < kNoticeSeenMs) {
      insert(std::move(current_), true);
      known_ = false;
    }
    current_.reset();
  }

  /**
   * End what is over. Called often, so a time read after millis() starts
   * again from 0 (about 49.7 days) is never compared with a very old one.
   */
  void expire(uint32_t now) {
    if (known_ && now - shownAt_ >= kNoticeRepeatMs) known_ = false;
    if (resting_ && now - restAt_ >= kNoticePauseMs) resting_ = false;
    for (uint8_t i = count_; i-- > 0;) {
      if (now - waiting_[i]->at < uint32_t(waiting_[i]->ttl) * 1000u) continue;
      remove(i);
      ++lost_;
    }
  }

  /** Put a message behind the more important ones; `first` among equals. */
  void insert(std::unique_ptr<Item> item, bool first) {
    uint8_t place = count_++;
    for (; place > 0; --place) {
      const NoticePriority before = waiting_[place - 1]->priority;
      if (before > item->priority || (!first && before == item->priority)) break;
      waiting_[place] = std::move(waiting_[place - 1]);
    }
    waiting_[place] = std::move(item);
  }

  /** Free the place `i`; the messages behind it move up. */
  void remove(uint8_t i) {
    for (--count_; i < count_; ++i) waiting_[i] = std::move(waiting_[i + 1]);
    waiting_[count_].reset();
  }

  // One place more than may wait: for a message that has to go back.
  std::unique_ptr<Item> waiting_[kNoticeWaitMax + 1];
  std::unique_ptr<Item> current_;   // on the screen now
  uint32_t shownAt_ = 0;    // when the last message went on the screen
  uint32_t restAt_ = 0;     // when the pause began
  uint32_t lastKey_ = 0;    // the last message shown, while known_
  uint16_t lost_ = 0;
  uint8_t count_ = 0;       // messages in waiting_
  bool known_ = false;
  bool resting_ = false;
};

}  // namespace uspmini
