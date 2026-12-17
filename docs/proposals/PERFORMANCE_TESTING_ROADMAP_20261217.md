# USP Mini — performance, resource budgets and integration testing

Date: 2026-12-17. Status: proposed for owner review. Tracking: [#86](https://github.com/iSentinel/ukraine-status-panel-mini/issues/86).

This is a documentation-only follow-up to [the architecture audit](../REVIEW_ARCHITECTURE_UX_ROADMAP_20261215.md) and [ROADMAP.md](../../ROADMAP.md). It does not authorize firmware changes, OTA, publication, removal of existing features or a version commitment. All targets are proposed, not measured improvements.

## Evidence and scope
Follow-up to the 2026-12-15 architecture audit (A03/A04/A07/A09/A14/A15/A16) and new PRs #71–77/#80–82/#85. Not a request to rewrite the firmware or add more feeds before 0.6.1 qualification. Main 8229efe CI 50029290460: 22/22, 99 host test files passed. Full-profile BIN/slot/free bytes from build logs: Ultra 905728/1044464/138736; Pro 1564432/2228224/663792; SDC2 1561856/1572864/11008; C2 1561792/1572864/11072; NM-TV 1564464/1572864/8400 (only 208 above mandatory 8192). Ultra dev2 reported 948 B contstk minimum; #57 mitigated, final qualification #83 open. These are different resource constraints; do not equate free flash with heap. No independent physical measurements in this review.

## Stage 0 — stabilize and baseline
- [ ] Update ROADMAP: #57 closed -> #83 final qualification; #51/#54/#61 implemented; distinguish active feature PRs from postponed ideas; retain #42/#68/#79 and release owner gate. Land #81 after exact-head green checks; integrate one effective flag resolver with #77/#82, avoid contradictory inherited flags, use actual compiler definitions and embedded page checks. Rebase each feature individually; measure combined 17 panel envs, not sum individual deltas.
- [ ] Record per-board/profile manifest: BIN SHA, tool versions, flags, partition, .text/.rodata/.data/.bss/IRAM, top symbols and compressed web bytes, RAM/heap and largest block, contstk where applicable. Track deltas versus immutable base; account for __TIME__ nondeterminism. No reduction of existing 8192 B gate, 32768 B warning, TLS reserve or security checks. Proposed engineering target for constrained full images: first gain >=16 KiB free, then aim at 32 KiB without removing existing owner-approved features; target, not release guarantee.

## Stage 1 — speed and size experiments (separate A/B PRs)
- [ ] Build-time feature elimination across firmware, UI HTML/CSS/JS, strings, icons, settings and status. #81 is foundation. Generate public capability matrix, document unsupported vs disabled, preserve unknown screen bits and settings across full/reduced migration. Minify only deterministic generated web assets; verify all languages, gzip and incremental dependency graph. Profile font/icon assets via MAP, deduplicate glyphs/bitmaps only if measured; retain UA/RU/EN and readable rendering. Compare -Os/-Oz where supported and LTO in isolated toolchain matrix, no blanket flags; check timing, stack, IRAM and image integrity. No partition changes or insecure TLS shortcuts.
- [ ] Replace global revision-triggered repaint with per-view dirty keys (e.g. #85 clock temperature rounded value/freshness, separate Weather2/air). Count changed pixels/rectangles, SPI time and loop latency. No full framebuffer on ESP8266; 240x240 RGB565 alone needs 115200 B. Benchmark dirty rectangles, glyph caching, bus batching, avoid allocation during draw. Repaint whole screen only when needed; preserve alert footer/priority, touch/rotation/brightness.
- [ ] Measure DNS/TCP/TLS/HTTP/parse/render phase p50/p95/max and deadline/fairness; existing alert-first scheduler is not preemptive. Shared bounded request budget and per-source backoff/jitter, one in-flight expensive operation, no tight retries, no optional request if alert window insufficient. Avoid extra fetch on screen/config toggles; compact cache + displayed values, independent source revision/freshness. Optional MQTT #74 needs real nonreading broker/partial-send timing; do not assume mock proves core behavior. Measure adaptive polling/compact status, bound multi-tab/slow client operations (#79); preserve full status/export for compatibility. Keep standalone operation; any local gateway strictly optional, never required for alerts.
- [ ] Heap/stack: map largest transient buffers and ownership; reuse bounded scratch only when lifetimes disjoint, stream selective JSON and bounded status, avoid repeated String concatenation and duplicate parse trees. No new unbounded alloc, avoid moving heap pressure to stack. Prove allocation-failure recovery; compare maxblk/lowBlk under concurrent load, #83 gates. Use per-board measured reserve, not total RAM. Keep diagnostics sampled/opt-in with zero network overhead when disabled.

## Stage 2 — missing integration coverage (existing helper tests are not replaced)
- [ ] P0: scheduler and alert end-to-end deadline + last-good age under Wi-Fi loss/DNS/TLS timeout/partial body/slow reader, multiple optional providers, malformed or stale replies, retry storm; fake clock/wrap + isolated physical network. Existing 22000 ms late and 60 s good-age qualification gates remain; report source outage separately, never infer clear from missing data.
- [ ] P0: HTTP portal auth/early receive caps #79, actual ESP8266/ESP32 route integration, multitab/slow clients, truncated/malformed bodies and recovery, OTA streaming unaffected; #80 host crypto tests don't certify wiring. OTA/reset/power interruption and signed manifest/board/profile/hash mismatch, rescue rollback and RTC journal #66/#42 (exact final image, authorized isolated lab). #83 stack and 24 h soak.
- [ ] P1: real per-profile config save/export/import/reboot/upgrade/downgrade (old settings and unknown feature fields), preserve rotation and secret handling, persistence failure injection, all supported languages and feature combos; browser/API contract with missing capability/status, not just static string tests. #81 test HTML include change and cut/full flag toggle in actual incremental builds; verify no zero-test green and no mutated artifact publishing.
- [ ] P1: Weather2 rate, failed server, main/second-place changes, stale/cache recovery, combined layouts, DST/clock/NTP transitions; #84 covers one device normal rate scenario only. Screen rendering golden or geometry tests for 240x240 across UA/RU/EN, both date layouts, long text, negative/invalid numbers, alert overlay and brightness; #85 tests freshness/dirty key independent of other updates.
- [ ] P1: power schedule midnight/DST, gaps/unknown and plan vs observed/IP estimate, Shelly timeout and SvitloBot accepted vs unsent, stale/clear, overflow/wrap. Rates/fuel average age per source, no stale calculator, partial/error responses. MQTT discovery cleanup, retries, heap refusal, partial send and retained state, credentials/export; widgets TTL/wrap/oversize/auth; sports missing/invalid upcoming event, season rollover, freshness and timezone. Test actual wiring with mocks and on suitable devices, not just pure helpers. Add sanitizers/UBSan and bounded parser fuzzing on host, targeted coverage report for critical functions (no global percentage as sole gate).

## Stage 3 — product direction after measured headroom
Pro (large Flash) is candidate for advanced optional features after hardware qualification; Ultra has Flash headroom but scarce runtime RAM, prioritize efficient clock/weather/power and guarded integrations; SDC2/C2/NM-TV require strict profile budgets. Keep same core and capability registry, preserve official independent alerts; no mandatory server or paid provider. Add optional compact local home-dashboard feeds via existing widgets instead of many new provider clients (UPS/HA temperature/power), user-selectable summaries and low-cost health diagnostics. New board N16 and hardware lab intake remain roadmap work; do not infer stock hardware from listing. Prioritize reliability and responsiveness over more sports/data sources. New features must show marginal resource cost, disabled behavior and integration test plan.

Acceptance: compare baseline and candidate on same hardware/settings/network, record exact hashes and reproducible test command; proposed performance goals p95 repaint/portal response at least 20% better where measured hotspot permits and no regression in alert deadline/age, low heap/maxblk/contstk or existing feature behavior. Split into small measurable PRs, choose changes from measured hotspots rather than guessed savings. No firmware flash, release, production router change or settings change authorized by this issue.

## Delivery sequence and ownership

| Proposed milestone | Deliverable | Dependency |
|---|---|---|
| 0.6.1 | Stabilization and exact-image release qualification | #42, #83; owner release approval |
| 0.6.2 | Resource baseline and measured Flash/heap optimization | #81, #82, unified flag resolver; per-profile integration |
| 0.6.3 | Performance and scheduling experiments | Phase measurements; no alert regression |
| 0.6.4 | Integration/fault injection and hardware matrix | #79 and exact-image fixtures |
| 0.7.0 | Incremental shared core and capability registry | Proven resource savings, backward compatibility |
| 0.7.x | Optional smart-home/power features and additional boards | Measured headroom, hardware qualification |
| 1.0.0 | Stable qualified platform | Owner decision and complete release evidence |

Versions are suggested sequencing only; the existing ROADMAP and owner priorities govern implementation. No need to defer critical regression tests until 0.6.4: every implementation PR must carry its own tests.

## Platform strategy

| Board family | Full-profile free flash (B) | Headroom above 8192 (B) | Proposed focus |
|---|---:|---:|---|
| ESP8266 / Ultra | 138736 | 130544 | Runtime memory, stack, TLS and responsive partial rendering |
| Pro | 663792 | 655600 | Optional advanced integrations after hardware qualification |
| C2 | 11072 | 2880 | Code/assets elimination, measured profile budgets |
| SDC2 | 11008 | 2816 | Code/assets elimination and exact-image qualification |
| NM-TV-154 | 8400 | 208 | Highest priority for Flash savings; no blanket feature expansion |

For constrained boards the proposed extra savings to reach 16 KiB are 7984 B (NM-TV), 5376 B (SDC2), 5312 B (C2); to reach 32 KiB: 24368 B, 21760 B, 21696 B. Do not claim these amounts have been achieved. Build variants and physical boards are distinct; prove runtime memory independently.

## Proposed feature backlog after stabilization

- Adaptive Performance Manager: explicit deferral reasons, bounded memory-aware optional work, adaptive status polling, no change to alert priority or trust policy.
- Home Dashboard: reuse widgets for UPS, battery charge, home temperature and energy values from an optional local HA/server bridge; do not require a gateway for existing functions. Test stale/unknown/invalid data, auth and reconnect. Avoid independent clients for every sensor.
- Power Dashboard: observed versus planned outages, daily coverage and clearly marked IP-based estimates, UPS runtime and Shelly/SvitloBot diagnostics. Do not claim exact continuous measurements from sampled bins.
- Self Diagnostics: source freshness, status, bounded timings, memory, Wi-Fi recovery, reset causes. Compact status endpoint optional and backward compatible; opt-in sampling rather than always-on verbose telemetry.
- Smart Rotation: user-controlled order, skip unavailable optional screens only if explicitly configured, compact combined views, alert screen always preempts. Preserve unknown screen IDs across reduced profiles.
- Hardware Lab and N16 intake: inspect stock and board identity read-only, retain verified recovery path and exact image evidence; no assumption that hardware matches listing, no unapproved flash.
- Sports/events remain low priority; reuse compact calendars and cached snapshots, no live high-frequency polling on constrained devices.

## Test execution policy

Use exact immutable head and base, clean or explicitly incremental builds, retain tool and artifact hashes; separate build success, host logic, browser/API, fault injection and actual hardware evidence. Host ASan/UBSan and parser fuzzing must stay out of release images. A skipped test is not a pass, and an empty run fails. Add cases for simultaneous optional providers, low heap, repeated reconnect, malformed/truncated streams, timer wrap, DST, midnight, allocation failure, and actual hardware I/O deadlines. Keep official alert channels independent. No release or deployment from this document alone.
