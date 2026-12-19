// MiniNotice.h — short messages sent over MQTT (issue 108, phase 3).
//
// The same MQTT topic as the "Home server" screen (MqttSettings::
// widgetTopic) can also carry a short message for the whole screen, as
// /api/notify shows it:
//
//     {"notice":"Washing is done","sec":15,"id":"washer"}
//
//   "notice"  the text, 1 to 96 bytes (about 48 Cyrillic letters), one line
//             of UTF-8 without control characters; the card breaks it into
//             up to four lines by itself.
//   "sec"     seconds on the screen, 3 to 60; 10 when left out.
//   "id"      optional name of the message, up to 16 bytes. A message
//             that is the same as the last one shown (the same "id", or
//             the same text when there is no "id") is not shown again
//             within five minutes of it, so a sender that repeats itself
//             does not keep covering the screen.
//
// Limits that keep the screen usable and alerts first:
//   - at most one message every 10 seconds; one that comes sooner is
//     dropped (NoticeError::TooSoon), not kept for later;
//   - a retained message is never shown: the session skips it before it
//     reaches this code (MiniMqttSession.h);
//   - during an alert, or the test alert of the web page, a message is not
//     taken (NoticeError::Alert), and an alert or test alert that begins
//     later removes the message at once (MiniMode::drawNotice()).
//
// Plain C++ without the chip: tested on a computer (tests/test_notice.cpp).
#pragma once
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>
#include "MiniWidget.h"   // readWidgetText(), readWidgetWhole(): the same rules

namespace uspmini {

constexpr size_t kNoticeTextBytes = 96;       // as /api/notify
constexpr uint8_t kNoticeSecMin = 3;          // seconds on the screen,
constexpr uint8_t kNoticeSecMax = 60;         // also as /api/notify
constexpr uint8_t kNoticeSecDefault = 10;
constexpr uint32_t kNoticeGapMs = 10000;      // at most one message per 10 s
constexpr uint32_t kNoticeRepeatMs = 300000;  // the same one: not within 5 min

/**
 * What became of a message. The numbers share one byte with WidgetError
 * (MqttSession::refusal()), so they start at 64, far above its values.
 * None (0) means the message is on the screen.
 */
enum class NoticeError : uint8_t {
  None = 0,
  Text = 64,  // "notice": not 1 to 96 bytes of text
  Sec,        // "sec": not whole seconds from 3 to 60
  Id,         // "id": not up to 16 bytes of text
  Repeat,     // the same message within five minutes
  TooSoon,    // less than 10 s after the last message shown
  Alert,      // an alert or the test alert is on: alerts come first
  NoMemory    // no memory for the text just now
};
static_assert(uint8_t(WidgetError::Tone) < uint8_t(NoticeError::Text),
              "notice and widget reasons must not share a number");

/** A message as it was read. */
struct Notice {
  char text[kNoticeTextBytes + 1];
  char id[17];   // "" when the sender gave none
  uint8_t sec;
};

/**
 * True when the JSON object `root` is a message: it has the key "notice"
 * and no "items". Anything else on the topic is taken as values for the
 * screen. A text with "items" stays values even with a "notice" in it:
 * the values have always ignored fields they do not know, so such a text
 * sent before messages existed still updates the screen as it did.
 */
inline bool isNotice(JsonObjectConst root) {
  return !root[USP_KEY("notice")].isUnbound() && root[USP_KEY("items")].isUnbound();
}

/** Read the object `root` (isNotice() is true) into `out`. */
inline NoticeError readNotice(JsonObjectConst root, Notice& out) {
  if (!readWidgetText(out.text, root[USP_KEY("notice")], false)) return NoticeError::Text;
  if (!readWidgetWhole(root[USP_KEY("sec")], out.sec, kNoticeSecMin, kNoticeSecMax,
                       kNoticeSecDefault))
    return NoticeError::Sec;
  if (!readWidgetText(out.id, root[USP_KEY("id")], true)) return NoticeError::Id;
  return NoticeError::None;
}

/**
 * A short number for "the same message": FNV-1a of the "id", or of the
 * text when there is no "id". The first byte says which of the two it is,
 * so the id "door" and the text "door" are not the same message. Two
 * different messages get the same number only by a rare chance; then the
 * second one waits five minutes.
 */
inline uint32_t noticeKey(const Notice& n) {
  uint32_t hash = 2166136261u;
  hash ^= uint8_t(n.id[0] ? 'I' : 'T');   // id or text
  hash *= 16777619u;
  for (const char* c = n.id[0] ? n.id : n.text; *c; ++c) {
    hash ^= uint8_t(*c);
    hash *= 16777619u;
  }
  return hash;
}

/**
 * Duplicate and rate limit of the messages shown. Keeps only the last
 * message shown: 9 bytes of memory, whatever the sender does.
 */
class NoticeGate {
 public:
  /** May the message with `key` be shown now? None when it may. */
  NoticeError check(uint32_t key, uint32_t now) {
    forget(now);
    if (shown_ && key == lastKey_) return NoticeError::Repeat;
    if (shown_ && now - lastAt_ < kNoticeGapMs) return NoticeError::TooSoon;
    return NoticeError::None;
  }
  /** The message with `key` is on the screen now. */
  void shown(uint32_t key, uint32_t now) {
    lastKey_ = key;
    lastAt_ = now;
    shown_ = true;
  }
  /**
   * Forget the last message once five minutes have passed. Called often
   * (MiniMqtt::service()), so a time read after millis() starts again
   * from 0 (about 49.7 days) is never compared with a very old one.
   */
  void forget(uint32_t now) {
    if (shown_ && now - lastAt_ >= kNoticeRepeatMs) shown_ = false;
  }

 private:
  uint32_t lastKey_ = 0;
  uint32_t lastAt_ = 0;
  bool shown_ = false;
};

}  // namespace uspmini
