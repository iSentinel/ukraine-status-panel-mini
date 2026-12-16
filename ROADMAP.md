# USP Mini roadmap

Goal of 0.6.0: one firmware with the Ukraine Status Panel features for every
device that smalltv-mod supports. 0.6.0 is the stable public version since
2026-12-15. The full 0.6.0 development log (RC1 to dev14)
is kept in [docs/history/ROADMAP-0.6.0-log.md](docs/history/ROADMAP-0.6.0-log.md).

## Devices

| Device | Chip | Build | First install | Status |
|---|---|---|---|---|
| SmallTV (first version) | ESP8266 | `usp_mini_release*` | stock web update | same image as Ultra; not tested on hardware |
| SmallTV-Ultra | ESP8266 | `usp_mini_release*` | loader, then web update | in daily use (lab cube); 0.6.0 24-hour run in progress |
| SDPro Smart Weather Clock | ESP8266 | `usp_mini_release*` | loader renamed `SDP_…`, then web update | same image as Ultra; not tested on hardware |
| SmallTV ESP32-C2 | ESP32-C2 | `usp_mini_c2*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV SDC2 board | ESP32-C2 | `usp_mini_sdc2*` | CAW Clock installer or serial | released in 0.5.x; 0.6.0 works for a tester |
| NM-TV-154 | ESP32 | `usp_mini_nmtv*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV Pro | ESP32 | `usp_mini_pro*` | serial header, factory image | builds; not tested on hardware |
| SmallTV Pro GM32-N16 / V05-23 | ESP32 family (to verify) | `usp_mini_pro_n16*` (proposed, not built) | UART intake/recovery first | PLANNED; ordered, in transit; exact revision and flash capacity unverified |

Planned hardware intake: [GM32-N16 qualification plan](docs/HARDWARE_PRO_N16_QUALIFICATION.md) (HW-PRO-N16-01–04). Verify the delivered module, physical flash, partition layout and pinout; capture two matching stock backups before experimental flashing. Keep the existing Pro build and release manifest unchanged until the new revision is qualified. If another board arrives, classify it independently. No new release target or image is available for N16 yet.

Each existing build target has three builds: full, `_noshelly` and `_nopower`. The ESP8266
install steps are in [INSTALL_EN.md](INSTALL_EN.md), the SDC2 steps in
[INSTALL_SDC2_EN.md](INSTALL_SDC2_EN.md), the C2, NM-TV-154 and Pro steps in
[INSTALL_ESP32_EN.md](INSTALL_ESP32_EN.md). Devices without a test on
hardware are released marked "not tested, at your own risk" (README table).
Web updates are on for every board; each update file is still checked for
its board, memory layout and integrity before it is installed.

## Next steps, in order

1. Done: the release set of 0.6.0 is in `firmware/0.6.0/` (built from
   27d7c46: 15 panel images, loaders, 3 factory files) with the update
   lists in `firmware/`. It holds the features added on 14 December (the
   nearest target, fuel prices, the Weather tab and the fixes found by the
   load tests).
2. Done: the exact ESP8266 release file on the cube. Load tests of 15 and
   30 minutes: no restart, 1052 loads of the settings page without a
   failure (lowHeap 7264 B, lowBlk 6616 B, contstk 976 B). In progress:
   the 24-hour run of the same file, started 2026-12-14 21:51 Kyiv time.
   Earlier test builds: 7 h 40 min on the cube without a restart; SDC2
   tester: 11.6 h, every source answered.
3. Done: merged into `dev/0.6.0` and `main` and released as v0.6.0 on
   2026-12-15. Panels are offered 0.6.0 from the lists on `main`.
4. After the release: test on real hardware whenever a C2, NM-TV-154,
   Pro, first SmallTV or SDPro owner can help, and change its status in
   the README tables. A board counts as tested only with a test of the
   exact 0.6.x file on that board; the passing offline checks of the
   release files (sizes, checksums, board marks) are not such a test.
5. In progress, 0.6.1: fixes from the review of 0.6.0 (15.12.2026).
   Fuel collector: `robots.txt` answers "no access" and "too many
   requests" no longer allow reading, broken kept prices no longer stop
   a run, too long answers are refused. Fuel screen: each chain is
   coloured by the time it was really read, not by the time of the file.
   CI: every build must leave 8 KB of its flash slot free and warns below
   32 KB (NM-TV-154 full build has 19,808 B free in 0.6.0).
   Fuel publisher: the job on GitHub and the timer at home may publish at
   the same moment; each now merges with the file published at that
   moment and pushes only in place of that commit (`--force-with-lease`),
   so neither replaces newer prices with older ones.

From the same review, in progress: from 0.6.1 on, boards not tested on
hardware (C2, NM-TV-154, Pro) keep 0.6.0 in their release lists and get
new releases only through the test lists (docs/BUILD.md, "Boards not
tested on hardware"). Planned after 0.6.1: signed records that tie each
release file to its source and build tools; measured request times and
alert check gaps with every optional screen on and a slow network.

Ideas from the second review (15.12.2026), not started, each needs room
on NM-TV-154 first: a size report per build (which parts of the program
grew); outage statistics for the day from the existing power history;
cost of running a generator from the fuel price; a diagnostics screen;
a local `/api/widgets` for values from a home server. A second fuel
source with daily average prices (AZS24 open data, CC BY 4.0) would be
a separate file beside `fuel.json`, never mixed into it, because an
average over stations is not the price of a chain.

## Hardware Lab — planned parallel development

[Hardware Lab specification](docs/HARDWARE_LAB_PROPOSAL.md), LAB-01–06: separate browser-based USB/UART diagnostics, read-only chip and flash identification, double local backup and SHA-256 verification, offline partition inspection, independent diagnostic firmware with UART JSONL reports and board-specific display/touch tests, gated flashing and stock recovery. Start read-only work before the incoming GM32-N16 arrives; no public experimental image or write workflow until recovery and hardware qualification. Reuse the existing browser flasher infrastructure without changing stable release manifests or increasing production firmware size. Support other ESP8266/ESP32-C2/ESP32 boards incrementally, with unknown boards identification-only until verified.

## Modular product evolution — proposed milestones

See [modular product evolution](docs/MODULAR_PRODUCT_EVOLUTION.md) for OPT-01–07 and F11–F24: measured resource reporting, source scheduling, scratch-buffer lifetime, reusable display primitives, compact Web UI/status, capability metadata and build-time feature composition. Extend the existing functional backlog with Studio widgets, event-aware rotation, history, UPS/HA/CI dashboards, notifications, simulator, fleet inventory, optional BLE/media, timers, recovery, energy statistics and energy saving. Reuse F01–F10, MQTT, SCN and LAB work rather than duplicate it. Proposed sequence: 0.6.1 stability/resource baseline; 0.6.2 core features and measured optimization; 0.6.3 candidate hardware qualification/TC14 investigation; 0.7.x optional modular features; 1.0.0 qualified profiles and stable delivery/recovery. Milestones depend on measured resource and hardware gates; no fixed release promise. Heavy features are Pro-first, native functionality remains autonomous and ESP8266 support is retained.

## Rules that stay

- The panel reads its data itself; no extra server is needed.
- Certificate and host name checks stay on for every HTTPS source.
- Alerts come first: no other request may delay an alert check.
- Do not lower the memory limits in `TlsGate.h` and `WifiReserve.h`
  without measurements on the device.
- The panel is not the only alert channel: keep the official alerts on.
