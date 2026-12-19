// MiniWidget.h — values from a home server, shown on the panel.
//
// A home server (Home Assistant, Node-RED, a script) sends a short JSON
// text with a title and up to four values, for example:
//
//     {"title":"UPS","ttl":120,"items":[
//       {"name":"Battery","v":92,"u":"%"},
//       {"name":"Runtime","v":102,"u":"min"},
//       {"name":"Load","v":null,"u":"%"}]}
//
// The panel shows them on the screen "Home server" while they are fresh:
// for `ttl` seconds after they came. After that the screen leaves the
// rotation and the values are dropped, so old numbers are never shown as
// if they were current. A value of null means "not known" and is shown as
// a dash, never as zero; every item must have "v", null included.
//
// The text comes over the local /api/widgets (WebPortal.cpp); a later MQTT
// subscription gives its text to the same WidgetStore::put(). Everything
// here is plain C++ without the chip, so it is tested on a computer
// (tests/test_widget.cpp).
#pragma once
#include <ArduinoJson.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <memory>
#include <new>
#include "MiniFlashText.h"   // USP_SNPRINTF(), USP_TEXT_IS(): texts stay in flash
#include "MiniJsonText.h"

// A build with -D USP_MINI_WIDGETS=0 has no "Home server" screen and no
// /api/widgets; the web page hides the screen. For boards whose flash slot
// has no room left for it.
#ifndef USP_MINI_WIDGETS
#define USP_MINI_WIDGETS 1
#endif

namespace uspmini {

// Limits. The text is refused before it is read when it is longer than
// kWidgetMaxBytes, so a large request cannot use up the memory.
constexpr size_t kWidgetMaxBytes = 512;
constexpr int kWidgetItems = 4;              // values on the screen
constexpr uint16_t kWidgetTtlMin = 10;       // seconds
constexpr uint16_t kWidgetTtlMax = 3600;     // one hour
constexpr uint16_t kWidgetTtlDefault = 300;  // when "ttl" is left out
// How long no values are taken after their memory was given to the alert
// checks (WidgetStore::yieldToAlerts).
constexpr uint32_t kWidgetYieldMs = 300000;  // five minutes

/** One value: its name, the value as it is shown, and its unit. */
struct WidgetItem {
  char name[25];   // up to 24 bytes of UTF-8 ("Battery", "Батарея")
  char value[17];  // up to 16 bytes; empty = not known (null)
  char unit[13];   // up to 12 bytes, may be empty
};

/** Everything the screen shows (about 260 bytes). */
struct WidgetSnapshot {
  char title[33];  // up to 32 bytes of UTF-8
  uint16_t ttl;    // seconds the values stay fresh
  uint8_t count;   // values in `items`, 1..kWidgetItems
  WidgetItem items[kWidgetItems];
};

/**
 * Why a text was refused; None when it was taken. The answer of
 * /api/widgets names the reason (WebPortal.cpp, docs/LOCAL_API.md).
 */
enum class WidgetError : uint8_t {
  None, TooLarge, NotJson, Schema, Title, Ttl, Items, Name, Value, Unit, NoMemory,
  Paused   // the memory is left to the alert checks for a while
};

/**
 * Write the number `v` as it is shown: at most two digits after the point,
 * without trailing zeros ("92", "3.5", "-0.25").
 *
 * @return false for a value that is not a finite number below one billion
 *         (it would not fit on the screen).
 */
inline bool formatWidgetNumber(double v, char* out, size_t size) {
  if (!isfinite(v) || fabs(v) >= 1e9) return false;
  const int n = USP_SNPRINTF(out, size, "%.2f", v);
  if (n <= 0 || size_t(n) >= size) return false;
  char* end = out + n - 1;              // last digit
  while (*end == '0') *end-- = 0;       // "3.50" -> "3.5", "92.00" -> "92."
  if (*end == '.') *end = 0;            // "92." -> "92"
  if (USP_TEXT_IS(out, "-0")) {  // -0.001 is shown as 0
    out[0] = '0';
    out[1] = 0;
  }
  return true;
}

/**
 * Copy the text `v` into `out` when it is valid UTF-8 without control
 * characters and fits. An absent value is taken as empty text when
 * `optional` is true.
 */
template <size_t N>
bool readWidgetText(char (&out)[N], JsonVariantConst v, bool optional) {
  if (v.isNull() && optional) { out[0] = 0; return true; }
  if (!v.is<const char*>()) return false;
  if (!fitsChecked(out, v, validUtf8Text)) return false;
  copyText(out, v);
  return optional || out[0];
}

/**
 * Read the value "v" of one item: a number, a text or null. A missing "v"
 * is refused, so a typing mistake in the name ("value") is not taken for
 * "not known".
 */
inline bool readWidgetValue(JsonVariantConst v, WidgetItem& item) {
  if (v.isUnbound()) return false;                    // no "v" at all
  if (v.isNull()) { item.value[0] = 0; return true; }  // null: not known
  if (v.is<bool>()) return false;   // true/false: send a text instead
  if (v.is<double>()) return formatWidgetNumber(v.as<double>(), item.value, sizeof(item.value));
  return readWidgetText(item.value, v, false);
}

/** Read one item of "items" into `item`. */
inline WidgetError readWidgetItem(JsonVariantConst v, WidgetItem& item) {
  if (!v.is<JsonObjectConst>()) return WidgetError::Items;
  if (!readWidgetText(item.name, v[USP_KEY("name")], false)) return WidgetError::Name;
  if (!readWidgetValue(v[USP_KEY("v")], item)) return WidgetError::Value;
  if (!readWidgetText(item.unit, v[USP_KEY("u")], true)) return WidgetError::Unit;
  return WidgetError::None;
}

/** Read "ttl": left out means kWidgetTtlDefault. */
inline bool readWidgetTtl(JsonVariantConst v, uint16_t& ttl) {
  if (v.isNull()) { ttl = kWidgetTtlDefault; return true; }
  if (!v.is<long>()) return false;   // also refuses 12.5 and "60"
  const long sec = v.as<long>();
  if (sec < kWidgetTtlMin || sec > kWidgetTtlMax) return false;
  ttl = uint16_t(sec);
  return true;
}

/**
 * Read the JSON text `json` (`len` bytes) into `out`. Unknown fields are
 * left alone. On failure `out` may be half written: read into a spare
 * snapshot and keep the old one until this returns None (WidgetStore).
 *
 * @param doc the work memory for reading the text. When it has no memory
 *            left for a good text, the answer is NoMemory and not NotJson:
 *            the sender may try again, its text is not at fault.
 */
inline WidgetError parseWidget(JsonDocument& doc, const char* json, size_t len,
                               WidgetSnapshot& out) {
  if (len > kWidgetMaxBytes) return WidgetError::TooLarge;
  const DeserializationError failure =
      deserializeJson(doc, json, len, DeserializationOption::NestingLimit(3));
  if (failure == DeserializationError::NoMemory) return WidgetError::NoMemory;
  if (failure || !doc.is<JsonObjectConst>()) return WidgetError::NotJson;
  const JsonObjectConst root = doc.as<JsonObjectConst>();
  if (!root[USP_KEY("schema")].isNull() && root[USP_KEY("schema")] != 1) return WidgetError::Schema;
  if (!readWidgetText(out.title, root[USP_KEY("title")], false)) return WidgetError::Title;
  if (!readWidgetTtl(root[USP_KEY("ttl")], out.ttl)) return WidgetError::Ttl;
  const JsonArrayConst items = root[USP_KEY("items")];
  if (items.isNull() || !items.size() || items.size() > size_t(kWidgetItems))
    return WidgetError::Items;
  out.count = 0;
  for (JsonVariantConst item : items) {
    const WidgetError error = readWidgetItem(item, out.items[out.count]);
    if (error != WidgetError::None) return error;
    ++out.count;
  }
  return WidgetError::None;
}

/** The same with its own work memory, freed when this returns. */
inline WidgetError parseWidget(const char* json, size_t len, WidgetSnapshot& out) {
  JsonDocument doc;
  return parseWidget(doc, json, len, out);
}

/**
 * The values on the panel, from any source. The memory for them is taken
 * only when the first values come, so a panel that never gets any keeps
 * all of its memory.
 */
class WidgetStore {
 public:
  /**
   * Take a new text. The values on the screen change only when the whole
   * text is valid; a bad text leaves the old values and their age alone.
   *
   * @param now millis() when the text came.
   */
  WidgetError put(const char* json, size_t len, uint32_t now) {
    JsonDocument doc;
    return put(doc, json, len, now);
  }
  /** The same, reading the text with the work memory `doc` (parseWidget). */
  WidgetError put(JsonDocument& doc, const char* json, size_t len, uint32_t now) {
    if (len > kWidgetMaxBytes) return WidgetError::TooLarge;
    if (paused(now)) return WidgetError::Paused;
    std::unique_ptr<WidgetSnapshot> next(new (std::nothrow) WidgetSnapshot());
    if (!next) return WidgetError::NoMemory;
    const WidgetError error = parseWidget(doc, json, len, *next);
    if (error != WidgetError::None) return error;
    snapshot_ = std::move(next);
    at_ = now;
    ++revision_;
    return WidgetError::None;
  }

  /**
   * The values while they are fresh, otherwise nullptr. Old values are
   * dropped here, and their memory freed, the first time this sees them
   * old: millis() starts again from 0 after about 49.7 days, and values
   * kept that long would look new again. The panel asks this on every
   * screen update, so old values never wait that long.
   */
  const WidgetSnapshot* fresh(uint32_t now) {
    if (snapshot_ && now - at_ >= uint32_t(snapshot_->ttl) * 1000u) snapshot_.reset();
    return snapshot_.get();
  }
  /**
   * Alerts come first: call this when an alert check could not be sent for
   * lack of memory. The values are dropped at once, their memory is freed
   * and the screen leaves the rotation. New values are refused (Paused)
   * until kWidgetYieldMs have passed since the last call.
   */
  void yieldToAlerts(uint32_t now) {
    snapshot_.reset();
    yieldedAt_ = now;
    yielded_ = true;
  }
  /**
   * The screen was switched off: drop the values and free their memory.
   * Switching it on again shows nothing until new values come. A pause
   * started by yieldToAlerts() goes on.
   */
  void clear() { snapshot_.reset(); }
  /** True while new values are refused after yieldToAlerts(). */
  bool paused(uint32_t now) {
    if (yielded_ && now - yieldedAt_ >= kWidgetYieldMs) yielded_ = false;
    return yielded_;
  }
  /** Seconds since the values came; only meaningful while they are fresh. */
  uint32_t ageSec(uint32_t now) const { return (now - at_) / 1000u; }
  /** Grows with every new text: the screen draws its rows again. */
  uint32_t revision() const { return revision_; }

 private:
  std::unique_ptr<WidgetSnapshot> snapshot_;
  uint32_t at_ = 0;
  uint32_t revision_ = 0;
  uint32_t yieldedAt_ = 0;   // time of the last yieldToAlerts()
  bool yielded_ = false;     // yieldToAlerts() was called and its pause is not over
};

}  // namespace uspmini
