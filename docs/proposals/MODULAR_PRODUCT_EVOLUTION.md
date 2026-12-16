# USP Mini — modular product evolution and resource optimization

> **Status: idea, not planned.** Kept for reference after the owner review of the 2026-12-15 audit. Nothing here is a commitment or confirmed support. Work starts only as a separate, agreed task. See the [proposals index](README.md).

Status: proposed, requested by owner. Baseline main fbf153a06d017717c82851aacfe344036187d4f1d06f503a6f021a2589533428, stable manifest 0.6.0. This extends the [architecture audit](../REVIEW_ARCHITECTURE_UX_ROADMAP_20261215.md), [personal dashboard](PERSONAL_DASHBOARD_PROPOSAL.md), [MQTT proposal](MQTT_HOME_ASSISTANT_PROPOSAL.md) and [Hardware Lab](HARDWARE_LAB_PROPOSAL.md). Existing IDs and qualification gates remain authoritative. No implementation, build or hardware measurement is claimed here.

## 1. Product direction and external references

An autonomous desktop information panel with optional local integrations, one codebase, multiple hardware profiles and small bounded widgets. Keep native alerts/weather/power independent of HA or an external server. Learn from documented features of [smalltv-mod](https://github.com/giovi321/smalltv-mod), [smalltv-studio](https://github.com/giovi321/smalltv-studio), [GeekTV](https://github.com/bairachnyi/geektv), [HomeAssistant MiniDisplay](https://github.com/piotrkochan/homeassistant-minidisplay), [smalltv-pomodoro](https://github.com/davicorrea0/smalltv-pomodoro) and [factory SmallTV Pro](https://geekmagic.cc/products/smalltv-pro/): themes, widgets, timers, simulator, images, notifications and local HA integration. These are inspiration references, not a complete source audit, compatibility promise or instruction to copy code. Review licenses and provenance before reuse.

## 2. Actual resource baseline and optimization backlog

Full Shelly BIN from the current 0.6.0 manifests (not experimental touch builds):

| Board | App slot bytes | BIN bytes | Free bytes |
|---|---:|---:|---:|
| SDC2 | 1572864 | 1547760 | 25104 |
| C2 | 1572864 | 1547680 | 25184 |
| NM-TV-154 | 1572864 | 1553056 | 19808 |
| Pro 8 MiB | 2228224 | 1553056 | 675168 |

Source: firmware/latest*.json, partitions/usp_sdc2_4mb_ota.csv and partitions/usp_pro_8mb_ota.csv. Values are application-slot capacity minus file size, not free heap. Ultra full BIN 899520 B; ESP8266 runtime heap/TLS limits require separate measurement. ROADMAP reports 7264 B low heap, 6616 B low block, 976 B continuation stack in prior 0.6.0 test, not a new observation. N16 physical flash/PSRAM and layout are unverified. Do not budget new features using assumed 16 MiB. 8192 B release floor and 32768 B warning remain; any separately approved experimental touch policy does not relax stable release criteria.

| ID | Priority | Work | Evidence / acceptance |
|---|---|---|---|
| OPT-01 | P1 | Per-variant resource report | A15: CI produces ELF/MAP/size.json with actual checkout SHA, toolchain/flags, slot capacity, BIN, static RAM/IRAM, symbols/sections and delta against immutable baseline. Attribute Web UI, fonts, graphics, TLS and providers where link-map evidence permits; mark shared/unattributed bytes. Fail hard resource gates, report warnings and retain artifacts. |
| OPT-02 | P1 | Source scheduler and measured network budgets | MiniClient.cpp 1774 lines, fixed optional order at 1725–1731 and service at 1736. Extend A01–A03; measure DNS/TCP/TLS/HTTP/parse, timeouts and source age, not just attempts. Admission using measured worst case; optional round robin only within available budget. No blocking optional request promoted above alerts. |
| OPT-03 | P2 | Shared scratch lifetime and bounded parsing | Inventory actual buffers, peak simultaneous lifetime and allocation failures before sharing; keep independent ownership for overlapping callbacks; measure max contiguous block, stack and fragmentation. Reuse only when sequential ownership is proven. Connection/session reuse only when provider/TLS policy and measurements permit. Never weaken cert validation or TLS/Wi-Fi guards. |
| OPT-04 | P2 | Renderer and layout tokens | MiniMode.cpp 2546 lines, drawTimeParts and drawCommonParts already do selective redraw. Preserve incremental invalidation; factor common heading/footer/text/icon/graph primitives with fixed memory, measure SPI time and flicker. No mandatory framebuffer or LVGL. |
| OPT-05 | P2 | Compact status and Web UI | WebPortal.cpp 1253 lines, streams status in small pieces; split lightweight summary and opt-in diagnostics, preserve legacy API, absolute response budget, multi-client throttling. webui.html 2225 lines, build authored modules into compact deterministic embedded asset, no required CDN. Measure compressed payload and runtime heap before adopting framework changes. |
| OPT-06 | P2 | Canonical capabilities and settings | Settings.cpp 988 lines, MiniRotation.h fixed IDs and masks. Generate shared C++/JS/Python metadata from board/feature catalog; revision-aware patches and migration (A09/A16). Keep stable IDs, variant filenames and existing backups. No silent default changes. |
| OPT-07 | P2 | Build-time feature composition | Keep release targets and full/noshelly/nopower behavior. Remove unused feature code via existing compile flags, verify actual linked symbols. Avoid persistent caches/BT buffers for disabled features. Compare feature deltas with exact same toolchain and checkout. No mass rewrite or speculative byte savings. |

Measure one change at a time. Track per-source freshness/last success, maximum alert lateness, successful poll count, boot identity, minimum heap/block/stack, frame update time, UI latency and watchdog resets. Maintain existing <=22 s alert timing qualification gate, >=30 min normal/slow/bad network each, >=24 h soak on exact candidate, independent official alerts. These are existing qualification targets, not a guarantee of alert delivery.

## 3. Common architecture

Core = time, Wi-Fi, settings, OTA/recovery, native alert state and arbitration. Data Manager = bounded native provider adapters, timestamps, quality/freshness, optional transport. HAL = display, backlight, touch, RTC, radio capabilities; verified pins only. Screen Engine = pure layout policy and rendering helpers. Integration Hub = optional MQTT/HTTP snapshots and telemetry. Tools = Web UI, Studio, Hardware Lab outside runtime where possible.

Proposed capability tiers (descriptive, not new forced SKU or manifest identity):
- Core: ESP8266/Ultra/first SmallTV/SDPro, TC14 after evidence. Keep all currently supported features; optional additions must fit measured budgets.
- Standard: ESP32-C2/SDC2/C2, extra bounded widgets if qualified. Flash is currently tight.
- Extended: classic ESP32 4 MiB/NM-TV; more SRAM is not more app-slot capacity.
- Pro: classic ESP32 8 MiB and N16 only after qualification; opt-in history, widgets, media, BLE. Additional flash does not remove heap constraints.
- Diagnostic: separate Hardware Lab firmware, never a normal stable OTA image.

Capability metadata should distinguish hardware present, firmware compiled, user enabled, runtime available and physically qualified. Do not infer compatibility from CPU family or a seller listing.

## 4. Extended product backlog F11–F24

These extend F01–F10 rather than replace them. Dependencies prevent duplicate providers, storage engines or UI implementations.

| ID | Priority | Feature | Dependencies and acceptance |
|---|---|---|---|
| F11 | High | USP Mini Studio: declarative screen builder | F09, SCN, OPT-04/06. Browser editor for text, number, icon, bar, clock/date, bounded table and later graph/gauge. Export versioned validated layouts. Device stores fixed-capacity templates and values, not arbitrary scripts/HTML or executable code. Preview 240x240 and 240x320; reject unsupported widget types or oversized layouts before save. Native alert footer/priority always reserved. |
| F12 | High | Event-aware rotation | SCN, existing MiniRotation/MiniTouch. Per-page duration, explicit pin/unpin, conditional pages with bounded dwell/cooldown and return to normal rotation. Native alert priority and unknown/stale indication always win. Power change, UPS low battery, upcoming outage and HA notices may request pages only when enabled and safe. No event flood starvation. |
| F13 | High | Unified event/history model | F01–F07. Shared source-labelled timestamps and quality; bounded RAM ring and optional flash ring, CRC/version, retention and recovery. Store transitions or sampled buckets, not each poll. Export CSV/JSONL on request. Unknown is not OFF/zero; no fabricated coverage during device outage. |
| F14 | High | UPS and power-station dashboards | F09/F11. Generic HA/local-agent snapshot of charge, load, input/output, estimated remaining time, source and age. Examples APC/NUT, EcoFlow, Bluetti, Deye/Victron. No additional proprietary cloud API or control by default. |
| F15 | High | Smart-home notifications | Existing /api/notify plus F09. Bounded text/icon/severity/TTL, dedupe, priority queue with rate limit, expiry, manual dismiss. No arbitrary URLs or remote commands. Native active/test/unknown states cannot be masked; preserve existing API compatibility. |
| F16 | High | Display simulator and UI regression | Extend tools/mock_panel.py and existing host-generated renderer screenshots, not separate duplicated renderer. Deterministic fixture input (clock, data, locale, alert state); 240x240 and 240x320; compare screenshots, clipping, repaint and alert interruption. Distinguish mock vs hardware evidence. |
| F17 | Medium | Multiple panel management | F10/F09/LAB. Optional LAN/HA inventory, device identity, profile/version, capabilities, last-seen, configuration export/diff. No mandatory cloud, no broadcast reset, no bulk unattended OTA; each write explicitly scoped and authenticated. |
| F18 | Medium | BLE sensor receiver / optional HA proxy | Qualified classic ESP32 Pro first. Validate actual BT stack, RAM, coexistence, duty cycle, supported sensor formats and privacy. Passive/allowlisted sensor values only; proxy compatibility is separate research, not guaranteed ESPHome parity. Disable by default; no simultaneous radio/TLS stress without qualification. |
| F19 | Medium | Timers/calendar/countdown | Local timer, Pomodoro, upcoming event and countdown widgets. Calendar data from local HA agent, sanitized and opt-in; no account tokens on panel. Monotonic timer semantics, explicit unsynced time, optional user notice; never override alert. |
| F20 | Medium | Themes, images and limited animation | F11/OPT-04. Theme tokens and bounded font/icon assets, preview; JPG/GIF decode on qualified Pro only if measured. Limit dimensions, compressed/decoded size, frame count/rate, filesystem budget and decode work; reject malformed images. No full-frame RAM allocation on Ultra. Keep native status overlay visible. |
| F21 | Medium | Server and CI dashboards | F09/F11. Proxmox/PVE, UPS, ServerLab, GitHub CI metrics via optional local exporter; no privileged credentials/tokens stored on panel. Show source/age, explicit degraded/unknown. Rate limit updates. Use same widget schema as HA. |
| F22 | High | Bounded autonomous recovery | A01/A02/A10/LAB. Preserve existing three-restart rescue mode, add source backoff, reason codes, boot-session counters and isolation of failing optional adapters. No automatic erase/factory reset, TLS bypass or unverified OTA rollback. Validate power-loss and recovery on each profile. |
| F23 | High | Extended energy statistics | F01–F08/F13. Daily/weekly/monthly observed ON/OFF/unknown, coverage, deviation from schedule, voltage min/max, energy from valid meter samples, generator cost using user inputs, UPS estimates. Correct local day/DST, no zero substitution. Aggregate on browser/HA when device budget insufficient. |
| F24 | Medium | Adaptive energy saving | Existing brightness/night mode and F12. Opt-in reduced display refresh/brightness and slower noncritical updates at night or low UPS charge. No change to native alert poll cadence or visibility; explicit low-power/unknown status, wake on supported touch/event; measure actual watts and network reliability. |

### Common widget contracts

F09 MQTT snapshot schema remains the transport contract. A layout references bounded numeric/text slots and predefined icons, not external URLs, credentials or arbitrary code. Validate schema version, capability, UTF-8, finite numbers, length, count, allowed ranges, source age and TTL. Separate display layout revision from observation timestamps. Render stale/unknown distinctly. Device-side rendering and source acquisition do not depend on Studio being open. For initial Ultra MVP use one or two fixed templates and <=4 values as already proposed; do not grow the schema or MQTT packet caps without measured proof. F11 editor should initially generate those templates rather than a general scripting engine.

F12 example policy (pseudocode): native active priority -> existing native alert/test/unknown protection -> permitted local event page with bounded TTL/dwell -> pinned enabled page -> normal rotation. Manual selection cannot disable alert checks. If several optional events arrive, coalesce by source, cap queue, expire by monotonic time; never use an event as proof of mains condition. Do not change priority semantics of existing user settings without an explicit choice.

F14/F21 example screens: UPS charge/runtime/load, house temperature/humidity/battery, Proxmox CPU/RAM/storage and VM count, CI pass/total and latest result. Illustrative values only. HA/local exporter owns credentials and API complexity. Panel displays bounded values with source and age.

F23 timeline: aligned planned and observed bands, source/coverage and separate inferred status; actual history remains unknown for unobserved future or offline intervals. Compute statistics from measured coverage rather than filling gaps with schedule. Local history off by default, batch writes under explicit wear budget. No new independent Shelly poller.

## 5. Display and tool strategy

Use small layout primitives based on verified display width/height: header, content, native status footer, optional extra band on taller displays. 240x320 TC14 can offer 80 extra vertical pixels, but controller/pins/partition and board support unverified. Render directly to TFT on ESP8266, avoid 153600-byte RGB565 full framebuffer on 240x320. Keep existing pixel-exact 240x240 behavior until visual regression tests pass. Evaluate LVGL only as isolated Pro experiment, not global rewrite.

Separate tools: embedded Web UI configures one device (existing); Studio authors and previews layouts on desktop/browser (optional); Hardware Lab does serial diagnostics, backup and gated flash/recovery (LAB-01–06). Extend existing mock_panel and screenshot tooling first. Pin dependencies, no mandatory CDN/online designer, export local settings without secrets by default.

## 6. Milestones and sequencing

Proposed, resource- and evidence-gated, not promised releases:
- 0.6.1: finish relevant #33–36 individually, CUR-01 if qualified, OPT-01 baseline, immutable CI/exact-artifact and alert/source reliability gates from original audit. Do not lower release reserve to fit optional code. #34 is documentation, not implementation approval.
- 0.6.2: OPT-02/03/04/05/06 incremental, F01–F05, SCN-01–05 and F09 MQTT-01–04 MVP where feasible; F12 basic rotation and F23 daily statistics after native evidence. F16 simulator starts alongside layouts. Split into small PRs, not one combined image without integration proof.
- 0.6.3 candidate: HW-PRO-N16, C2/Pro hardware qualification, TC14 identification and potential port (only after evidence), Hardware Lab. LAB-01/02 and headless prototype may start immediately in parallel, independent of release.
- 0.7.x: F11 Studio, extended F09, F13–F15, F17–F21, F24 and longer history after resource proof; F22 recovery improvements can start earlier as small reliability fixes. F16/F23 incremental. Pro first for heavier features; retain Ultra support.
- 1.0.0 candidate: qualified profiles, reproducible exact artifact delivery and recovery, documented feature/capability matrix, stable schema/migration, user docs. No fixed release date.

Reject mandatory LVGL on ESP8266, VPN per panel, unlimited data sources, arbitrary user scripts, automatic stock overwrites, compulsory cloud/HA. Every implementation PR includes explicit board scope, feature disabled behavior, old config migration, tests, immutable base/head, resource delta, exact CI matrix and hardware qualification status. Existing independent official warnings remain necessary.
