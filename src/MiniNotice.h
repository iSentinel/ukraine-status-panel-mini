// MiniNotice.h — short messages sent over MQTT (issue 108, phase 3).
//
// The same MQTT topic as the "Home server" screen (MqttSettings::
// widgetTopic) can also carry a short message for the whole screen, as
// /api/notify shows it:
//
//     {"notice":"Washing is done","sec":15,"id":"washer",
//      "priority":"normal","ttl":300}
//
//   "notice"  the text, 1 to 96 bytes (about 48 Cyrillic letters), one line
//             of UTF-8 without control characters; the card breaks it into
//             up to four lines by itself.
//   "sec"     seconds on the screen, 3 to 60; 10 when left out.
//   "id"      optional name of the message, up to 16 bytes. Messages with
//             the same "id" (or the same text when there is no "id") count
//             as the same message.
//   "priority"  "low", "normal" (when left out) or "high".
//   "ttl"     seconds the message may wait for its turn, 10 to 3600; 300
//             when left out. After that it is dropped and never shown.
//
// Which message is shown when, repeats and the limits are in
// MiniNoticeQueue.h. A retained message is never shown: the session skips
// it before it reaches this code (MiniMqttSession.h).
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
constexpr uint16_t kNoticeTtlMin = 10;        // seconds a message may wait
constexpr uint16_t kNoticeTtlMax = 3600;
constexpr uint16_t kNoticeTtlDefault = 300;

/** How important a message is: a higher one is shown first. */
enum class NoticePriority : uint8_t { Low, Normal, High };

/**
 * What became of a message. The numbers share one byte with WidgetError
 * (MqttSession::refusal()), so they start at 64, far above its values.
 * None (0) means the message was taken: it is shown when its turn comes.
 */
enum class NoticeError : uint8_t {
  None = 0,
  Text = 64,  // "notice": not 1 to 96 bytes of text
  Sec,        // "sec": not whole seconds from 3 to 60
  Id,         // "id": not up to 16 bytes of text
  Priority,   // "priority": not "low", "normal" or "high"
  Ttl,        // "ttl": not whole seconds from 10 to 3600
  Repeat,     // the same message within five minutes
  Full,       // too many messages wait already
  NoMemory    // no memory for the text just now
};
static_assert(uint8_t(WidgetError::Tone) < uint8_t(NoticeError::Text),
              "notice and widget reasons must not share a number");

/** A message as it was read. */
struct Notice {
  char text[kNoticeTextBytes + 1];
  char id[17];   // "" when the sender gave none
  uint8_t sec;
  NoticePriority priority;
  uint16_t ttl;   // seconds it may wait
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

/** Read "priority"; left out: Normal. False for a name that is not known. */
inline bool readNoticePriority(JsonVariantConst v, NoticePriority& out) {
  out = NoticePriority::Normal;
  if (v.isNull()) return true;
  const char* name = v.as<const char*>();   // nullptr when it is not a text
  if (!name) return false;
  if (USP_TEXT_IS(name, "low")) out = NoticePriority::Low;
  else if (USP_TEXT_IS(name, "high")) out = NoticePriority::High;
  else return USP_TEXT_IS(name, "normal");
  return true;
}

/** Read the object `root` (isNotice() is true) into `out`. */
inline NoticeError readNotice(JsonObjectConst root, Notice& out) {
  if (!readWidgetText(out.text, root[USP_KEY("notice")], false)) return NoticeError::Text;
  if (!readWidgetWhole(root[USP_KEY("sec")], out.sec, kNoticeSecMin, kNoticeSecMax,
                       kNoticeSecDefault))
    return NoticeError::Sec;
  if (!readWidgetText(out.id, root[USP_KEY("id")], true)) return NoticeError::Id;
  if (!readNoticePriority(root[USP_KEY("priority")], out.priority)) return NoticeError::Priority;
  if (!readWidgetWhole(root[USP_KEY("ttl")], out.ttl, kNoticeTtlMin, kNoticeTtlMax,
                       kNoticeTtlDefault))
    return NoticeError::Ttl;
  return NoticeError::None;
}

/** The fields of a message sent as a web form; nullptr: left out. */
struct NoticeForm {
  const char* text;
  const char* id;
  const char* priority;
  const char* ttl;
  uint8_t sec;
};

/** Read a text of one to four digits; false for anything else ("60x"). */
inline bool readNoticeDigits(const char* text, uint16_t& out) {
  out = 0;
  const char* c = text;
  for (; *c >= '0' && *c <= '9' && c - text < 4; ++c) out = uint16_t(out * 10 + (*c - '0'));
  return c != text && !*c;
}

/** Read a web form into `out` by the same rules as a JSON message. */
inline NoticeError readNoticeForm(const NoticeForm& form, Notice& out) {
  JsonDocument doc;
  uint16_t ttl = 0;
  doc[USP_KEY("notice")] = form.text;
  doc[USP_KEY("sec")] = form.sec;
  if (form.id) doc[USP_KEY("id")] = form.id;
  if (form.priority) doc[USP_KEY("priority")] = form.priority;
  if (form.ttl) {
    if (!readNoticeDigits(form.ttl, ttl)) return NoticeError::Ttl;
    doc[USP_KEY("ttl")] = ttl;
  }
  if (doc.overflowed()) return NoticeError::NoMemory;
  return readNotice(doc.as<JsonObjectConst>(), out);
}

/**
 * A short number for "the same message": FNV-1a of the "id", or of the
 * text when there is no "id". The first byte says which of the two it is,
 * so the id "door" and the text "door" are not the same message. Two
 * different messages get the same number only by a rare chance; then they
 * are taken for the same one.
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

}  // namespace uspmini
