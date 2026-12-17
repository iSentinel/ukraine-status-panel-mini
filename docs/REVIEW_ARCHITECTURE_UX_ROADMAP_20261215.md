# USP Mini — architecture, reliability, functionality and UX audit

Date: 2026-12-15. Reviewer: isentinel-reviewer.

> The order of work agreed with the owner is in [ROADMAP.md](../ROADMAP.md), sections "0.6.1", "0.6.2" and "Postponed work, in order of priority". Section 6 below is the original proposal from the review. The companion documents are kept as ideas in [proposals](proposals/README.md).

## Scope and evidence

Baseline: [main e54284cf](https://github.com/iSentinel/ukraine-status-panel-mini/tree/e54284cf7f7d0ad1ce3da50150fa3af0c118f30e0fddab7aa641580a159ba378), following merge of #29; stable manifest 0.6.0. Open changes inspected: [#31](https://github.com/iSentinel/ukraine-status-panel-mini/pull/31) f6daff53, [#32](https://github.com/iSentinel/ukraine-status-panel-mini/pull/32) 38e4dba2, [#33](https://github.com/iSentinel/ukraine-status-panel-mini/pull/33) 1f2859b4. These are distinct from main until merged.

This is a source-based audit of the key execution paths, build configuration, Web UI, release workflow, README, BUILD and ROADMAP. It is not an exhaustive line-by-line security audit, hardware certification, or fresh firmware build. Screen proposals are based on source and documented screen layouts, not an independent live visual inspection. Reported hardware results are attributed to repository documentation; no device connection or OTA was performed. Source links/line references below refer to the baseline unless marked with a PR. Main CI #65 and PR #32 CI #66 were green at the preceding status check (21/21 each); #31/#33 integration CI was still running then. Recheck the exact head before merging; CI success is not device evidence.

Priority: **P1** release/qualification blocker; **P2** next minor milestone or significant risk; **P3** improvement. Evidence labels: **Confirmed** = directly observable code/contract mismatch; **Risk** = plausible failure requiring reproduction; **Proposal** = new behavior/design, not a claim of an existing defect. Do not combine all items into one implementation PR.

## 1. Executive assessment

The project is a compact standalone information panel for 240x240 devices: clock, weather, planned power outages, Shelly voltage, rates, fuel, SvitloBot and a persistent alert indicator. It has three principal feature profiles per board (full/Shelly, NoShelly, NoPower), plus loader and additional touch variants in CI. ESP8266 and SDC2 have existing hardware evidence; other models need exact-image qualification. Preserve the ability to work without a home server, existing language options (UA/RU/EN), explicit user-controlled updates and official independent warning channels.

Strengths worth preserving:
- Fixed-size buffers, platform abstractions and explicit TLS/OTA heap admission; no relaxation of safety reserves to fit features.
- Atomic verified settings replacement, transactional web saves, rescue mode, upload admission and authorization latch.
- Single TLS client at a time, alert-first scheduling, per-source backoff and freshness logic.
- Partial screen redraw, compact gzip Web UI, board-specific firmware catalogues and offline host tests.
- Existing screen order customization, distinct Rates/Weather tabs, manual OTA and stable/test channel separation. Improve these rather than add duplicate menus.

Main risk: additional features compete for scarce runtime memory and the same execution loop. A green firmware build establishes only compilation/size, not responsiveness, data truthfulness or recovery. Prefer a reliability and usability milestone over adding more feeds.

### Resource baseline

ROADMAP reports the exact 0.6.0 ESP8266 image passed 15/30-minute load tests with lowHeap 7264 B, lowBlk 6616 B, contstk 976 B and 1052 page loads; 24-hour run was still recorded as in progress. Treat these as historical reported observations, not a current measurement. WifiReserve.h sets 5120 B; the historical lowHeap is only 2144 B above that reserve (not a spare feature allocation). TlsGate.h uses different measured handshake costs for ESP8266 and ESP32. NM-TV-154 full 0.6.0 is reported with 19808 B flash free, below CI warning 32768 B; existing CI hard minimum is 8192 B. Current stable manifest lists ESP8266 Shelly 899520 B, NoShelly 891088 B, NoPower 887344 B; SDC2 Shelly 1547760 B, NoShelly 1538096 B, NoPower 1533712 B. Compare only equivalent artifacts/variants/base commits. Do not extrapolate SDC2 heap to all ESP32 boards.

## 2. Engineering findings and proposed fixes

| ID | Priority | Evidence | Area | Decision |
|---|---|---|---|---|
| A01 | P1 | Risk, already tracked | End-to-end network deadline | Qualify actual behavior before release |
| A02 | P1 | Confirmed measurement gap | Alert service freshness | Measure success age, not just start lateness |
| A03 | P2 | Risk | Low-priority scheduling fairness | Measure starvation, bounded admission |
| A04 | P2 | Risk | Web traffic and slow clients | Bound whole response and concurrency |
| A05 | P1 | Confirmed CI gap | Artifact provenance | Build/test exact release binaries |
| A06 | P1 | Confirmed CI gap | Commit identity | Checkout immutable event SHA |
| A07 | P2 | Confirmed | Optional build contract | Capability-aware status and tests |
| A08 | P2 | Confirmed security property | LAN and SvitloBot | Make trust boundary explicit |
| A09 | P2 | Risk | Settings consistency | Revision-aware changes and schema tests |
| A10 | P2 | Proposal | Recovery and diagnostics | Boot identity and bounded evidence |
| A11 | P2 | Risk | DNS/hostname migration | Reconnect and case-insensitive tests |
| A12 | P2 | Confirmed PR behavior | Update reminder | Priority/alloc/version correctness |
| A13 | P2 | Risk | Browser lookups | Bounded lookup and stale response guard |
| A14 | P2 | Proposal | Maintainability | Split by responsibility, not wholesale rewrite |
| A15 | P2 | Proposal | Resource CI | Link map and exact binary gates |
| A16 | P2 | Risk | Release/update catalogue | Single source of variant metadata |

### A01–A04: timing, scheduling and web responsiveness

**A01.** MiniClient.cpp:39–41 sets 10000 ms handshake, 6000 ms HTTP and 2000 ms network gap. The deadline wrappers at 150–233 check expiration around core connect/read/write, but a synchronous lower-layer call can itself run past the deadline. The comment at 1717 explicitly acknowledges this. MiniClient::service at 1736–1773 handles alerts first only when it regains execution; a running synchronous operation is not preempted. The new 22-second lateness gate (#29/#31) is diagnostic, not a guarantee of a warning arriving within 22 seconds. 
- First measure phase timings (DNS, TCP/TLS, first byte, body, parsing, web response), peak and p95 under the same scenario, then fix the largest contributor.
- Use a per-request absolute budget and admit optional work only when its **measured** worst-case budget fits. Retain certificate and hostname validation; no insecure fallback or lowering of memory thresholds. If the platform cannot interrupt a blocking primitive, expose that fact and prefer bounded platform-native work; do not promise hard real-time behavior.
- Acceptance: ordinary/slow/bad Wi-Fi tests with all supported enabled optional screens, record maximum alert-check lateness and longest time since valid source result. No restart/Safe Mode, no observed lateness above existing 22000 ms gate. Report unsuccessful qualification honestly; keep official warning channels independent.

**A02.** MiniClient.cpp:1420–1423 returns zero current lateness before the first attempt or when alerts are disabled; finishAlert at 1628–1633 schedules from completion and applies error backoff. Thus lateness alone cannot distinguish zero attempts, repeated failed requests, a slow response, or a disabled source. #31 adds attempt count, not successful retrieval. Introduce compact source-health evidence: configured/disabled, last attempt, last valid result age, outcome/reason and successful poll count. Use saturating counters or defined wrap semantics. Never convert missing or stale evidence to a clear indication. Keep old fields compatible; expose extra diagnostics only when measured resource budget allows. Acceptance: cold boot, disabled alerts, error recovery, clock not synced, network loss, malformed reply and stale response fixtures; last good age does not reset on failed parsing. Test independently of official alerts.

**A03.** MiniClient.cpp:1717–1733 uses fixed low-priority order (power, update, currency, crypto, air, fuel) and requires both alert and weather windows; lowPriorityReady at 1103–1109 additionally requires trusted time, clear state and memory. It is intentional to postpone convenience data. Potential indefinite postponement or repeated domination by a failing source must be measured, not assumed. Add per-source reason/deferral counter and max age; use a bounded round-robin among *eligible* convenience requests, never promote them above alert checks. Acceptance: sustained source failure does not create tight retry loops, and unrelated enabled sources eventually run when suitable windows actually exist. Show WAIT/STALE rather than silently hide starvation.

**A04.** WebPortal.cpp:261–275 uses a 4000 ms send stall timeout that resets per piece; this is not a whole-response deadline. webui.html:1390–1431 has a good single-flight status poll in one tab and pauses hidden tabs, but independent browsers and already-in-flight requests can overlap save/upload. Evaluate total elapsed response cap and bounded admission for large page, config and export; consider a compact read-only status endpoint for automation, with slower adaptive UI polling (5 s when visible/healthy, 10–30 s during congestion; immediate user refresh). Cancel/finish current status before exclusive operations where safe, no multi-tab retry storm. Acceptance: two or more browser tabs, slow reader, aborted requests, save and upload; no unbounded response, no invalid concurrent operation, no worsening A01. Do not create a separate heavy server/task on ESP8266.

### A05–A07: reproducible CI and capability contracts

**A05.** .github/workflows/release.yml explicitly does not build the firmware it attests; it validates precommitted binaries and runs host tests. The attestation identifies the publishing workflow and subject digest, not proof that the binary was built from the matching source/toolchain. Build once from immutable commit in an approved CI job, capture source commit, board, variant, tool versions, build flags, map and SHA256 in a machine-readable build manifest; validate/sign that exact artifact; promote unchanged bytes to releases after acceptance. Keep legacy verification and 2048-byte update catalogue limits. Pin PlatformIO/loguru versions and Actions by immutable revisions where practical. Add SBOM/license inventory and update dependency review. Acceptance: compare downloaded release digests with the tested artifacts; altered artifact or mismatched source/variant cannot be published; independent rebuild report (bit-for-bit when achievable, otherwise document nondeterministic fields). Distinguish provenance attestation from device-side signature validation.

**A06.** ci.yml:47–51, 71–75, 91–95 fetch mutable GITHUB_REF and checkout FETCH_HEAD in separate jobs, allowing different jobs to observe a changed ref. Cancellation reduces but does not remove the risk; the base build also switches checkout later. Fetch the ref to obtain objects, checkout the event's immutable GITHUB_SHA, assert git rev-parse HEAD equals it, record both PR head and tested merge SHA/base SHA. Verify exact commit again for resource comparison; a failed comparison must be explicit NOT COMPARED, not an implicit pass. Acceptance: push a newer PR commit while an old workflow runs, every job either tests its own expected SHA or fails/cancels; report SHA in logs/artifact metadata. Retain SHA-256 repository support (do not blindly replace with actions/checkout).

**A07.** WebPortal.cpp:456–474 deliberately omits power status in NoPower. Prior #31 implementation required optional fields globally; the new head separates alert timing, attempt count and optional diagnostics. Preserve this distinction: minimal status schema required for timing, feature capabilities, absent vs disabled vs unsupported. Generate fixtures from each actual build/profile (full, NoShelly, NoPower, touch). Include old 0.6.0/#29 logs, missing flags, valid over-limit plus malformed samples, counter reset, safe mode and monotonic gaps. Acceptance: all supported variants pass valid telemetry without inventing values for disabled functions, real failures remain failures; no pass based on missing required evidence. Full physical-device timing qualification is still NOT RUN.

### A08–A11: safety, settings, resilience and network identity

**A08.** WebPortal.cpp:77–134 and 246–253: optional LAN password, Host and Origin guards, deliberate script compatibility; export at 911–925 can return complete stored secrets when explicitly requested. README documents SvitloBot channel key travelling via plain HTTP. These are trust-boundary properties, not a demonstrated remote exploit. Provide first-run recommendation to set password, clearly warn if unsecured, no public exposure/port-forwarding, secret-export confirmation and no-store, redact keys/credentials from diagnostics/logs. Assess HTTPS SvitloBot only if provider support and measured memory allow; retain a clearly labelled trusted-LAN option if necessary. Do not ship public secrets, and avoid expensive TLS web server on ESP8266. Regression: unauthenticated/cross-site settings and upload attempts cannot write, denied export, import with invalid payload, interrupted multipart, authorized scripts, open AP warnings, no secret in default export.

**A09.** Settings.cpp:871–895 already verifies atomic replacement; WebPortal.cpp:928–944 uses checked transaction. webui.html:1325–1347 and 1195–1210 use read/modify/write masks in separate requests; per-tab settingsSaving is not inter-client concurrency control. Add cheap config revision/ETag and conditional save (409 with reload/diff) or narrowly scoped server-side patches; keep old clients compatible intentionally. Add schemaVersion with bounded migrations and capability-aware import preview: preserved/ignored fields, board mismatch, changes requiring reboot, secret-free vs full backup. Acceptance: concurrent clients saving disjoint tabs do not lose each other's changes; interrupted write/full FS/invalid import leaves previous configuration usable; no flash write for unchanged settings; power-cycle tests on sacrificial lab units.

**A10.** Add a compact boot-session identity/reset reason and per-source consecutive failures/admission reasons to existing diagnostics. Distinguish reset from millis wrap, collect host-side JSONL without personal values. #31's 15-second uptime spread is a useful heuristic, not complete proof (early restart with small spread may be invisible; timeout is not necessarily a hard elapsed bound). Use actual boot identity if cheap; if not, mark reset evidence ambiguous and avoid false PASS. Test first burst reboot, missing/malformed uptime, gap, crash/recovery. Export sanitized diagnostic bundle with exact version/board/variant, uptime, lowHeap/lowBlk/stack, failure counters and config capability flags; no SSID/IP/keys by default.

**A11.** #32 38e4dba2 correctly preserves formerly valid saved names and rejects new reserved names in ordinary saves, while backups may restore existing names. New 24-bit MAC suffix can collide for different OUIs; now documented/tested, not globally unique. Recommend full 48-bit MAC (model + 12 hex fits 31-char limit) as default if owner accepts longer names; if six hex retained, explicitly accept collision risk and provide manual unique name recovery. DNS is case-insensitive: normalize comparisons or test case variants so reserved forms cannot be bypassed by capitalization; retain old custom names on migration. Audit import/save behavior, fallback name on MAC failure, mDNS/Host header with new and stale names after Wi-Fi reconnect and DHCP address change. Net.cpp:290–311 only visibly keeps mDNS updated during reconnect; actual re-registration behavior needs device test. Document use of current IP and recovery AP when old bookmarks stop resolving. No setting change merely to render an automatic name.

### A12–A16: reminder, browser resilience, code structure and size

**A12.** #33 1f2859b4: UpdateReminder::due commits the next four-hour wait before MiniMode::showNotice allocates its buffer; baseline MiniMode.cpp:2188–2193 returns void and silently skips on OOM. Therefore an unshown reminder can be suppressed for four hours. Make showNotice report success and commit reminder timestamp only on success; retry later with bounded backoff, no repeated allocation every frame. Track changed version separately (new version while availability remains true is otherwise not noticed immediately). Baseline drawNotice at 2503–2512 cancels only on v.alarm or expiry; an active reminder can cover a subsequently requested test page or a transition to unknown unless those paths cancel it. Use explicit notice priority/type and cancellation when state ceases to be clear, test begins, update disappears or higher-priority notice arrives. Do not alter actual alert scheduling. The 97-byte input buffer check does not prove rendering: noticeScreen at 2290–2297 draws at most four lines, using a further local buffer. Test long UA/RU/EN text, whole-word wrapping, pixel width, stack/heap at render time, loss of Wi-Fi and alert transitions. Acceptance: no swallowed reminder after failed alloc; no cover of alert/unknown/test, no auto download/install, no unnecessary buffer lifetime. These are PR-specific review recommendations, not merged features.

**A13.** Browser-side external place/operator lookup keeps load off the device; webui.html:1299 fetches catalogue directly and 1743–1746 already provides fetchWithin for update downloads. Apply bounded fetch + request generation to all lookups, so an old response cannot override a newer city/operator; show manual entry on failure and preserve saved config. Prefer textContent/DOM APIs for untrusted text, retain existing esc where markup unavoidable, add fixtures for UTF-8/quotes/long values. Check mobile browsers and offline setup AP. Do not pull in large UI frameworks.

**A14.** MiniClient.cpp (~1773 lines), MiniMode.cpp (~2546), WebPortal.cpp (~1247), Settings.cpp (~988), webui.html (~2220) are broad responsibility units. Refactor incrementally only after regression fixtures: source adapters and pure scheduling policy; screen render/layout helpers; status serialization by capability; config validation and transaction separated; Web UI authored modules compiled into the same compressed asset. Avoid virtual dispatch/dynamic polymorphism if it grows RAM. Extract one seam per PR, retain same behavior and compare compiled map/heap. Keep C++ host tests and Python tools simple; PEP8, bounded inputs, structured logs, stable PASS/FAIL exit codes. Do not rewrite the firmware or introduce mandatory external services.

**A15.** ci.yml already checks slot room and compares RAM with base, warning above +256 B. Add per-variant size.json with ELF/map section and top symbols, compressed Web UI/font bytes, IRAM/DRAM, image and slot bytes, delta against pinned base. Use measured per-board regression budgets, not a universal percentage. At minimum retain existing hard flash limit 8192 B and warning 32768 B; investigate NM-TV-154 below warning before enabling additional features. Require explicit resource review for increases; no lowering of WifiReserve/TlsGate. Acceptance: oversized artifact fails; missing map/delta clearly fails qualification or is NOT MEASURED; runtime stack/heap minima separately reported. Evaluate dead code/font/data deduplication and optional modules before removing features.

**A16.** MiniUpdateCheck.h:25–51 and webui.html:1748–1772 duplicate board/variant mappings; the tooling also has manifest and image checks. Define canonical board/variant table and generate C++/JS/Python constants at build time (small static outputs, no runtime parser). Keep aliases for legacy variants, stable/beta channels and touch profiles explicit. Distinguish compatible file from actually qualified hardware. Acceptance: every PlatformIO panel environment maps to correct board/partition/features; every published BIN and manifest matches size/hash/variant; both C++ and browser version comparison agree on a shared fixture corpus. Keep old 2048-byte per-catalogue device limit and do not silently offer another board or downgrade. Manual user-confirmed update only; preserve recovery path.

## 3. Functional development backlog

| ID | Priority | Feature | Minimal viable design | Acceptance |
|---|---|---|---|---|
| F01 | P2 | Planned vs observed power | Extend existing meterHistory and power view, not duplicate acquisition. Two aligned rows, plan and observed evidence; source-labelled state and timestamps. | Shelly reachable with voltage = observed; unreachable is unknown unless confirmed inference policy; ICMP is inferred, not measured. Correct handling of Wi-Fi failure and schedule gaps. |
| F02 | P2 | Daily power statistics | Calculate observed on/off/unknown minutes and coverage from bounded existing history; planned vs observed deviations only over covered intervals. | Unknown never counted as off; total covers actual local day incl. DST; no flash writes by default. |
| F03 | P2 | Shelly / SvitloBot diagnostics | One adjacent pair of screens; source, phases, sample age, last successful report, waiting/failed reason; clear separation between local observation and delivery. | Meter disappears/reappears, UPS router, network loss, duplicate sender, rate limit, three-phase missing phase. |
| F04 | P2 | Adaptive mains monitor | Existing backoff in serviceShelly (925–970) and HostWatch (1481–1509) is foundation; hysteresis and bounded faster retry during transition, slower stable polling. | No false transition from single packet loss; configurable threshold/dwell within measured network/heap budgets. |
| F05 | P2 | Diagnostics screen | Optional page, adjacent to system/time pages or manual access: uptime, Wi-Fi, last data age, low heap, source failures, build version. | No secret data, no extra network; hidden when disabled; readable on 240x240. |
| F06 | P3 | Optional history persistence | Off by default. Compact versioned ring of time buckets/events, batched append/rotation; CRC, bounded retention and recovery. | Flash write budget measured, power loss safe, corrupt record skipped, UTC + local-day conversion; no startup blocking. |
| F07 | P3 | Local export | Read-only compact CSV/JSONL of observed power history and sanitized diagnostics, optional collector. | Bounded page/chunk size; no mandatory helper; no secret export. |
| F08 | P3 | Generator-cost calculator | Host/browser calculation from user fuel consumption (L/h), running hours and selected valid fuel price. No autonomous control. | Units explicit, stale price labelled, no cost when missing data, no precision beyond input. |
| F09 | P2 | MQTT / Home Assistant widgets | Optional local MQTT, bounded versioned snapshots, TTL, generic pages and panel telemetry/Discovery. See [MQTT specification](proposals/MQTT_HOME_ASSISTANT_PROPOSAL.md). | Disabled default, size cap, stale/unknown state, authentication, no alert scheduling regression; board-specific resource and hardware proof. |
| F10 | P3 | Fleet/tester support | Sanitized export and board capability matrix with qualification receipts and exact BIN hashes. | No untested board labelled tested on compile alone; no cloud dependency. |

F01–F04 are highest product value for a panel on UPS. MiniClient.cpp:937–966 already records meter evidence and uses voltage/failure rules; 1481–1509 records host estimates. Do not replace these with a second polling engine. Keep power state as known ON, known OFF, inferred ON/OFF, UNKNOWN, with confidence/source and age. A report to SvitloBot is a separate delivery state. A ping or unreachable meter is not direct evidence of utility mains; explain inference. If the panel loses power it cannot observe that interval; do not reconstruct history as fact. Retain local standalone operation.

### Owner-requested personal five-screen preset

See [Personal dashboard and currency selection](proposals/PERSONAL_DASHBOARD_PROPOSAL.md) for CUR-01/02 and SCN-01–05. CUR-01 is a targeted bugfix candidate for 0.6.1: source-aware currency selection and no unsupported PLN placeholder with PrivatBank card rates. SCN-01–05 is an opt-in 0.6.2 preset: home clock/temperature/date, detailed home weather, Kyiv clock/weather/alert frame, four configurable world clocks, selected currencies. Home weather and Kyiv alert scope are independent; share a weather cache when locations match, otherwise admit a bounded second current-only weather fetch only after resource proof. Existing screen rotation and other pages remain available. No additional NTP clients. Explicitly preserve alert priority and user choice of monitored region.

### Extended modular development backlog

See [modular product evolution](proposals/MODULAR_PRODUCT_EVOLUTION.md) for OPT-01–07 and F11–F24, capability tiers, event-aware rotation, Studio, simulator, shared history, UPS/HA/server/CI dashboards, BLE/media and energy saving. The extension reuses F01–F10 and the existing MQTT, personal dashboard and Hardware Lab specifications; it does not waive any reliability or hardware gate. Proposed 0.6.3 and 1.0.0 milestones supplement the existing 0.6.1/0.6.2/0.7.x plan, subject to qualification.

## 4. Display design proposal (240 × 240)

The existing screens already have partial redraw and configurable rotation. The redesign is a consistent visual system, not an extra full-screen graphics stack. Use existing fonts and primitives; no framebuffer on ESP8266. Proposed coordinate budget: top context y=0–27, primary information y=28–198, persistent alert/source footer y=199–239 (exact values to be validated against real fonts and existing alert behavior). Keep actual alert/unknown/test states highest priority. Never encode a state with color alone.

| Screen | Primary hierarchy | Secondary content | Degraded state |
|---|---|---|---|
| Clock | Large HH:MM:SS, no redundant Time heading | Date, network name or IP, optional second clock | Time not synced; show network state, no fake time |
| Weather | Temperature + icon | Feels-like, humidity/wind as enabled, 2–3 day compact forecast | Last valid sample age, stale chip |
| Power | Current planned status and next planned change | Today/tomorrow; observed row + source/coverage when available | Plan not live; no data / unknown distinctly labelled |
| Voltage | Large voltage and 1/3-phase tiles | Last sample age, phase selection and min/max if already collected | Sensor offline, last reading marked stale; not 0 V |
| SvitloBot | Local power state / since | Source and report status, last response | Unknown local state vs failed delivery |
| Rates/crypto/fuel | Compact unit-labelled rows | Provider and sample age | Missing value shown as dash; never zero substitute |
| Diagnostics | Connectivity / boot health | Heap, stack, last errors, build | Clear reason and action, no secret values |
| Update notice (#33) | New version and short action | IP address on own line, dismiss after 8 s | Suppress if alert/unknown/test; never install automatically |

### Power screen wireframe (concept, not a screenshot)

    POWER · group 3.1             18:42
    PLAN: OFF       next 20:00
              00   06   12   18   24
    Planned   [----+----+----+----]
    Observed  [----+----+----+????]
    ON  9h   OFF  7h   UNKNOWN  2h
    Shelly · last seen 12s · coverage 89%
    --------------------------------
    Persistent alert status / source

Use paired visual bands, aligned time axes and explicit legend: solid ON, distinct OFF, outlined or hatched unknown; status labels and icon accompany color. The numbers above are illustrative, not measured. Display today's partial coverage only to current time; future observed slots stay blank. If 24 cells are too dense for 240 px, retain existing grid/list as alternate layouts and offer a two-band compact overview rather than squeeze text. Compare actual against *the plan version known at that time*, or label current-plan comparison; do not imply retrospective schedule accuracy without version history.

Visual tokens: one dark neutral background; high contrast primary text; muted secondary metadata; consistent 8 px margin/4 px spacing; separate status vocabulary (normal, warning, stale/unknown, disabled). Existing alert colors remain reserved for their defined alert semantics. Avoid using the same palette for ordinary convenience widgets in a way that competes with alerts. Ensure text width for UA/RU/EN, long city/hostname, IPv4, three-digit voltage, negative values and long version. Render screenshots with existing host rendering code and reference data for each board orientation; test on LCD in day/night conditions. Pixel/golden comparisons plus manual legibility review. No claims about the live display until inspected.

## 5. Web UI design

Keep the single compressed offline-capable page and current language support. webui.html:113–123 already has Status, WiFi, Place, Screens, Weather, Rates, Brightness, Alerts, Power, SvitloBot, System; avoid increasing top-level navigation count. Proposed grouping (desktop sidebar or mobile horizontal/stacked groups using existing CSS, no framework):
- Overview (Status): device/firmware/connection, source health cards, last update age and short error explanations; diagnostics collapsed by default.
- Device: Wi-Fi, Place, Screens, Brightness.
- Data: Weather, Rates, Power (Shelly subsection), SvitloBot; keep Rates independent as already implemented.
- Alerts: dedicated settings with clear independent official-channel disclaimer.
- System: updates, backup/import/export, password, recovery. Destructive actions separated and confirmed.

Screens tab: existing order controls retained; add compact numbered preview, move up/down (keyboard accessible), reset order, per-page enable and optional duration after memory review. Keep Shelly and SvitloBot adjacent by default without overriding user order. Preview should be browser-side and not force repeated device screen switches. Status cards show states OFF/DISABLED, WAITING, OK, STALE, ERROR, UNSUPPORTED using text + icon, last success vs last attempt; hide compile-disabled settings but explain current build capabilities. Settings tabs use one clearly labelled Save per logical section, dirty-state and revision conflict handling; avoid full reload that loses unsaved changes. Network/OTA changes show expected reboot and reconnect instructions, new hostname and fallback IP.

Accessibility: visible focus, labelled form fields, 44 px touch targets where possible, mobile width 320/360 px with no unintended horizontal overflow, contrast, no color-only status, UA/RU/EN completeness, error shown next to field plus accessible toast. Test stale async response, no internet, hidden tab, two clients, firmware upload abort, wrong board and recovery AP. UI source modularization must regenerate and verify webui.h with gzip_webui.py; compressed size budget is part of CI. Do not add web assets fetched from CDN at setup time.

## 6. Release and validation plan

### 0.6.1 — reliability/qualification (P1)
1. #29 merged. Re-review exact #31 after green integration CI; verify NoPower and legacy strict logs, reset/clock fixtures, distinguish attempts/success evidence.
2. #32: accept or revise documented short-name tradeoff; verify case-insensitive names, old custom names, restored backup and real mDNS/reconnect/HTTP Host.
3. #33: correct reminder state/priority/alloc behavior; run host rendering and resource comparison.
4. Merge only individually reviewed changes with current-base CI; run integration CI on immutable combined commit. A green separate PR is not combined qualification.
5. Build approved candidate once; record SHA256/board/profile/build commit; backup settings and prepare recovery before owner-controlled lab OTA. No changes to public stable catalogue until qualification/owner release decision.
6. Run exact candidate on Ultra ESP8266 Shelly and at least SDC2 tested device/profile where available. Other hardware stays test-only until exact-board qualification. Normal/slow/bad network 31-minute runs with strict qualification; separate long soak >=24h, including all configured optional features and UI use. Do not treat several short runs as one continuous soak; resets invalidate continuous result.
7. Verify update/rollback/recovery, source errors and reconnect, flash/RAM/stack gates; preserve independent official warning channel. Publish evidence and promote exactly tested bytes. No release based on source review alone.

### 0.6.2 — measurement and UX
A02/A03/A04/A06/A07/A09/A10/A13/A15/A16 in small reviewed changes; F01/F02/F03/F05; improve common display tokens and Web UI grouping. Prioritize bounded source-health reporting and power evidence. Measure before adding optional runtime state. Include F09 MQTT-01–04 as an opt-in feasibility/MVP track only after the 0.6.1 reliability gates; see [MQTT / Home Assistant proposal](proposals/MQTT_HOME_ASSISTANT_PROPOSAL.md).

### 0.7.x — optional extensions
A05 full CI-built provenance promotion; F04/F06/F07, then F08/F10 and extended F09 MQTT-05/06 only within resource and user-value gates. MQTT-07 qualification applies throughout. Keep ESP8266 lean; ESP32-first for memory-heavy opt-in features, without dropping ESP8266 support. Add board-specific qualification as hardware becomes available. Version numbers are proposed milestones, not commitments.

### Acceptance matrix (record exact commit, variant, SHA256, test environment and actual result)
| Gate | Requirement | Initial evidence |
|---|---|---|
| Source | All critical findings resolved or explicit owner-accepted exception | OPEN |
| Build | All 18 current environments + host tests + SDC2 installer; exact SHA | Individual CI evidence exists, integrated candidate NOT RUN |
| Resources | Existing >=8192 B slot reserve; 32768 B warning reviewed; no lowered memory guard; heap/stack/blocks measured | Candidate NOT RUN |
| Timing | Normal/slow/bad, valid >=30 min sample coverage each, alert lateness <=22000 ms, source health evidence | NOT RUN |
| Reliability | >=24h continuous candidate uptime, no reboot/Safe Mode; record error recovery and low-water marks | NOT RUN |
| Power | Shelly/ICMP loss, UPS, network loss, partial evidence, midnight/DST, plan change | NOT RUN |
| UI | 240x240 all languages, clock/alert/unknown, long text, browser mobile/desktop/offline, no overlap | NOT RUN |
| Settings | Old backup, custom hostname, save conflict, fault injection on test unit, no secret leaks | NOT RUN |
| OTA | Wrong board rejected, interrupted transfer recovery, verified correct image, settings retained, rollback tested | NOT RUN |
| Release | Tested artifact digest/provenance, stable/beta lists consistent, board qualification status, release notes | NOT RUN |

### Definition of done for implementation PRs

Each PR references audit IDs, scope, exact base/head, why it is needed, before/after resource delta, affected variants, test commands and actual results; state NOT RUN if no device evidence. Preserve backwards compatibility or document migration, add negative cases, do not relax security/memory/alert priority to gain features. Record screenshots only when generated from the actual renderer or explicitly marked mockup. Add release/roadmap notes once agreed. No unrelated cleanup, no build/OTA/release by this documentation PR.

## 7. References for developers

Baseline source: [MiniClient.cpp](../src/MiniClient.cpp), [MiniMode.cpp](../src/MiniMode.cpp), [MiniPollPolicy.h](../src/MiniPollPolicy.h), [TlsGate.h](../src/TlsGate.h), [WifiReserve.h](../src/WifiReserve.h), [WebPortal.cpp](../src/WebPortal.cpp), [Settings.cpp](../src/Settings.cpp), [Net.cpp](../src/Net.cpp), [MiniUpdateCheck.h](../src/MiniUpdateCheck.h), [webui.html](../src/webui.html), [platformio.ini](../platformio.ini), [CI](../.github/workflows/ci.yml), [Release](../.github/workflows/release.yml), [LOAD_TIMING](LOAD_TIMING.md), [BUILD](BUILD.md), [ROADMAP](../ROADMAP.md), [README](../README_EN.md), [stable manifest](../firmware/latest.json).
Related reviews: #29 merged; #31 qualification; #32 hostname; #33 reminder. Avoid duplicating those branches; use their current review threads for immediate fixes, then create narrowly scoped follow-up PRs using IDs above.
