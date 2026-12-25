# USP Mini roadmap

Goal of 0.6.0: one firmware with the Ukraine Status Panel features for every
device that smalltv-mod supports. 0.6.0 is the stable public version since
2026-12-15. The full 0.6.0 development log (RC1 to dev14)
is kept in [docs/history/ROADMAP-0.6.0-log.md](docs/history/ROADMAP-0.6.0-log.md).
The next version is 0.6.1.

## Devices

| Device | Chip | Build | First install | Status |
|---|---|---|---|---|
| SmallTV (first version) | ESP8266 | `usp_mini_release*` | stock web update | same image as Ultra; not tested on hardware |
| SmallTV-Ultra | ESP8266 | `usp_mini_release*` | loader, then web update | in daily use (lab cube); 0.6.0 tested on hardware |
| SDPro Smart Weather Clock | ESP8266 | `usp_mini_release*` | loader renamed `SDP_…`, then web update | same image as Ultra; not tested on hardware |
| SmallTV ESP32-C2 | ESP32-C2 | `usp_mini_c2*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV SDC2 board | ESP32-C2 | `usp_mini_sdc2*` | CAW Clock installer or serial | released in 0.5.x; 0.6.0 works for a tester |
| NM-TV-154 | ESP32 | `usp_mini_nmtv*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV Pro | ESP32 | `usp_mini_pro*` | serial header, factory image | builds; not tested on hardware |

The boards have three builds: full, `_noshelly` and `_nopower`. From
0.6.1 the NM-TV-154 has only `_noshelly` and `_nopower`: its Shelly build
is no longer made, to keep room in the flash (PR #109). The ESP8266
install steps are in [INSTALL_EN.md](INSTALL_EN.md), the SDC2 steps in
[INSTALL_SDC2_EN.md](INSTALL_SDC2_EN.md), the C2, NM-TV-154 and Pro steps in
[INSTALL_ESP32_EN.md](INSTALL_ESP32_EN.md). Devices without a test on
hardware are released marked "not tested, at your own risk" (README table).
Web updates are on for every board; each update file is still checked for
its board, memory layout and integrity before it is installed.

## 0.6.0: done

- Released as v0.6.0 on 2026-12-15 (built from 27d7c46): 15 panel
  images, loaders and 3 factory files in `firmware/0.6.0/`, update lists
  in `firmware/`.
- Tested on hardware: Ultra (load tests of 15 and 30 minutes, 1052 loads
  of the settings page without a failure; earlier test builds ran 7 h
  40 min without a restart) and SDC2 (a tester, 11.6 h, every source
  answered). The result of the 24-hour run of the release file on the
  Ultra (started 2026-12-14) was not written down here.
- Fixes from the review of 0.6.0 (15.12.2026), all merged into `main`:
  fuel collector and publisher (PR #22, #23, #27), the age of each fuel
  chain on the screen, the flash room check in CI (8 KB must stay free,
  a warning below 32 KB; PR #22), boards not tested on hardware held on
  0.6.0 and offered new versions only through the test lists (PR #28),
  signed release files (PR #30), request times and late alert checks
  measured under load (PR #29, #31).

## 0.6.1: in progress

Done in `main`:

- the agreed 0.6.1 part of the audit of 15.12.2026: update reminder on
  the screen (A12, PR #33); flash room checks (A15, PR #22, #37); no
  empty PLN row (CUR-01, PR #38); CI tests the exact commit (A06,
  PR #41); age of the last valid alert answer (A02, PR #44); checksum of
  the tested file checked against the published one (light part of A05,
  PR #47);
- new: second weather place (PR #39, #55), world clock screen (PR #49),
  the model in the automatic network name (PR #32, #46), place search
  abroad and the second search language (PR #36, #45), the reworked
  Weather tab (PR #56, #60), the build and the last Wi-Fi join failure
  on the setup screen (PR #43), the weather of the main place in the
  date line of the clock screen (PR #85, fix in PR #92);
- power and diagnostics, planned before for 0.6.2: planned against
  observed power and today's totals (F01, F02; PR #72, #100, #106),
  Shelly and SvitloBot diagnostics (F03, PR #71), a diagnostics screen
  (F05, PR #96), the cost of running a generator on the settings page
  (F08, PR #73);
- fuel: a second source with the daily average prices of Ukraine (AZS24,
  PR #76), published also when every chain fails (PR #112);
- off by default: MQTT and Home Assistant (outbound state, PR #74;
  inbound widgets, templates, notifications and discovery through PR #155,
  issue #108); the "Formula 1" screen (PR #75). Runtime qualification is
  tracked separately from the merged functionality; see the firmware matrix;
- alerts: a weather download starts only when it is expected to end
  before the next alert check, and a due alert check no longer waits for
  the 2 s pause after a download (PR #113, issue #110). A weather request
  that is slower than usual or fails can still delay an alert check;
- the web page leaves out the settings of features a build turns off
  (PR #81); a list of the features of each build (PR #82);
- tests: screen pictures against reference pictures (PR #101), the
  settings code, weather and Kyiv alert answers, web login, brightness
  rules and more browser tests (PR #67, #70, #78, #80, #88, #89, #94);
- test channel: 0.6.1-dev1 for Ultra and SDC2 (PR #53), 0.6.1-dev2 for
  ESP8266 and SDC2 (PR #65), tested on the Ultra.

Closed from the list before the release:

- Issue #57 (the lowest free stack on the ESP8266 fell to 384 B on
  0.6.1-dev1): closed on 2026-12-17. With PR #52 the Ultra on 0.6.1-dev2
  stays at 948–1120 B, the same range as 0.6.0. The final check with the
  release file moved to issue #83 (item 1 below).
- Issue #42 (the Ultra stayed in Wi-Fi setup mode for 24 minutes after a
  network update): closed on 2026-12-17. It did not happen again in 26
  updates and 15 restarts; the cause is not found. The Wi-Fi journal
  (PR #66) stays a draft until after 0.6.1; with it a new case can be
  read from `/api/status` and the issue reopened.
- `tools/build_release_set.py` on a test version (issue #54) and the page
  check of `tools/panel_stress.py` (issue #51), PR #63; more tests for
  both (issue #68, PR #103).
- Browser tests of the settings page in CI (PR #61).

Left before the release:

1. Issue #83: the final check of the stack, alerts and TLS on the ESP8266
   with the exact release file, with a 24-hour run.
2. Final release set: `tools/build_release_set.py` builds the whole set
   of the approved builds: `_noshelly` and `_nopower` for each of the
   five boards (ESP8266, SDC2, C2, NM-TV-154, Pro), the Shelly build only
   for the ESP8266 and the Pro, our loader and the three factory files.
   `tools/check_release_dir.py` checks the set. Ultra and SDC2 are offered
   0.6.1 in `latest.json`; C2, NM-TV-154 and Pro keep 0.6.0 in their
   release lists and get 0.6.1 only through their test lists
   (docs/BUILD.md, "Boards not tested on hardware").
3. Test the exact release files on Ultra and SDC2 and record them with
   `tools/record_tested.py`. The release is published only after the
   owner says so.

Open work after the release list was made (status audited 2026-12-19):

- Issues #115, #79, #95 and #105 are closed; PR #93 is merged.
  Closure does not replace the exact-release hardware gate in #83.
- Issue #141 and PR #152: reproduce the outstanding ESP8266 web-request
  memory and latency findings on the exact candidate; keep limits and
  alert priority unchanged. ESP32 bounded parser work #136 remains deferred
  until the board is available.
- Issue #146: Ultra monobank direct TLS is on in the panel builds of the
  source (owner's decision of 2026-12-23). The day-long run and the
  low-memory, lost-network and HTTP 429 checks remain before a release.
- Issue #130 and PR #156: fuel publisher provenance; the legacy home
  job was identified, but changing it requires the owner's decision.
- Issue #108: all planned MQTT phases are implemented in main; real
  broker, Home Assistant and long-run qualification remain.
- Issue #313: the alert map of Ukraine is in the Ultra builds only
  (docs/ALERT_MAP.md). The other boards get it after it has proved itself
  there; SDC2 has room for it after PR #312.
- Issue #86: [optimization work plan](docs/OPTIMIZATION_NEXT_20261219.md).
  First small code step is PR #157 (weather repaint invalidation).

## 0.6.2: measurements and ease of use

From the audit of 15.12.2026 ([audit](docs/REVIEW_ARCHITECTURE_UX_ROADMAP_20261215.md)):
A03, A04, A08 (advice to set a password on first start), A09, A10, A16,
the rest of A13 and A15 (a size report per build: which parts of the
program grew). Each of them needs room on NM-TV-154 first. The plan of
measurements, resource limits and tests for 0.6.2 and later is in
issue #86.

F01, F02, F03, F05 and F08, planned here before, are already in `main`
(see 0.6.1 above), and so is the second fuel source with the average
prices of Ukraine (docs/FUEL_PRICES.md).

The Home server screen and MQTT integration are implemented; see
[local API](docs/LOCAL_API.md) and the current [firmware matrix](docs/FIRMWARE_MATRIX.md)
for the per-build availability. Do not add widgets to constrained builds
without flash and runtime memory evidence. Issue #108 tracks acceptance.

## Postponed work, in order of priority

Agreed with the owner on 2026-12-17. Each item is a separate task with
its own pull request, resource check and test on hardware. Details are in
[docs/proposals](docs/proposals/README.md).

1. **Firmware for SmallTV Pro GM32-N16** ([qualification plan](docs/proposals/HARDWARE_PRO_N16_QUALIFICATION.md)):
   started. Intake as soon as the board arrives (photos, chip and flash
   size, two matching stock copies, a way back to the stock firmware),
   then the existing Pro firmware on it, and a build of its own only if
   the hardware differs. Not offered to anyone until it is tested on the
   board.
2. **Hardware Lab** ([proposal](docs/proposals/HARDWARE_LAB_PROPOSAL.md)):
   reading which board is connected without writing to it. Follows the
   N16 intake, which needs the same steps.
3. **Test the other boards on hardware**: C2, NM-TV-154, Pro, the first
   SmallTV and SDPro, whenever an owner of such a board can help. A board
   counts as tested only with a test of the exact 0.6.x file on it.
4. **MQTT and Home Assistant** ([proposal](docs/proposals/MQTT_HOME_ASSISTANT_PROPOSAL.md)):
   implemented through PR #155, off by default. Issue #108 tracks hardware,
   real broker and HA qualification. Keep current feature profiles and
   memory limits; add usage examples without expanding the firmware.
5. **Modular features F11–F24** ([proposal](docs/proposals/MODULAR_PRODUCT_EVOLUTION.md)):
   after size reports are collected per change (tool added in PR #117),
   so each step shows its cost.
   Splitting large source files (A14) goes only in small steps together
   with other work.
6. **Sports and events** ([proposal](docs/proposals/SPORTS_EVENTS_PROPOSAL.md),
   EVT-01–03, SPT-01–05): lowest priority. First step merged: the
   "Formula 1" screen, off by default (EVT-01, SPT-01 and the countdown
   of SPT-02; PR #75, [docs/SPORTS.md](docs/SPORTS.md)). The other steps
   start only after a separate owner decision and a stability and
   resource review.

7. **PC & Server Monitor (AIDA64 and other sources)**: future optional
   feature, approved for planning on 2026-12-22; not a release blocker.
   Reuse the Home server screen and MQTT/local widgets infrastructure
   where possible. First validate AIDA64 RemoteSensor HTTP (including
   whether `/see` is available and stable) on a real Windows installation.
   Alternatively use an optional Windows bridge reading
   `AIDA64_SensorValues` shared memory, publishing bounded telemetry via
   MQTT or local HTTP. Evaluate Rust for the bridge; keep the panel
   independent of a mandatory agent. Later consider LibreHardwareMonitor,
   HWiNFO, ServerLab, Proxmox and Home Assistant adapters.
   Show CPU/GPU temperature, load, clocks, power, RAM, storage and fans
   where available; missing or stale values must be visibly distinct.
   Initial targets (not measured): 128–256 B messages, <=256 B cached
   telemetry, <=512 B temporary buffer, 2–5 s updates, 15 s stale timeout,
   no periodic flash writes. No unbounded XML parsing on the panel.
   Off by default; preserve alert priority, TLS and Wi-Fi reserves, and
   all existing features. Require per-board size/RAM/stack reports,
   malformed/stale/offline tests and a 24-hour hardware soak before enabling.
   Implementation follows current optimization and a separate review.

### Backup source for outage schedules

Keep SvitloPulse primary. Reserve [outage-data-ua](https://github.com/uapowerguardkit/outage-data-ua)
for a future fallback when the primary schedule is unavailable or stale.
The firmware currently reads only SvitloPulse.

Before enabling fallback, verify the operator and group mapping, Kyiv date,
source timestamp and freshness. An upstream failure can leave an old file
online. Treat a missing day as unknown and never infer live mains status
from a schedule. Test Cherkasy group 2.1, missing tomorrow, stale data,
and recovery to the primary source. Measure heap, stack, flash and alert
latency with a bounded streaming JSON parser on ESP8266.

Version numbers are a plan, not a promise.

### Future enclosed display platforms (HW-XL, 2026-12-25)

Owner requested future planning only. No implementation or purchase commitment;
not a blocker for 0.6.1, 0.6.2 or 0.7.0. Prefer factory-enclosed devices with
larger displays, USB power and a documented custom firmware/recovery path.

| Candidate | Display | Proposed role |
|---|---|---|
| [Waveshare ESP32-S3-Touch-AMOLED-2.16](https://www.waveshare.com/esp32-s3-touch-amoled-2.16.htm) | 2.16", 480x480 AMOLED | Ultra 2; first investigation |
| Waveshare ESP32-S3-Touch-LCD-4B Smart 86 Box | 4", 480x480 | XL; first investigation |
| GUITION ESP32-4848S040 | 4", 480x480 | Alternative XL; wall-mount enclosure |
| Waveshare ESP32-S3-Touch-LCD-3.5-C | 3.5", 320x480 | Portrait LCD, SPI candidate |
| Waveshare ESP32-S3-Touch-LCD-3.5B-C | 3.5", 320x480 | Portrait LCD, QSPI candidate |
| Waveshare ESP32-S3-Touch-LCD-3.49B | 3.49", 640x172 | Bar under monitor |
| Waveshare ESP32-S3-Touch-LCD-4.3C-BOX | 4.3", 800x480 | Larger dashboard |
| M5Stack CoreS3 V1B | 2", 320x240 | Compact reference/alternative |
| M5Stack Tab5 | 5", 1280x720 | Max; ESP32-P4 + C6, separate feasibility study |

Candidate specifications and enclosure SKUs are preliminary, not verified
hardware support. Confirm factory enclosure, desktop mounting, USB flashing,
power supply, exact display/touch controller and pinout, flash/PSRAM capacity,
partition layout, SDK/library support, and recovery before buying or porting.
Prefer ESP32-S3 with 16 MiB flash and 8 MiB PSRAM where available.

- HW-XL-01: compare exact SKUs, documentation, price and availability; shortlist
  AMOLED 2.16 and LCD-4B first. Verify desk stand and power requirements.
- HW-XL-02: hardware intake, two matching stock backups where readable,
  documented recovery, display/touch/brightness/RTC/audio bring-up.
- HW-XL-03: board abstraction and resolution-aware layouts; reuse square
  screens at 480x480, adapt portrait and bar layouts separately. Preserve
  existing devices, feature flags and firmware-builder compatibility.
- HW-XL-04: evaluate AIDA64/FPS history, MQTT/HA widgets, multi-widget dashboard,
  detailed alert map, weather/currency, Shelly and outage charts, touch gestures
  and optional audio. AMOLED requires pixel shifting, dimming and idle blanking
  to mitigate burn-in without hiding active alerts.
- HW-XL-05: per-board CI, exact-image flash/RAM/PSRAM/stack/OTA reports,
  TLS internal-memory reserves, alert latency, network recovery, OTA rollback,
  display/touch acceptance and 24-hour soak. No public support claim before
  physical qualification. ESP32-P4 networking and graphics are a separate port.

Product names Ultra 2, XL, Bar and Max are provisional. Start only after
a separate owner decision; no changes to current release scope.

## Rules that stay

- The panel reads its data itself; no extra server is needed.
- Certificate and host name checks stay on for every HTTPS source.
- Alerts come first: no other request may delay an alert check.
- Do not lower the memory limits in `TlsGate.h` and `WifiReserve.h`
  without measurements on the device.
- The panel is not the only alert channel: keep the official alerts on.
