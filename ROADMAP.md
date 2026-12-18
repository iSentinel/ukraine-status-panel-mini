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

Each board has three builds: full, `_noshelly` and `_nopower`. The ESP8266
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

Done in `main` (the agreed 0.6.1 part of the audit of 15.12.2026):

- update reminder on the screen (A12, PR #33); flash room checks (A15,
  PR #22, #37); no empty PLN row (CUR-01, PR #38); CI tests the exact
  commit (A06, PR #41); age of the last valid alert answer (A02, PR #44);
  checksum of the tested file checked against the published one (light
  part of A05, PR #47);
- new: second weather place (PR #39, #55), world clock screen (PR #49),
  the model in the automatic network name (PR #32, #46), place search
  abroad and the second search language (PR #36, #45), the reworked
  Weather tab (PR #56, #60), the build and the last Wi-Fi join failure
  on the setup screen (PR #43);
- test channel: 0.6.1-dev1 for Ultra and SDC2 (PR #53); 0.6.1-dev2 is
  being built and tested on the Ultra.

Left before the release:

1. Issue #57: the lowest free stack on the ESP8266 fell to 384 B on
   0.6.1-dev1 (about 1 KB before). Must be fixed or explained by a
   measurement before the release.
2. Issue #42: after an update over the network the Ultra stayed in Wi-Fi
   setup mode for 24 minutes. Repeat with a recorded log.
3. Done: `tools/build_release_set.py` on a test version (issue #54) and
   the page check of `tools/panel_stress.py` (issue #51), PR #63; more
   tests for both in issue #68.
4. Browser tests of the settings page in CI (PR #61).
5. Final release set: `tools/build_release_set.py` builds the whole set
   of the approved builds: three builds (full, `_noshelly`, `_nopower`)
   for each of the five boards (ESP8266, SDC2, C2, NM-TV-154, Pro), our
   loader and the three factory files. `tools/check_release_dir.py`
   checks the set. Ultra and SDC2 are offered 0.6.1 in `latest.json`;
   C2, NM-TV-154 and Pro keep 0.6.0 in their release lists and get
   0.6.1 only through their test lists (docs/BUILD.md, "Boards not tested
   on hardware").
6. Test the exact release files on Ultra and SDC2 and record them with
   `tools/record_tested.py`. The release is published only after the
   owner says so.

## 0.6.2: measurements and ease of use

From the audit of 15.12.2026 ([audit](docs/REVIEW_ARCHITECTURE_UX_ROADMAP_20261215.md)):
A03, A04, A08 (advice to set a password on first start), A09, A10, A16,
the rest of A13 and A15 (a size report per build: which parts of the
program grew); planned against observed power (F01), daily power
statistics (F02), Shelly and SvitloBot diagnostics (F03), a diagnostics
screen (F05). Each of them needs room on NM-TV-154 first.

Cost of running a generator from the fuel price (F08): a calculator on
the web page, the panel only adds its fuel prices to the status reply.

A local `/api/widgets` for values from a home server: started, see
"Show values from a home server" in [docs/LOCAL_API.md](docs/LOCAL_API.md).
Room, by the owner's choices of 18.12.2026: the SDC2 and C2 builds do
not have the screen (the main builds keep less than the 8 KB floor free
with it, the `-nopower` builds do next to MQTT, PR 74). The main NM-TV-154 build does not
have it either (192 B over the floor, no room for PR 93); its `-nopower`
builds have it and leave out the diagnostics screen of PR 96 instead.

Other ideas, not started, also need room on NM-TV-154 first. In work: a
second fuel source with daily average prices of Ukraine (AZS24 open data,
CC BY 4.0) as a separate file `fuel-average.json` beside `fuel.json`, never
mixed into it, because an average over stations is not the price of a
chain; on the screen it is the row "Average" (docs/FUEL_PRICES.md).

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
   after 0.6.1 is released and measured, and only if free memory on the
   ESP8266 stays above the limits of `WifiReserve.h` with it running.
   First step in the code (owner decision of 2026-12-17): the panel
   reports its state to a broker ([docs/MQTT_HOME_ASSISTANT.md](docs/MQTT_HOME_ASSISTANT.md)),
   off by default; the memory check on a device is still to do. Next
   (issue 108): the "Home server" screen takes its values from one MQTT
   topic (Ultra and Pro); templates, notifications and Home Assistant
   discovery of these screens are later steps.
5. **Modular features F11–F24** ([proposal](docs/proposals/MODULAR_PRODUCT_EVOLUTION.md)):
   after the size report per build (0.6.2), so each step shows its cost.
   Splitting large source files (A14) goes only in small steps together
   with other work.
6. **Sports and events** ([proposal](docs/proposals/SPORTS_EVENTS_PROPOSAL.md),
   EVT-01–03, SPT-01–05): lowest priority, an idea only; starts only
   after a separate owner decision and a stability and resource review.

Version numbers are a plan, not a promise.

## Rules that stay

- The panel reads its data itself; no extra server is needed.
- Certificate and host name checks stay on for every HTTPS source.
- Alerts come first: no other request may delay an alert check.
- Do not lower the memory limits in `TlsGate.h` and `WifiReserve.h`
  without measurements on the device.
- The panel is not the only alert channel: keep the official alerts on.
