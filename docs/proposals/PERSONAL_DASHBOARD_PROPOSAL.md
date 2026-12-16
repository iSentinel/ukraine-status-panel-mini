# Five-screen personal dashboard and currency selection

> **Status: idea, not planned.** Kept for reference after the owner review of the 2026-12-15 audit. Nothing here is a commitment or confirmed support. Work starts only as a separate, agreed task. See the [proposals index](README.md).

Owner request, 2026-12-15. Companion to [architecture audit](../REVIEW_ARCHITECTURE_UX_ROADMAP_20261215.md) and [MQTT proposal](MQTT_HOME_ASSISTANT_PROPOSAL.md). Proposed, documentation only. Source baseline main fbf153a06d017717c82851aacfe344036187d4f1d06f503a6f021a2589533428. No build, live device test or OTA.

## Goals

Provide an optional ready-to-use screen rotation preset:
1. Home city: clock, current temperature and date.
2. Home city: detailed weather, sunrise/sunset and selected city name.
3. Kyiv: Kyiv local clock, current temperature and weather condition (rain/snow/fog/sun etc.), date and Kyiv city alert frame.
4. World clocks: four independently selectable cities/time zones, changeable via Web UI.
5. Currency rates: only user-selected and supported currencies.

The five pages are a preset, not a replacement for current clock/weather/power/Shelly/SvitloBot/rates/crypto/fuel capabilities. Keep customizable rotation, existing installation settings and independent native alerts. Existing users retain their current rotation until explicitly applying the preset. Retain legacy clock/IP layout as an option. No mandatory HA or MQTT, no extra server. Default order follows owner list. Proposed global rotation interval remains existing 5–300 s (15 s default); individual durations are a later optional improvement. No new country-specific data feed for world time.

## CUR-01 — currency correctness (0.6.1 bugfix candidate)

### Confirmed current implementation

- src/MiniCurrency.h:4–16 documents PrivatBank card API (coursid=11) supplies no PLN; monobank PLN is a cross rate, NBU is official only. This is the documented source contract, not a new live API measurement.
- src/MiniClient.cpp:1333–1387 fetches one selected source, clears previous data on source switch; ESP8266 excludes monobank due to measured TLS memory limits (monoTooLarge).
- src/MiniMode.cpp:1814–1830 already filters rows using miniCurrencyList, but draws every selected row even when RateKind::None. This explains a PLN label and empty rate with PrivatBank selected.
- src/webui.html:278–285 warns that PrivatBank does not return PLN, but still lets PLN be chosen. checkRates at 1169 validates only nonempty selection; currencySettings at 1231 falls back to USD on empty mask. This is a capability/UI mismatch, not evidence of a failed PLN fetch.

### Proposed behavior

Keep USD/EUR/PLN checkboxes and allow exactly one or multiple selections. The selected/effective mask is the only source of displayed currency rows. A single selected currency receives larger typography (e.g. two buy/sell values on separate lines or one official/cross value); two/three rows use adaptive spacing. Never show a non-selected currency. Never show an unsupported selected currency as an empty row with only its code.

| Source | USD | EUR | PLN | Note |
|---|---|---|---|---|
| PrivatBank card | Buy/sell | Buy/sell | Unsupported under current endpoint | No PLN label on this screen |
| NBU | Official | Official | Official | Reference rate, not bank buy/sell |
| monobank on supported ESP32 builds | Buy/sell if present | Buy/sell if present | Cross if present | Explicit rate kind, no invented buy/sell |
| monobank on ESP8266 | Unsupported | Unsupported | Unsupported | Disabled source; do not bypass TLS gates |

Initial capabilities are based on existing provider adapters; add a shared capability table and fixture validation, not guesses about all provider products. If a normally supported selected currency is temporarily missing/invalid, show an explicit no-data state or omit that row with a concise unavailable-count/status in the footer; distinguish unsupported from temporary error, keep other selected valid rows. Last known values must retain source and observation age and be marked stale; never use zero or unlabelled cross/official rate. If all selected rates unavailable, show a single "No rates / Немає курсів" state with source/reason; no fake USD/EUR selection. Existing cached rates from another source must never appear under a new source name.

Web UI: disabling unsupported boxes on source change, explaining why, preserving remembered selection separately from effective mask if practical without new persistent state. Require at least one supported currency while Currency page is enabled. If only PLN is requested on PrivatBank, prompt to select NBU or another supported currency; do not silently select USD, change provider or enable another currency. For existing backups with unsupported-only selections, preserve stored intent and show a configuration warning/no-rates state until user corrects it. New invalid saves fail validation (HTTP 400 with field-specific message); restore/migration must not brick valid old settings. Preserve the existing bit mask IDs (USD=1, EUR=2, PLN=4) and source numbers; extend status with effective capability and no-data reason if budget allows. Keep independent crypto selection unchanged.

Optional follow-up CUR-02: explicitly enabled per-currency provider/fallback only after owner approval and measurements. Example PrivatBank USD/EUR + NBU PLN official. Never silently substitute NBU under PrivatBank; every row labels provider and rate kind/date. Fetch fallback only when selected and needed, in separate admitted low-priority slot; default single provider on ESP8266. If resource proof fails, offer NBU as the single source for all selected currencies instead. More currencies (GBP/CHF etc.) are a future opt-in catalog extension; not necessary for this fix.

## SCN-01 — home clock + temperature + date

Screen uses the selected home city from existing Place settings and its time zone. A local clock layout variant, not a second weather query. Show city name, large HH:MM:SS (existing seconds format), local date/day of week, current temperature with sign/unit and optional condition icon, panel IP in compact header/footer area if enabled. Keep alert footer and priority. No weather page required to fetch temperature: MiniMode::service currently calls setWeatherEnabled only when Weather page bit is active (src/MiniMode.cpp:2049–2078); change to a union of consumers, including home clock layout, home full weather and any other home weather consumer. If only old clock without weather is enabled, do not fetch weather unnecessarily. When city changes clear old sample immediately. Stale temperature labelled with age, missing sample shown as dash; unsynced clock shows --:-- rather than bogus time.

Concept 240x240, mock values:
    ВАРШАВА       192.168.x.x
          18:42:07
           +2 °C
        ВТ, 15 ГРУДНЯ
    --------------------------
    Native alert status

## SCN-02 — full home weather

Reuse current Weather page, selected city and shared cached snapshot. Show city name, current temperature and condition, feels-like, humidity, wind, optional precipitation probability/amount only when provider actually supplies it, sunrise and sunset in home-city local time, 2–3 day forecast if configured. Preserve existing weather line toggles, air quality opt-in and native weather error/freshness. No additional network request just because two pages consume home weather. Distinguish observed/current model data from forecast and avoid fabricated values. Existing screen has sunrise/sunset in top row; keep both visible with clear labels and sufficient room for city.

Concept:
    ВАРШАВА       СХІД 07:40
                  ЗАХІД 15:25
          +2 °C · ХМАРНО
    Відчувається -1 °C
    Вологість 82% · Вітер 4 м/с
    СР +3°       ЧТ +1°
    --------------------------
    Native alert status

## SCN-03 — Kyiv weather clock and Kyiv city alert frame

Kyiv is separate from home location: fixed Kyiv city time zone Europe/Kyiv and fixed Kyiv coordinates/preset (reuse existing validated Kyiv preset); Kyiv city alert source, not Kyiv oblast. Home may be anywhere. Use local date for each city including midnight/day difference and DST, not a static offset from home. Condition icon/text based on existing supported weather code mapping: clear/sun (moon or night indicator after sunset when known), clouds, fog, rain/drizzle, snow, thunderstorm; no invented conditions. Show city + clock + current temperature/condition + date. Use existing alert palette, frame for the Kyiv page, explicit Kyiv city alert status and optional duration. Keep actual alert priority and independent official channel.

Concept (illustrative active frame):
    +======================+
    | КИЇВ       ТРИВОГА   |
    |       19:42:07       |
    |     -1 °C · СНІГ     |
    |    ВТ, 15 ГРУДНЯ     |
    |     Тривога 00:32    |
    +======================+

Alert source scope: current firmware has one configured native region/district (Settings.h; MiniMode::service setAlertRegion). The requested preset explicitly configures Kyiv city as monitored region, including when home weather city is outside Ukraine. Do not implement an additional simultaneous regional feed as part of this feature, and do not silently change alert region for existing users. On preset activation, show explicit confirmation/summary of Kyiv city monitoring. Existing auto-disable-abroad behavior (miniOffAbroad) must not override an explicit Kyiv monitoring choice. Separate home weather location, time zone, alert region and power operator settings. User may explicitly turn alerts off; in that case show disabled, not clear. If the user chooses a different region afterward, disable Kyiv-frame semantics or label actual monitored region and require explicit choice; never label another region's result as Kyiv. If later dual regions are requested, separate design and resource gate. Frame color mapping uses current approved Kyiv alert semantics; unknown/stale state must remain visible and not be falsely clear. Global priority full-screen alert mode, if explicitly enabled, overrides rotation including this page. Preset can offer frame mode with priority off as an explicit choice; all other pages still show current native alert status. Test mode remains distinctly labelled.

### Shared weather acquisition plan

Current MiniClient::setWeatherLocation/serviceWeather hold one selected location, with freshness and retry state. Do not alternate the one existing location on every page transition: it invalidates the cache and starts unnecessary HTTPS fetches.

- Home and Kyiv same normalized location: reuse one cache/one schedule.
- Home != Kyiv, Kyiv page disabled: no second request or persistent second weather runtime allocation.
- Home != Kyiv, Kyiv page enabled: small second snapshot of current-only fields (temperature, condition, validity, observed/last-good age; day/night only if already available/needed), not duplicate full forecast/AQ/session buffers. Fetch Kyiv only in an admitted low-priority slot using existing verified TLS transport; sequential requests, no simultaneous TLS clients. Separate timestamps/error/backoff/identity per location. Default proposal refresh Kyiv current conditions at existing weather cadence or slower (e.g. 15–30 min after measurement); prioritize home/native alert checks and do not fetch on each rotation. Bound body/parser, use minimum required Open-Meteo fields, keep certificate/hostname checks and memory gates.
- Evaluate sequential fetch vs provider-supported compact multi-location response on exact boards; prefer simpler bounded single-location parsing on ESP8266 unless measurements show otherwise. Do not increase TLS buffers without proof. On low memory or no suitable network window, Kyiv snapshot stays stale/unknown; clock and alert status still render. No fabricated cross-city value. If ESP8266 cannot qualify a second fetch, ship preset test-only or allow home=Kyiv/shared-cache version and clearly mark separate Kyiv weather unsupported until resources allow. ESP32-first for any heavier implementation.

## SCN-04 — four world clocks

Four selectable cities/time zones, not just country names: many countries have multiple zones. UI can group by country and city and provide a short custom display label. Example defaults (owner can change all four): Kyiv (Europe/Kyiv), Warsaw (Europe/Warsaw), London (Europe/London), New York (America/New_York). Cities are illustrative, not a fixed configuration. One UTC/NTP clock, four local conversions; no four NTP clients and no weather requests for world clocks. Existing second clock stores IANA ID, POSIX rule and label (Settings.h:118–123); reuse browser city/time-zone search and bounded POSIX conversion where supported, with honest limitations for unusual future legal changes. No hard-coded offset; verify DST transitions, half/quarter-hour time zones, date rollover, unsynced time. Do not leave process-wide TZ modified or change primary time zone when drawing another clock. If underlying conversion changes global TZ, restore it correctly and ensure no concurrent unsafe access; prefer a pure bounded converter if practical.

Suggested fixed capacity four entries, optional enable per slot, explicit validation. Keep legacy clock2 and its layout/settings intact; optional migration can copy an existing second clock to one slot without deleting it, only if explicitly applying preset. World page independently configurable. On ESP8266 avoid second-by-second full redraw: minute resolution by default, redraw only changed tile and day-offset label, optional seconds only after proof. A simple 2×2 grid, country/city label and local HH:MM, optional +1/−1 day indicator relative to home. Use existing fonts/abbreviation and no network flag icons unless already available.

Concept:
    СВІТОВИЙ ЧАС
    КИЇВ           ВАРШАВА
    19:42          18:42

    ЛОНДОН         НЬЮ-ЙОРК
    17:42          12:42
    --------------------------
    Native alert status

## SCN-05 — rates page

Reuse Currency page and CUR-01. Source and unit visible (UAH per one foreign currency unit), age/date and distinct labels for buy/sell, official, cross. Layout count-adaptive: 1 selected supported currency large, 2 balanced cards or rows, 3 compact rows. No selected-only filler rows.

Concept (NBU / PLN only, mock rate not live):
    КУРС ВАЛЮТ · НБУ
          PLN
         11.00
       UAH / 1 PLN
       Офіційний курс
       Дата / актуальність
    --------------------------
    Native alert status

Concept (Privat card / USD+EUR selected, mock values):
    ПРИВАТБАНК · КАРТКА
          Куп.     Прод.
    USD   42.00    42.50
    EUR   48.00    48.50
       Оновлено 18:30
    --------------------------
    Native alert status

PLN not shown with Privat, even if present in legacy selection mask. Never present illustrative values as current rates.

## 3. Web UI and migration

Add one "Personal dashboard / Особистий набір / Личный набор" preset under existing Screens. Preview five cards, enable/disable and reorder using existing controls. Apply button shows changed settings (layout, selected pages/order, explicit alert region/priority choice) and leaves unrelated settings, Wi-Fi, password, Shelly, SvitloBot, power operator, other data sources untouched. Existing pages available in custom rotation. No forced factory migration.

Place: My city (home weather + local time zone), independent Kyiv page fixed location, explicit monitored alert region. Screens: Clock layout (classic IP/second clock vs Home temperature), Weather detailed, Kyiv clock/weather, World clock, Currency. World clock editor: 4 slots, country/city search, IANA zone, short label, preview using existing browser time-zone machinery. Rates: provider selector, supported currency checkboxes, optional future fallback (off), compact preview. Keep language UA/RU/EN. Show unsupported capability, stale data and apply errors; browser preview uses sample data, no extra panel network workload.

Existing rotation representation: src/MiniRotation.h has Page IDs 0,1,3,4,5,6,8,9 and transient alert 7/255; packed 4-bit IDs in uint64_t ScreenOrder, 9 slots. Proposal keep existing IDs and append 10 KyivClock and 11 WorldClock (no reuse of retired ID2, no change to alert ID7). This is a proposed allocation, confirm against current main and other pending MQTT IDs before implementation. Use home clock variant with existing ID0, weather ID1, currency ID5. 11 slots need 44 bits, within 64-bit storage and JS safe integer (2^53−1) if represented as number; beware JS bitwise ops truncate to 32 bits, preserve existing string/packed serialization or use safe arithmetic/BigInt as appropriate, check all parsers/validators/UI/API. Do not expand packed encoding beyond safe transport representation without versioned migration. Append missing new IDs to existing order without enabling them automatically. New preset order [0,1,10,11,5] followed by all remaining IDs incl. disabled optional screens and transient alert, validated as unique. Update mask, activeScreens, pageName/pageByName, UI checkboxes, save masks, config schema, screen order migration, status/API capabilities and host tests together. Avoid hardcoded current web masks overwriting unrelated screen bits; explicit per-page mask update or centralized generated metadata per A09/A16.

## 4. Resource and release plan

| Stage | Scope | Proposed milestone |
|---|---|---|
| CUR-01 | Source-aware currency selection, hide unsupported rows, count-adaptive display and regression tests | 0.6.1 targeted bugfix if CI/resource/qualification allows |
| SCN-01/02 | Home clock layout + detailed home weather, shared cache | 0.6.2 |
| SCN-04 | World clock four zones, existing NTP/time conversion reuse | 0.6.2 |
| SCN-03 | Kyiv current-only cache and frame/region behavior, reuse cache when home=Kyiv | 0.6.2 after feasibility proof |
| SCN-05 | Preset, Web UI integration, rotation/migration and visual fixtures | 0.6.2 |
| CUR-02 | Optional per-currency source/fallback | Later, resource-gated |

CUR-01 is separable and should not wait for all new screens. Do not combine all changes or MQTT into a single firmware PR. New optional layout/renderers use existing fonts, no full framebuffer, no mandatory extra sources. Preserve existing tested TLS/Wi-Fi heap guards, slot reserves (do not lower to fit new functionality), safe mode, recovery and official independent warnings. CI must cover all active variants and exact tested SHA; report per-variant image/Flash reserve/RAM/IRAM, heap/stack/max block at runtime; especially Ultra and constrained NM-TV Touch. Existing documented 8 KiB hard release reserve and 32 KiB warning remain release policy. Experimental variants follow separately approved policy; no weakening release checks.

### Acceptance cases (not executed)
- Only USD, only EUR, only PLN with NBU; all supported selections; Privat USD+EUR+legacy PLN; Privat PLN-only invalid save/legacy restore; unsupported mono on Ultra; partial missing/invalid/zero rate, stale sample, provider switch and source labels; no silently selected row or fallback.
- All 5 pages selected, disable/reorder independently, original settings migration, masks across save/restore and old clients, reset default, manual page request, touch where available, global alert interruption and return.
- Home=Kyiv dedupe (one weather source/cache), home abroad + Kyiv independent local dates and weather, switching home city clears old home data not Kyiv; only home clock weather fetches; no second location request when Kyiv page off; no extra request per page transition; failure/low heap/time not synced; no cross-city stale leakage.
- Kyiv city vs oblast; explicit Kyiv monitoring while home abroad; unknown/stale/active/clear/disabled/test state, red/yellow/purple frame per existing policy, global priority override; no clear label from unverified data. Native alert fetch is unaffected by second weather.
- Four independent time zones, DST boundary incl. differing transition dates, half/quarter offsets, midnight/day offset, unsynced time, unsupported rule and long labels; no extra NTP clients, no mutation of primary clock.
- 240x240 actual renderer screenshots in three languages and night mode; text width, footer never covered, count-adaptive currency layouts. Test weather icons/fog/snow/rain/sun/night and no data.
- Exact-variant CI, host regression, physical Ultra/SDC2 where available, normal/slow/bad network timing qualification >=30 min with existing lateness gate <=22000 ms and no restart/safe mode, continuous 24h soak with five pages and optional enabled features; independent alerts/source freshness preserved. New resource/visual/network measurements NOT RUN.
