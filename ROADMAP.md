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

The ESP8266 boards and the Pro have three builds: full, `_noshelly` and
`_nopower`. From 0.6.1 the SDC2, C2 and NM-TV-154 have only `_noshelly` and
`_nopower`: their Shelly builds are no longer made, to keep room in the
flash (PR #97, #109). The ESP8266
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

### Stability & Performance (active)

Size optimization is closed; retain OTA headroom and reject size regressions.
Prioritize weather reliability, alert latency, HTTPS recovery, AIDA64/FPS,
Monobank, Shelly and Svitlobot. Do not interrupt the active Ultra soak.

Wi-Fi recovery work (inspired by SvitloBoard 2.5.0, commit `5bde339`):

| ID | Scope | Priority |
|---|---|---|
| NET-01 | Cooperative connection state machine; preserve RF boot workaround | P0 |
| NET-02 | Primary/backup profile ordering and legacy settings migration | P0 |
| NET-03 | Last stable profile, no forced failback | P0 |
| NET-04 | Recovery AP+STA without reboot; protect active portal clients | P0 |
| NET-05 | Bounded DHCP grace and retry backoff | P0 |
| NET-06 | Network generation and service recovery after IP changes | P0 |
| NET-07 | Separate Wi-Fi, DHCP, DNS, TLS and HTTP diagnostics | P0 |
| NET-08 | Profile management in WebUI | P1 |
| NET-09 | Rate-limited persistence; never log credentials | P1 |
| NET-10 | Host tests, cross-platform builds and hardware soak | P0 |
| NET-11 | Optional Svitlobot request staggering | P1 |
| NET-12 | Optional custom heartbeat | P2 |

Acceptance: no API-triggered Wi-Fi failover, no credential loss, no reboot
on recovery, bounded attempts, rollover-safe timers, continued display and
alert handling, safe-mode and OTA guards, and local service rediscovery.
Test router boot delays, wrong passwords, hidden SSIDs, DHCP failure,
mobile hotspot, AP clients, repeated outages and network changes.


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
- off by default: MQTT and Home Assistant, the panel only reports its
  state (PR #74); the "Formula 1" screen (PR #75);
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

Open work found after the list was made (not yet decided whether each one
must be done before the release):

- Issue #115: on 800bb38 (the tested head of PR #113, based on `main`
  of 2026-12-18) the Ultra skipped 6 of about 275 alert checks with "TLS
  heap after trust"; each was retried and passed about 3 s later.
- Limits for web page requests: PR #93 (issue #79), then issue #95. PR #93
  must not be merged as it is: in its Run 7 on the Ultra both idle runs
  showed the alert checks getting late (a blocking alert regression).
  This is separate from the owner's decision whether PR #93 is needed for
  0.6.1.
- Issue #105: the release tools must refuse a version suffix given in the
  build flags.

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

A "Home server" screen with values from the home network: the local
`/api/widgets` part is started, see "Show values from a home server" in
[docs/LOCAL_API.md](docs/LOCAL_API.md); values from one MQTT topic are in
work (PR #114, issue #108).
Room, by the owner's choices of 18.12.2026: the SDC2 and C2 builds do
not have the screen (the main builds keep less than the 8 KB floor free
with it, the `-nopower` builds do next to MQTT, PR 74). The main NM-TV-154
build does not have it either (192 B over the floor, no room for PR 93);
its `-nopower` builds have it and leave out the diagnostics screen of
PR 96 instead.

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
   first step merged (PR #74, owner decision of 2026-12-17): the panel
   reports its state to a broker ([docs/MQTT_HOME_ASSISTANT.md](docs/MQTT_HOME_ASSISTANT.md)),
   off by default. Still to do: the memory check on a device; it stays
   off by default until free memory on the ESP8266 is shown to stay above
   the limits of `WifiReserve.h` with it running. Showing MQTT values on
   the panel is issue #108 (PR #114): phase 1, the "Home server"
   screen from one MQTT topic (Ultra and Pro); templates, notifications
   and Home Assistant discovery of these screens are later steps.
5. **Modular features F11–F24** ([proposal](docs/proposals/MODULAR_PRODUCT_EVOLUTION.md)):
   after the size report per build (0.6.2), so each step shows its cost.
   Splitting large source files (A14) goes only in small steps together
   with other work.
6. **Sports and events** ([proposal](docs/proposals/SPORTS_EVENTS_PROPOSAL.md),
   EVT-01–03, SPT-01–05): lowest priority. First step merged: the
   "Formula 1" screen, off by default (EVT-01, SPT-01 and the countdown
   of SPT-02; PR #75, [docs/SPORTS.md](docs/SPORTS.md)). The other steps
   start only after a separate owner decision and a stability and
   resource review.

Version numbers are a plan, not a promise.

## Rules that stay

- The panel reads its data itself; no extra server is needed.
- Certificate and host name checks stay on for every HTTPS source.
- Alerts come first: no other request may delay an alert check.
- Do not lower the memory limits in `TlsGate.h` and `WifiReserve.h`
  without measurements on the device.
- The panel is not the only alert channel: keep the official alerts on.
