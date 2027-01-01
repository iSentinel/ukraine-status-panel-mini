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
// Optional fields choose how the screen looks (issue 108, phase 2):
//   "layout"  "rows" (the usual list), "single" (the first value large) or
//             "status" (the first value large with the "status" text
//             under it) or "battery" (a UPS or a power station: the first
//             value is the charge in percent, drawn as a battery, the
//             others are rows under it) or "cards" (two to four values,
//             each large on a card of its own; a percentage gets a bar).
//             Any other name is shown as "rows", so a text made for a
//             newer panel still shows something sensible.
//   "status"  the text under the value of the "status" and "battery"
//             layouts (32 bytes).
//   "keep"    seconds the values stay on the screen after `ttl`, grey and
//             marked as old (0 when left out: they go at once).
//   "sec"     seconds this screen is shown in each turn of the rotation
//             (left out: as long as the other screens).
//   per item: "d" digits after the point (0 to 2), "lo" and "hi" (a number
//             outside them is shown in yellow), "st" ("ok", "warn" or
//             "bad": green, yellow or red; wins over "lo" and "hi").
//
// The text comes over the local /api/widgets (WebPortal.cpp) and over one
// MQTT topic (MiniMqtt.cpp); both give it to the same WidgetStore::put().
// Everything here is plain C++ without the chip, so it is tested on a
// computer (tests/test_widget.cpp).
#pragma once
#include <ArduinoJson.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <memory>
#include <new>
#include "MiniDecimal.h"     // formatDecimal()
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
constexpr uint16_t kWidgetKeepMax = 3600;    // "keep": old values shown at most one hour
constexpr uint16_t kWidgetSecMin = 5;        // "sec": the same limits as the
constexpr uint16_t kWidgetSecMax = 300;      // rotation time of the panel
constexpr long kWidgetDigitsMax = 2;         // "d": digits after the point
// How long no values are taken after their memory was given to the alert
// checks (WidgetStore::yieldToAlerts).
constexpr uint32_t kWidgetYieldMs = 300000;  // five minutes

/** How the screen shows the values ("layout"). */
enum class WidgetLayout : uint8_t {
  Rows,    // "rows": one row per value, up to four (also any unknown name)
  Single,  // "single": the first value large in the middle
  Status,  // "status": as Single, with the "status" text under the value
  Battery, // "battery": the first value as a battery, the others as rows
  Cards    // "cards": two to four values, each large on its own card
};

/** The colour of one value: from "st", or Warn outside "lo".."hi". */
enum class WidgetTone : uint8_t { Plain, Ok, Warn, Bad };

/** One value: its name, the value as it is shown, its unit and colour. */
struct WidgetItem {
  char name[25];    // up to 24 bytes of UTF-8 ("Battery", "Батарея")
  char value[17];   // up to 16 bytes; empty = not known (null)
  char unit[13];    // up to 12 bytes, may be empty
  WidgetTone tone;  // Plain unless "st", "lo" or "hi" say otherwise
};

/** Everything the screen shows (about 300 bytes). */
struct WidgetSnapshot {
  char title[33];       // up to 32 bytes of UTF-8
  char status[33];      // "status": up to 32 bytes, empty when left out
  uint16_t ttl;         // seconds the values stay fresh
  uint16_t keep;        // seconds they stay on the screen after that, grey
  uint16_t sec;         // seconds on the screen per turn; 0 = the panel's time
  WidgetLayout layout;  // how the values are drawn
  uint8_t count;        // values in `items`, 1..kWidgetItems
  WidgetItem items[kWidgetItems];
};

/**
 * Why a text was refused; None when it was taken. The answer of
 * /api/widgets names the reason (WebPortal.cpp, docs/LOCAL_API.md).
 * New reasons go at the end: MQTT keeps the number (MiniMqtt.cpp).
 */
enum class WidgetError : uint8_t {
  None, TooLarge, NotJson, Schema, Title, Ttl, Items, Name, Value, Unit, NoMemory,
  Paused,  // the memory is left to the alert checks for a while
  Keep, Sec, Status, Digits, Limits, Tone
};

/**
 * True when `text` has a digit 1 to 9. Written as a loop: a text constant
 * such as "123456789" would take RAM on the ESP8266.
 */
inline bool hasNonZeroDigit(const char* text) {
  for (; *text; ++text)
    if (*text >= '1' && *text <= '9') return true;
  return false;
}

/**
 * Write the number `v` as it is shown.
 *
 * @param digits digits after the point: 0 to 2 exactly ("d" of the item),
 *               or -1 for at most two without trailing zeros ("92", "3.5",
 *               "-0.25").
 * @return false for a value that is not a finite number below one billion
 *         (it would not fit on the screen).
 */
inline bool formatWidgetNumber(double v, char* out, size_t size, int digits = -1) {
  if (!isfinite(v) || fabs(v) >= 1e9) return false;
  const int n = formatDecimal(out, size, v, digits < 0 ? 2 : digits);
  if (n <= 0 || size_t(n) >= size) return false;
  if (digits < 0) {
    char* end = out + n - 1;              // last digit
    while (*end == '0') *end-- = 0;       // "3.50" -> "3.5", "92.00" -> "92."
    if (*end == '.') *end = 0;            // "92." -> "92"
  }
  // -0.001 is shown as 0 (and as 0.0 with one digit): no minus before a zero.
  if (out[0] == '-' && !hasNonZeroDigit(out)) memmove(out, out + 1, strlen(out));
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
inline bool readWidgetValue(JsonVariantConst v, WidgetItem& item, int digits) {
  if (v.isUnbound()) return false;                    // no "v" at all
  if (v.isNull()) { item.value[0] = 0; return true; }  // null: not known
  if (v.is<bool>()) return false;   // true/false: send a text instead
  if (v.is<double>())
    return formatWidgetNumber(v.as<double>(), item.value, sizeof(item.value), digits);
  return readWidgetText(item.value, v, false);
}

/**
 * Read a whole number from `min` to `max` into `out`; a field that is left
 * out gives `absent`. Refuses 12.5 and "60" as well.
 */
template <typename T>
bool readWidgetWhole(JsonVariantConst v, T& out, long min, long max, T absent) {
  if (v.isNull()) { out = absent; return true; }
  if (!v.is<long>()) return false;
  const long whole = v.as<long>();
  if (whole < min || whole > max) return false;
  out = T(whole);
  return true;
}

/**
 * Read "lo" and "hi" of one item: either may be left out, both must be
 * numbers, and "lo" may not be above "hi". A number value below "lo" or
 * above "hi" gets the tone Warn (yellow on the screen).
 */
inline bool readWidgetLimits(JsonVariantConst item, WidgetTone& tone) {
  const JsonVariantConst lo = item[USP_KEY("lo")], hi = item[USP_KEY("hi")];
  if (!lo.isNull() && (lo.is<bool>() || !lo.is<double>())) return false;
  if (!hi.isNull() && (hi.is<bool>() || !hi.is<double>())) return false;
  if (!lo.isNull() && !hi.isNull() && lo.as<double>() > hi.as<double>()) return false;
  const JsonVariantConst v = item[USP_KEY("v")];
  if (v.is<bool>() || !v.is<double>()) return true;   // a text or null: no colour
  const double value = v.as<double>();
  if ((!lo.isNull() && value < lo.as<double>()) || (!hi.isNull() && value > hi.as<double>()))
    tone = WidgetTone::Warn;
  return true;
}

/** Read "st" of one item: "ok", "warn" or "bad". Left out keeps `tone`. */
inline bool readWidgetTone(JsonVariantConst v, WidgetTone& tone) {
  if (v.isNull()) return true;
  const char* name = v.as<const char*>();   // nullptr when it is not a text
  if (!name) return false;
  if (USP_TEXT_IS(name, "ok")) tone = WidgetTone::Ok;
  else if (USP_TEXT_IS(name, "warn")) tone = WidgetTone::Warn;
  else if (USP_TEXT_IS(name, "bad")) tone = WidgetTone::Bad;
  else return false;
  return true;
}

/** Read one item of "items" into `item`. */
inline WidgetError readWidgetItem(JsonVariantConst v, WidgetItem& item) {
  if (!v.is<JsonObjectConst>()) return WidgetError::Items;
  if (!readWidgetText(item.name, v[USP_KEY("name")], false)) return WidgetError::Name;
  int digits = -1;   // left out: at most two, without trailing zeros
  if (!readWidgetWhole(v[USP_KEY("d")], digits, 0, kWidgetDigitsMax, -1))
    return WidgetError::Digits;
  if (!readWidgetValue(v[USP_KEY("v")], item, digits)) return WidgetError::Value;
  if (!readWidgetText(item.unit, v[USP_KEY("u")], true)) return WidgetError::Unit;
  item.tone = WidgetTone::Plain;
  if (!readWidgetLimits(v, item.tone)) return WidgetError::Limits;
  if (!readWidgetTone(v[USP_KEY("st")], item.tone)) return WidgetError::Tone;
  return WidgetError::None;
}

/** Read "layout": a name that is not known, or none, means Rows. */
inline WidgetLayout readWidgetLayout(JsonVariantConst v) {
  const char* name = v.as<const char*>();   // nullptr when it is not a text
  if (!name) return WidgetLayout::Rows;
  if (USP_TEXT_IS(name, "single")) return WidgetLayout::Single;
  if (USP_TEXT_IS(name, "status")) return WidgetLayout::Status;
  if (USP_TEXT_IS(name, "battery")) return WidgetLayout::Battery;
  if (USP_TEXT_IS(name, "cards")) return WidgetLayout::Cards;
  return WidgetLayout::Rows;
}

// batteryCharge(): the charge is not known (null), or it is no charge at all.
constexpr int kChargeUnknown = -1;
constexpr int kNotACharge = -2;

/**
 * The charge that the "battery" layout draws: whole percent, 0 to 100,
 * rounded down.
 *
 * @return kChargeUnknown for a value of null, kNotACharge for a text, for a
 *         number outside 0 to 100 and for a unit other than "%".
 */
inline int batteryCharge(const WidgetItem& item) {
  if (item.unit[0] && !USP_TEXT_IS(item.unit, "%")) return kNotACharge;
  if (!item.value[0]) return kChargeUnknown;
  int whole = 0;
  const char* c = item.value;
  if (*c < '0' || *c > '9') return kNotACharge;
  for (; *c >= '0' && *c <= '9'; ++c) {
    whole = whole * 10 + (*c - '0');
    if (whole > 100) return kNotACharge;
  }
  if (*c == '.') {
    if (whole == 100 && hasNonZeroDigit(c)) return kNotACharge;  // "100.5"
    for (++c; *c >= '0' && *c <= '9'; ++c) {}
  }
  return *c ? kNotACharge : whole;
}

/**
 * True for a value of the "cards" layout that gets a bar: a percentage
 * from 0 to 100, or one that is not known now (its bar is empty). Unlike a
 * charge it must have the unit "%": a plain 9 can be a count.
 */
inline bool widgetHasBar(const WidgetItem& item) {
  return item.unit[0] && batteryCharge(item) != kNotACharge;
}

/** Read the fields of the whole screen: everything except "items". */
inline WidgetError readWidgetScreen(JsonObjectConst root, WidgetSnapshot& out) {
  if (!root[USP_KEY("schema")].isNull() && root[USP_KEY("schema")] != 1) return WidgetError::Schema;
  if (!readWidgetText(out.title, root[USP_KEY("title")], false)) return WidgetError::Title;
  if (!readWidgetText(out.status, root[USP_KEY("status")], true)) return WidgetError::Status;
  if (!readWidgetWhole(root[USP_KEY("ttl")], out.ttl, kWidgetTtlMin, kWidgetTtlMax,
                       kWidgetTtlDefault))
    return WidgetError::Ttl;
  if (!readWidgetWhole(root[USP_KEY("keep")], out.keep, 0, kWidgetKeepMax, uint16_t(0)))
    return WidgetError::Keep;
  if (!readWidgetWhole(root[USP_KEY("sec")], out.sec, kWidgetSecMin, kWidgetSecMax, uint16_t(0)))
    return WidgetError::Sec;
  out.layout = readWidgetLayout(root[USP_KEY("layout")]);
  return WidgetError::None;
}

/**
 * Read the JSON text `json` (`len` bytes) into `doc`: the first step of
 * parseWidget(), also used by the MQTT code, which then decides whether
 * the text is values or a short message (MiniNotice.h) without reading it
 * twice.
 *
 * @return None when `doc` holds a JSON object. NoMemory (and not NotJson)
 *         when the work memory ran out for a good text: the sender may try
 *         again, its text is not at fault.
 */
inline WidgetError readWidgetJson(JsonDocument& doc, const char* json, size_t len) {
  if (len > kWidgetMaxBytes) return WidgetError::TooLarge;
  const DeserializationError failure =
      deserializeJson(doc, json, len, DeserializationOption::NestingLimit(3));
  if (failure == DeserializationError::NoMemory) return WidgetError::NoMemory;
  if (failure || !doc.is<JsonObjectConst>()) return WidgetError::NotJson;
  return WidgetError::None;
}

/**
 * Read the JSON object `root` into `out`. Unknown fields are left alone.
 * On failure `out` may be half written: read into a spare snapshot and
 * keep the old one until this returns None (WidgetStore).
 */
inline WidgetError readWidget(JsonObjectConst root, WidgetSnapshot& out) {
  const WidgetError screen = readWidgetScreen(root, out);
  if (screen != WidgetError::None) return screen;
  const JsonArrayConst items = root[USP_KEY("items")];
  if (items.isNull() || !items.size() || items.size() > size_t(kWidgetItems))
    return WidgetError::Items;
  out.count = 0;
  for (JsonVariantConst item : items) {
    const WidgetError error = readWidgetItem(item, out.items[out.count]);
    if (error != WidgetError::None) return error;
    ++out.count;
  }
  // A battery needs a charge: without one the values are shown as rows.
  if (out.layout == WidgetLayout::Battery && batteryCharge(out.items[0]) == kNotACharge)
    out.layout = WidgetLayout::Rows;
  // One value needs no cards: it is shown large in the middle.
  if (out.layout == WidgetLayout::Cards && out.count == 1) out.layout = WidgetLayout::Single;
  return WidgetError::None;
}

/** Read the JSON text `json` (`len` bytes) into `out`, using `doc`. */
inline WidgetError parseWidget(JsonDocument& doc, const char* json, size_t len,
                               WidgetSnapshot& out) {
  const WidgetError error = readWidgetJson(doc, json, len);
  return error != WidgetError::None ? error : readWidget(doc.as<JsonObjectConst>(), out);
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
  /** The same, reading the text with the work memory `doc` (readWidgetJson). */
  WidgetError put(JsonDocument& doc, const char* json, size_t len, uint32_t now) {
    if (len > kWidgetMaxBytes) return WidgetError::TooLarge;
    if (paused(now)) return WidgetError::Paused;
    const WidgetError error = readWidgetJson(doc, json, len);
    return error != WidgetError::None ? error : put(doc.as<JsonObjectConst>(), now);
  }
  /** The same for a text already read into the JSON object `root`. */
  WidgetError put(JsonObjectConst root, uint32_t now) {
    if (paused(now)) return WidgetError::Paused;
    std::unique_ptr<WidgetSnapshot> next(new (std::nothrow) WidgetSnapshot());
    if (!next) return WidgetError::NoMemory;
    const WidgetError error = readWidget(root, *next);
    if (error != WidgetError::None) return error;
    snapshot_ = std::move(next);
    at_ = now;
    ++revision_;
    return WidgetError::None;
  }

  /**
   * The values while the screen may show them: fresh, or old but still
   * within "keep" seconds after `ttl`. Otherwise nullptr. Values past that
   * are dropped here, and their memory freed, the first time this sees
   * them: millis() starts again from 0 after about 49.7 days, and values
   * kept that long would look new again. The panel asks this on every
   * screen update, so old values never wait that long.
   */
  const WidgetSnapshot* shown(uint32_t now) {
    if (snapshot_ && now - at_ >= shownMs()) snapshot_.reset();
    return snapshot_.get();
  }
  /** The values while they are fresh (younger than `ttl`), otherwise nullptr. */
  const WidgetSnapshot* fresh(uint32_t now) { return stale(now) ? nullptr : shown(now); }
  /** True while the values are shown but older than `ttl` (grey, marked old). */
  bool stale(uint32_t now) {
    return shown(now) && now - at_ >= uint32_t(snapshot_->ttl) * 1000u;
  }
  /**
   * Changes whenever the screen must be drawn again: new values, the
   * values becoming old, and every minute while they are old (the screen
   * shows how many minutes).
   */
  uint32_t drawKey(uint32_t now) {
    if (!stale(now)) return revision_ << 8;
    const uint32_t minutes = ageSec(now) / 60u;
    return (revision_ << 8) | (1u + (minutes < 254u ? minutes : 254u));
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
  /** How long after they came the values may be shown: `ttl` plus "keep". */
  uint32_t shownMs() const {
    return (uint32_t(snapshot_->ttl) + snapshot_->keep) * 1000u;
  }
  std::unique_ptr<WidgetSnapshot> snapshot_;
  uint32_t at_ = 0;
  uint32_t revision_ = 0;
  uint32_t yieldedAt_ = 0;   // time of the last yieldToAlerts()
  bool yielded_ = false;     // yieldToAlerts() was called and its pause is not over
};

}  // namespace uspmini
