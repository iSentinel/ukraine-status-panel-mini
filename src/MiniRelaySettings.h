// MiniRelaySettings.h — the saved settings of the alert relay
// (MiniAlertRelay.h) and their JSON form.
//
// JSON: "alertRelay", {"enabled", "host", "port", "key"}. Like the other
// secrets, the key reaches the settings file and the full settings copy,
// never the web page or the usual export (those only say "keySet"). Uses
// only ArduinoJson, so the rules are checked on a computer
// (tests/test_alert_relay.cpp).
#pragma once
#include <ArduinoJson.h>
#include <memory>
#include <new>
#include "MiniAlertRelay.h"
#include "MiniFlashText.h"   // USP_KEY(): JSON keys kept in flash
#include "MiniJsonText.h"
#include "MiniShelly.h"      // validShellyHost(): a plain IPv4 address

struct RelaySettings {
  bool enabled = false;
  uint16_t port = uspmini::kRelayPort;
  char host[16] = {};                       // IPv4 address of the relay
  char key[uspmini::kRelayKeyLen + 1] = {};   // "" = none yet
  // Changes with every accepted change, so the connection is opened again
  // with the new values. Not saved.
  uint16_t revision = 0;

  /**
   * Writes the settings; the key only with `includeSecrets`. The casts make
   * ArduinoJson copy the texts: it only keeps the address of an array.
   */
  void toJson(JsonObject o, bool includeSecrets) const {
    o[USP_KEY("enabled")] = enabled;
    o[USP_KEY("host")] = static_cast<const char*>(host);
    o[USP_KEY("port")] = port;
    o[USP_KEY("keySet")] = key[0] != 0;
    if (includeSecrets) o[USP_KEY("key")] = static_cast<const char*>(key);
  }

  /**
   * Takes an "alertRelay" value. It is checked as a whole: one wrong value
   * and nothing of it is taken (false). A key left out keeps the stored
   * value; an empty "key" does too, as the page never receives the key.
   * "removeKey": true deletes it and switches the relay off, as it
   * cannot work without one; a new key in the same value counts more.
   */
  bool apply(JsonVariantConst v) {
    if (v.isUnbound()) return true;
    if (!v.is<JsonObjectConst>()) return false;
    RelaySettings next = *this;
    const JsonVariantConst on = v[USP_KEY("enabled")], address = v[USP_KEY("host")];
    const JsonVariantConst number = v[USP_KEY("port")], secret = v[USP_KEY("key")];
    const JsonVariantConst remove = v[USP_KEY("removeKey")];
    if (!on.isUnbound()) {
      if (!on.is<bool>()) return false;
      next.enabled = on.as<bool>();
    }
    if (!number.isUnbound()) {
      if (!number.is<uint16_t>() || !number.as<uint16_t>()) return false;
      next.port = number.as<uint16_t>();
    }
    if (!address.isUnbound()) {
      if (!uspmini::fitsChecked(host, address, validHost)) return false;
      uspmini::copyText(next.host, address);
    }
    if (!remove.isUnbound()) {
      if (!remove.is<bool>()) return false;
      if (remove.as<bool>() && !secret.as<JsonString>().size()) {
        next.key[0] = 0;
        next.enabled = false;
      }
    }
    if (!secret.isUnbound()) {
      if (!uspmini::fitsChecked(key, secret, validKey)) return false;
      if (secret.as<JsonString>().size()) uspmini::copyText(next.key, secret);
    }
    if (!same(next)) ++next.revision;
    *this = next;
    return true;
  }

 private:
  static bool validHost(const char* s, size_t size) {
    return strlen(s) == size && (!size || uspmini::validShellyHost(s));
  }
  static bool validKey(const char* s, size_t size) {
    return strlen(s) == size && (!size || uspmini::relayValidKey(s));
  }
  bool same(const RelaySettings& b) const {
    return enabled == b.enabled && port == b.port && !strcmp(host, b.host) && !strcmp(key, b.key);
  }
};

/**
 * Keeps RelaySettings in memory only once they were set up: a panel without
 * a relay spends one pointer on them.
 */
class RelaySettingsBox {
 public:
  RelaySettingsBox() = default;
  /** A full copy; empty when there is no memory for it (see copiedTo()). */
  RelaySettingsBox(const RelaySettingsBox& other)
      : kept_(other.kept_ ? new (std::nothrow) RelaySettings(*other.kept_) : nullptr) {}
  RelaySettingsBox(RelaySettingsBox&&) = default;
  RelaySettingsBox& operator=(RelaySettingsBox&&) = default;

  /** False when the copy `other` could not get its memory. */
  bool copiedTo(const RelaySettingsBox& other) const { return !kept_ == !other.kept_; }
  /** The settings, or nullptr when none were ever entered. */
  const RelaySettings* get() const { return kept_.get(); }
  bool enabled() const { return kept_ && kept_->enabled; }
  void clear() { kept_.reset(); }
  void toJson(JsonObject o, bool includeSecrets) const { value().toJson(o, includeSecrets); }

  /**
   * True when apply() will take `v`: the values are right and there is
   * memory for them. Changes no setting.
   */
  bool check(JsonVariantConst v) {
    RelaySettings next = value();
    return next.apply(v) && room(next);
  }
  /** Takes an "alertRelay" value as RelaySettings::apply() does. */
  bool apply(JsonVariantConst v) {
    RelaySettings next = value();
    if (!next.apply(v) || !room(next)) return false;
    if (kept_) *kept_ = next;
    return true;
  }

 private:
  RelaySettings value() const { return kept_ ? *kept_ : RelaySettings(); }
  // Settings equal to those of a new panel (revision 0) need no memory.
  bool room(const RelaySettings& next) {
    if (!kept_ && next.revision) kept_.reset(new (std::nothrow) RelaySettings);
    return kept_ || !next.revision;
  }
  std::unique_ptr<RelaySettings> kept_;
};
