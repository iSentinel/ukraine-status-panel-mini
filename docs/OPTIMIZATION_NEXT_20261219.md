# Next optimization work — 2026-12-19

Scope: USP Mini, issue #86. Snapshot of main `17251d2`, CI run
[50536179209](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50536179209),
19/19 checks passed. This is a development plan, not a release approval.

## Resource baseline

Bytes from CI's firmware binary/OTA slot and static RAM reports, not
runtime free heap. The existing 8 KiB hard floor and 32 KiB warning
remain; aim first for 16 KiB on every constrained profile, then 32 KiB.
Do not change partitions or remove an owner-approved feature silently.

| Build | BIN (B) | OTA slot (B) | Free slot (B) | Static RAM (B) |
|---|---:|---:|---:|---:|
| `usp_mini_sdc2_noshelly` | 1,561,488 | 1,572,864 | 11,376 | 40,254 |
| `usp_mini_c2_noshelly` | 1,561,408 | 1,572,864 | 11,456 | 40,254 |
| `usp_mini_nmtv_nopower` | 1,559,680 | 1,572,864 | 13,184 | 54,475 |
| `usp_mini_nmtv_noshelly` | 1,558,096 | 1,572,864 | 14,768 | 54,275 |
| `usp_mini_sdc2_nopower` | 1,557,696 | 1,572,864 | 15,168 | 40,582 |
| `usp_mini_c2_nopower` | 1,557,616 | 1,572,864 | 15,248 | 40,582 |
| `usp_mini_release` | 953,280 | 1,044,464 | 91,184 | 40,784 |
| `usp_mini_release_noshelly` | 943,760 | 1,044,464 | 100,704 | 40,512 |
| `usp_mini_release_nopower` | 923,904 | 1,044,464 | 120,560 | 39,972 |
| `usp_mini_pro` | 1,605,952 | 2,228,224 | 622,272 | 55,075 |
| `usp_mini_pro_noshelly` | 1,596,512 | 2,228,224 | 631,712 | 54,955 |
| `usp_mini_pro_nopower` | 1,575,952 | 2,228,224 | 652,272 | 54,683 |

## Independent work through 23 December

1. PR #157: independent dirty keys for weather views. Host test covers
   primary, secondary and combined changes. Verify full CI and measure
   full redraw count / duration on device, separate from alert redraws.
2. Size evidence: reuse `tools/compare_build_size.py` (PR #117), not a
   duplicate analyzer. Persist per-build machine-readable BIN, slot,
   margin, .text/.rodata/.data/.bss, gzip page and top symbol deltas.
   First compare the six constrained C2/SDC2/NM-TV profiles on equivalent
   toolchains. Investigate actual largest symbols, unused UI routes,
   duplicated literals, assets and linked features; change one item per PR.
3. #141 / #152: investigate the ESP8266 empty plain-body copy (reason 3).
   Reported diagnostic samples had 8192 byte bodies and largest free
   blocks of 23,304–29,632 B at record time. This does not establish
   allocation failure or a specific cause. Audit the exact core request
   parser and string ownership; separate allocation, copy, timing and
   transport errors. Prepare deterministic boundary tests and bounded
   diagnostics only. Do not relax authentication, TLS or request limits.
4. #130 / #156: provenance review and test collector rejection cases.
   The home build-VM legacy checkout was identified; changing its cron
   or publishing requires owner approval. The scheduled pipeline also
   reported no current average prices; investigate date/coverage without
   accepting stale or incomplete records.
5. #108: prepare real-broker test scripts and bounded examples for
   Home Assistant, UPS and ServerLab; verify reconnect, retained values,
   unavailable states and malformed input without requiring hardware for
   the scripted portion. Do not enable MQTT by default.

## Hardware-dependent gates (not closable by host tests)

- #83: 24-hour exact release image run, stack, TLS and alert timing.
- #141: repeated authenticated boundary requests, valid save/read-back,
  RST/timing characterization and idle recovery on exact PR head.
- #146: 24-hour monobank direct TLS with at least 20 successful updates
  and network-loss / 429 / resource-pressure cases; keep default off.
- #108: real broker/HA runtime and soak with alert priority and reserve
  checks. #136: ESP32 board-dependent parser work, deferred by owner.
- #66: Wi-Fi journal remains post-0.6.1 and draft per existing decision.
- No first-install or OTA promotion without exact hardware evidence and
  owner release authorization.

## Next iterations

| Priority | Change | Acceptance |
|---|---|---|
| P0 | Flash/ELF baseline and per-change deltas | Existing floor enforced; no hidden profile loss; first target 16 KiB free, next 32 KiB |
| P0 | Alert and web latency / TLS investigation | Existing reserve and alert gates unchanged; exact image evidence, report max/p95 and skipped checks |
| P1 | Incremental redrawing and dirty keys | Stable unchanged screen, no unnecessary hidden-data repaint; no regression in alert footer or clocks |
| P1 | Avoid temporary heap churn in HTTP/JSON and web UI | Bounded object lifetimes and parsers; measure largest free block, low-water heap, stack; no new unbounded buffer |
| P1 | Feature compilation and static resources | Verify per-profile routes, strings and assets are linked only when enabled; compare actual BIN and ELF |
| P2 | Split large modules as touched | No sweeping refactor; keep behavioral tests and ownership explicit, track size |
| P2 | Extend integrations via existing MQTT/API | External templates, documentation and capability matrix first, no required gateway |
| P3 | New UI/sports/hardware | After capacity and stability gates, owner decision and required board qualification |

A full 240×240 RGB565 framebuffer costs 115,200 bytes and is not
appropriate for ESP8266. Prefer fixed small drawing regions and direct
rendering. Do not treat a static size report as a heap/stack measurement.
Keep direct data fetching and TLS certificate/hostname validation.
