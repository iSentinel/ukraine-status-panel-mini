# Upstream smalltv-mod v3.19.0 review

Status: proposal for 0.6.2+; not a release blocker by itself. No firmware changes or hardware qualification claimed.

Sources: [release](https://github.com/giovi321/smalltv-mod/releases/tag/v3.19.0), [comparison](https://github.com/giovi321/smalltv-mod/compare/v3.18.0...v3.19.0).

## P0 — outbound HTTP reliability
Reference: [upstream #233](https://github.com/giovi321/smalltv-mod/pull/233).
Main TLS fetches already use `DeadlineClient` (`src/MiniClient.cpp`): a wrap-safe connection budget, then one shared HTTP budget across headers and body, kept across the ESP8266 HTTPClient clone. Remaining gap: `fetchShelly()` and `fetchSvitlobot()` still use plain per-operation timeouts. Audit those two first; do not assume the upstream bug exists elsewhere. Give them a wrap-safe overall deadline across headers/body and bounded retries; distinguish temporary no-data from EOF, timeout and truncation. Bound body/header sizes and allocations; preserve last good data with stale indication. Preserve TLS chain/hostname verification, admission gates, alert priority and cooperative scheduling. Do not conflate outbound parsing with inbound #79/#95.
Acceptance: deterministic tests for split headers/body, delayed chunks, premature EOF, stalled peer, oversized response, timer wrap and recovery; run on ESP8266 and applicable ESP32 targets. Record heap, largest block, stack and alert latency; no threshold relaxation.

## P1 — low-memory validation
Reference: [upstream #231](https://github.com/giovi321/smalltv-mod/pull/231). Upstream reports 3.1 KB versus up to 12.4 KB for theme validation; not a USP measurement.
Audit screen/configuration validation and future widgets (#77); validate incrementally before allocation, avoid simultaneous large objects, retain prior valid configuration on failure. Do not introduce a theme engine merely to reuse this approach. Test validation/load parity, malformed input, allocation failure, rollback and repeated operations. Measure actual target peak RAM and fragmentation.

## P2 — location privacy
Reference: [upstream #230](https://github.com/giovi321/smalltv-mod/pull/230). For future configurable external data sources only: explicit opt-in per source and destination host, default deny, revoke on host change/delete/reset, reject ambiguous URLs and prevent redirects from bypassing consent. Do not change existing weather behavior silently. Test no transmission before consent and after revocation.

## P2 — SDC2 documentation
Reference: [upstream #235](https://github.com/giovi321/smalltv-mod/pull/235). Review CAW Clock >=1.4.0 installer layout; independently verify board identity, partition offsets, recovery and migration before changing supported flashing instructions. Upstream reports an unresolved SDC2 post-save responsiveness issue ([upstream issue 223](https://github.com/giovi321/smalltv-mod/issues/223)); investigate independently if reproduced. Keep C2 hardware hold and existing migration gates.

## Delivery and licensing
Split implementation into small PRs after auditing existing code; coordinate with #86, #83, #95 and #98. Require green exact-head CI on all active profiles, at least 8192 B free app-slot, existing heap/stack/TLS gates, and target evidence for network changes. No OTA or release as part of this proposal. Record upstream tag, exact commit and license before copying any code. The release states WTFPL for v3.19.0 and announces PolyForm Noncommercial 1.0.0 for the first release after 2026-12-21; verify licensing separately for future versions. Prefer independent adaptations.
