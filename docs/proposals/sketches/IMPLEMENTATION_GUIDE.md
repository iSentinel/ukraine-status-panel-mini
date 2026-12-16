# Implementation examples — personal dashboard, rates, MQTT

> **Status: idea, not planned.** Untested sketches kept for reference. They are not built or checked by CI and may not match the current firmware. See the [proposals index](../README.md).

These are reference examples for the specifications in [personal dashboard](../PERSONAL_DASHBOARD_PROPOSAL.md) and [MQTT/HA](../MQTT_HOME_ASSISTANT_PROPOSAL.md), against main fbf153a0. They are not a ready-to-flash patch. Names in proposed snippets are explicitly proposed unless they already exist on main. Rebase each small implementation PR, retain existing security and admission gates, and run the exact variant matrix. Do not copy all snippets into firmware at once.

## 1. Executable policy reference

[dashboard_policy.cpp](dashboard_policy.cpp) is a standalone C++17 program with 35 assertions: source-aware currency mask, legacy/new rotation permutation, weather consumer demand including shared Kyiv cache, and timestamp/TTL/replay behavior for MQTT. No Arduino libraries required.

```sh
g++ -std=c++17 -Wall -Wextra -Werror -pedantic \
    docs/proposals/sketches/dashboard_policy.cpp -o /tmp/usp-dashboard-policy
/tmp/usp-dashboard-policy
```

Local reference compilation with GCC 14.2.0 and assertion execution: PASS. Firmware integration, PlatformIO, hardware and HA broker tests: NOT RUN. The Lease example deliberately rejects future timestamps (zero clock skew tolerance) and requires the caller to validate the entire packet, own the trusted-time lifecycle and call expire regularly. Clear the cache on topic/source change; invalidate on clock trust loss/adjustment. Keep high-water timestamps within the same source identity; an authorized source reset may need explicit reinitialization. It is not an MQTT transport/parser.

## 2. CUR-01 — smallest currency fix first

> **Historical.** CUR-01 is implemented in PR #38 with a different rule: the stored currency choice is kept as the user set it, even when the current source does not give a currency; such a currency is only greyed out and hidden on screen. The strict rule below (`selected == effective`, the selection must contain only supported currencies) is superseded. Follow #38, not this section.

In MiniCurrency.h add a compile-time capability function next to existing CurrencySource and mask constants. The standalone example uses its own Source enum; production uses the existing enum.

```cpp
constexpr uint8_t currencySupported(CurrencySource source, bool esp8266) {
  switch (source) {
    case CurrencySource::Privat: return 3; // card endpoint USD/EUR
    case CurrencySource::Mono: return esp8266 ? 0 : kCurrencyAll;
    case CurrencySource::Nbu: return kCurrencyAll;
  }
  return 0;
}
```

In MiniMode.cpp::drawCurrency, calculate an effective mask before the loop. Determine esp8266 at compile time using the existing architecture macro. Count valid effective rows first, then use the count for adaptive spacing. Example replacement for the row loop; preserve existing heading, clearing and age line. If no visible rows, draw a translated single no-data/unsupported state, not currency codes with blank rates. If a supported rate is missing, report partial data in footer; retain old rate age and source when valid. Do not treat a missing snapshot as unsupported.

```cpp
#if defined(ARDUINO_ARCH_ESP8266)
  constexpr bool esp8266 = true;
#else
  constexpr bool esp8266 = false;
#endif
  const auto source = CurrencySource(clock.miniCurrencySource);
  const uint8_t selected =
      clock.miniCurrencyList & currencySupported(source, esp8266);
  int top = kRateRowTop;
  unsigned shown = 0;
  for (int i = 0; i < kCurrencyCount; ++i) {
    if (!(selected & (1u << i)) || !rates) continue;
    const auto& row = rates->rows[i];
    if (row.kind == RateKind::None) continue;
    currencyRow(lang, i, row, top, fresh, bg);
    top += kRateRowStep;
    ++shown;
  }
  // TODO integration: translated no-data when shown==0;
  // partial data when shown < popcount(selected); adapt layout for one row.
```

Server validation: for normal saves, validate the merged candidate source/list/screen enable state (including partial updates), not just incoming fields in isolation. Reject unsupported selection when a rates page is enabled, preserving old backups via explicit compatibility handling. A legacy unsupported-only mask must not auto-select USD or disable other screens; let the panel show a configuration/no-data message. Existing settings validation needs source-aware policy without changing the stored bit IDs.

Web UI reference for existing curUSD/curEUR/curPLN and miniCurrencySource elements. Remember the loaded chip capability; don't enable unsupported Mono on Ultra. This helper updates disabled states without silently changing checkmarks; the user can change source or clear an unsupported selection. The save path computes effective selection and reports invalid enabled empty mask; persist only effective selection on an explicit currency settings save. If preserving unsupported old selections for later source switching, keep intent in browser session until deliberate save. Do not replace other settings while saving rates.

```js
const currencyItems = [['curUSD',1],['curEUR',2],['curPLN',4]];
function currencyMaskFor(source, chip) {
  return source === 0 ? 3 : source === 2 ? 7 :
    source === 1 && chip !== 'esp8266' ? 7 : 0;
}
function selectedRates(chip) {
  const source = Number(gv('miniCurrencySource'));
  const allowed = currencyMaskFor(source, chip);
  let wanted = 0;
  for (const [id, bit] of currencyItems) {
    const el = $(id);
    el.disabled = !(allowed & bit);
    if (el.checked) wanted += bit;
  }
  return {source, allowed, wanted, effective: wanted & allowed};
}
// Invoke after loadConfig and on source/checkbox change.
// Replace current list||1 fallback for enabled Currency page:
// if (gc('scrCurrency') && !state.effective) show validation error;
// use state.effective on deliberate save, never inject a USD selection.
// If page is disabled, keep last valid configured selection.
```

Do not add a second bank call in CUR-01. PLN on Ultra is available via NBU official rates, not Privat card rates. Later per-currency fallback is a separate explicit feature with row-level source, rate kind and age.

## 3. SCN-01/02/03 — one home cache and optional Kyiv current-only cache

Reuse the existing Home Weather snapshot (temperature, condition, forecast, sunrise/sunset). Keep the existing clock and full weather pages. Weather demand comes from enabled consumers rather than current rendered page; see tested weatherDemand in dashboard_policy.cpp.

Proposed optional compact runtime:
```cpp
struct KyivCurrent {
  uint32_t goodAt = 0;
  uint32_t attemptAt = 0;
  uint32_t retryMs = 0;
  int16_t tempDeciC = 0;
  uint8_t weatherCode = 0;
  bool seen = false;
  bool tried = false;
};
// Allocate/enable only when Kyiv page is enabled and home != Kyiv.
// Store error/revision alongside snapshot; actual size measured per board.
```
A new compact adapter can reuse verified fetchBody transport with bounded current-only parsing. Use existing weather codes and provider semantics, validated ranges, complete response before replacing snapshot. No second persistent TLS session unless measured. Do not call setWeatherLocation(Kyiv) while rendering; this resets the home cache. Proposed scheduler seam (pseudocode with existing and proposed calls distinguished):

```cpp
// Existing MiniMode::service -> setWeatherLocation for HOME only.
const auto demand = weatherDemand(screens, homeTempLayout,
                                  homeConfigured, sameKyivLocation);
miniClient.setWeatherEnabled(demand.home);
// PROPOSED miniClient.setKyivCurrentEnabled(demand.kyiv);

// Existing MiniClient::service first runs due native alert and home weather.
// In an appropriate optional slot, after checking actual measured time/heap:
if (kyivEnabled && kyivDue(now) && lowPriorityReady() &&
    fitsBeforeAlert(now, measuredKyivWorstMs)) {
  // Also honor weather/power windows and network gap as existing scheduler does.
  serviceKyivCurrent(); // proposed, sequential bounded HTTPS
  return;
}
```
The time budget is a measured value, not a guarantee from these names. The second request must pass the existing TLS admission, network gap and scheduling rules. Never delay native alert checks for Kyiv weather. If home=Kyiv, point the Kyiv renderer at the home snapshot and request no second cache. Invalid/stale/unavailable snapshot shows explicit age/unknown, not another location's temperature.

Rendering seam: extend existing drawTimeParts with a home-temp layout that redraws temperature only when home weather revision/freshness changes, date only on local date change, digits only as existing clock logic requires. Detailed home weather reuses drawWeather. Add Kyiv page with Kyiv time via existing clockNowIn after validating Europe/Kyiv POSIX rule; reuse native palette and frame only when monitored region is Kyiv city (no relabeling of other regions). Keep actual alert override active. Home abroad must not disable explicitly selected Kyiv alerts; separate preset apply/region choice from weather city auto-apply.

## 4. SCN-04 — four world clocks

Proposed settings model: four fixed-capacity entries with zone ID, validated POSIX rule, bounded short UTF-8 label. Existing clock2 fields remain compatible. Use actual Settings.h clock2 capacities as starting point, then measure RAM/Flash; avoid storing a large timezone database on ESP8266.

```cpp
struct WorldClockEntry {
  char tz[41] = {};
  char posix[49] = {};
  char label[37] = {};
};
struct WorldTile {
  char hhmm[6] = "--:--";
  bool valid = false;
};
// Reference adapter: uses existing clockNowIn(rule, tm&) from MiniMode.cpp.
// Verify it restores the primary timezone; do not call it concurrently.
WorldTile readWorldTile(const WorldClockEntry& entry, bool synced) {
  WorldTile tile;
  tm local{};
  if (!synced || !entry.posix[0] || !clockNowIn(entry.posix, local))
    return tile;
  if (local.tm_hour < 0 || local.tm_hour > 23 ||
      local.tm_min < 0 || local.tm_min > 59) return tile;
  tile.hhmm[0] = '0' + local.tm_hour / 10;
  tile.hhmm[1] = '0' + local.tm_hour % 10;
  tile.hhmm[2] = ':';
  tile.hhmm[3] = '0' + local.tm_min / 10;
  tile.hhmm[4] = '0' + local.tm_min % 10;
  tile.valid = true;
  return tile;
}
```

This is a rendering adapter sketch, not a new timezone engine. Capture one UTC instant per refresh if refactoring clockNowIn permits (avoid inconsistent minute boundary across tiles). Compute local date delta from real local calendar days, not tm_yday subtraction across year boundaries. On the world page update only changed tiles once per minute, use existing text layout and native alert footer; no additional NTP or weather request. Reuse existing browser timezone catalog and city search; select IANA zone/city, not country-only offset. Test Warsaw/New York differing DST transition weeks, non-hour offsets and local midnight. Unsynced time displays --:--.

## 5. SCN-05 — rotation and preset

MiniRotation.h has uint64_t packed order, existing page IDs 0,1,3,4,5,6,8,9 and transient alert 7. Proposed IDs 10/11 for Kyiv/World. Reserve further IDs in shared catalogue before MQTT pages. See tested migrateOrder and packOrder. Existing browser wire format is an array, not a 32-bit bitwise packed integer. Keep that format and validate 9-element legacy or 11-element new unique permutation in firmware; append IDs without turning on new bits during migration. Existing legacy order default decodes to {0,1,3,5,6,7,4,8,9}. For earlier legacy forms, preserve existing migration chain first.

```js
const PERSONAL_ORDER = [0,1,10,11,5,3,6,7,4,8,9];
const PERSONAL_MASK = [0,1,10,11,5].reduce((mask,id)=>mask + 2**id,0);
// Explicit preset action only. This is a patch preview, not a complete
// config document. Merge with the current revision on save.
const personalPatch = {
  clock: {miniScreens: PERSONAL_MASK, miniScreenOrder: PERSONAL_ORDER}
};
// Include proposed home-temp layout and four zones through validated new
// fields; configure Kyiv city alert choice only after explicit confirmation.
// Leave Wi-Fi/auth/Shelly/SvitloBot/operator/other source configs untouched.
```

Existing IDs and rates/crypto save mask must remain compatible. Update settings validators, status, pageByName, activeScreens, browser collect/apply/order and manual screen selection together. Test hidden/unsupported pages, old backups, enabled alert rotation, priority override, touch navigation and one-page fallback. Do not silently re-enable a disabled alert source or change global rotation in old settings.

## 6. MQTT: bounded snapshot lifetime and transport seam

Use the tested Lease logic from dashboard_policy.cpp **only after** complete packet/schema/size validation. One Lease per slot; high-water ts prevents repeated retained deliveries from extending freshness. Store fixed-capacity snapshot and lease together; validate candidate in temporary bounded storage, swap only on full success. Example integration seam:

```cpp
// Pseudocode: Snapshot, decodeBounded and slots are proposed adapters.
// Buffer capacity includes MQTT packet overhead; library must reject
// oversized frames before allocating unbounded memory.
bool onWidgetPacket(unsigned slot, const uint8_t* data, size_t size) {
  if (slot >= slotCount || size > payloadBudget) return false;
  Snapshot next{};
  if (!decodeBounded(data, size, next)) return false;
  auto lease = slots[slot].lease;
  if (!lease.accept(next.ts, next.ttl, trustedUtcNow(), millis(),
                    clockTrusted())) return false;
  slots[slot].snapshot = next;
  slots[slot].lease = lease;
  ++slots[slot].revision;
  return true;
}
// At every service round: expire each configured slot, invalidate on loss
// of clock trust, redraw stale state if it was previously fresh.
// Never publish or connect inside renderer or message callback.
```

Connection policy (pseudocode): one bounded transport step after native alerts; no while(!connected) loops. On Wi-Fi down or pressure disconnect/defer, schedule backoff, do not spin. Process at most a fixed packet count and time budget per loop. Coalesce display updates and outgoing telemetry; use retained availability and LWT. PubSubClient synchronous calls are not inherently deadline-safe, so verify underlying connect/read/write in lab before choosing it. Keep client credentials least privilege and no MQTT commands by default. HA YAML + ACL + Discovery examples already documented in MQTT proposal. This reference does not implement transport, full JSON validation or HA integration; test those separately.

## 7. Suggested implementation PR split

1. CUR-01: currency mask/API/UI/render regression tests, no new fetch.
2. SCN-01/02: existing home weather consumer union, clock layout; no second source.
3. SCN-04: world clock settings and tile rendering.
4. SCN-03: measured current-only Kyiv adapter; optional same-cache only fallback on Ultra until proven.
5. SCN-05: opt-in rotation preset and compatibility.
6. MQTT-01 onward: transport feasibility, then bounded payload/display, then telemetry/discovery. Do not add all of MQTT before transport memory and timing proof.

Each implementation PR references the original audit/spec IDs and reports exact resource deltas, host tests, complete current CI and hardware status. No changes to release reserve, native alert policy or OTA in this examples directory.
