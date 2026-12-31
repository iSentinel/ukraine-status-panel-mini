# USP Mini roadmap

Goal of 0.6.0: one firmware with the Ukraine Status Panel features for every
device that smalltv-mod supports. 0.6.0 was released on 2026-12-15, 0.6.1
on 2026-12-26, 0.6.2 on 2026-12-30. The full 0.6.0 development log (RC1 to dev14)
is kept in [docs/history/ROADMAP-0.6.0-log.md](docs/history/ROADMAP-0.6.0-log.md).
The next version is 0.7.0.

## Devices

| Device | Chip | Build | First install | Status |
|---|---|---|---|---|
| SmallTV (first version) | ESP8266 | `usp_mini_release*` | stock web update | same image as Ultra; not tested on hardware |
| SmallTV-Ultra | ESP8266 | `usp_mini_release*` | loader, then web update | in daily use (two lab cubes); 0.6.2 tested on hardware |
| SDPro Smart Weather Clock | ESP8266 | `usp_mini_release*` | loader renamed `SDP_…`, then web update | same image as Ultra; 0.6.2 works for one user, installed over Mini-Display 0.3.0 |
| SmallTV ESP32-C2 | ESP32-C2 | `usp_mini_c2*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV SDC2 board | ESP32-C2 | `usp_mini_sdc2*` | CAW Clock installer or serial | released in 0.5.x; 0.6.1 and test versions of 0.6.2 work for users |
| NM-TV-154 | ESP32 | `usp_mini_nmtv*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV Pro | ESP32 | `usp_mini_pro*` | serial header, factory image | builds; not tested on hardware |

The boards have three builds: full, `_noshelly` and `_nopower`. From
0.6.1 the NM-TV-154 has only `_noshelly` and `_nopower`: its Shelly build
is no longer made, to keep room in the flash (PR #109). From 0.7.0 its two
builds have the other functions of the Ultra (issue #385), never run on a
real board. The ESP8266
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

## 0.6.1: done

Released as v0.6.1 on 2026-12-26 from the branch `release/0.6.1`, built from
36bde52. The owner decided not to wait for the end of the long watch on the
Ultra. Done for 0.6.1:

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
  inbound widgets, templates, notifications and discovery through PR #155).
  Checked on the Ultra with a real broker and Home Assistant on 2026-12-23
  (issue #108, closed) and in the 24-hour run below. The "Formula 1"
  screen (PR #75);
- PC sensors from AIDA64 on the Ultra and SDC2, off until the owner
  enters the address of the PC (PR #293, #296, #300, #303, #306). Run on
  the Ultra; on the SDC2 checked only by builds and host tests;
- monobank rates on the Ultra (PR #301);
- long alerts and weak networks: the other data keeps updating during an
  alert and old data stays with a mark (issue #290; PR #295, #299, #304,
  #320), quicker return to Wi-Fi (PR #302), restart after a crash
  (PR #311), less memory and stack for requests (PR #322, #325);
- the New Year look of the clock screen (PR #317);
- the alert map of Ukraine and the quick reading of long alert lists
  (issues #313 and #323, PR #315);
- the same features on SDC2, C2 and Pro as on the Ultra, the map and the
  Shelly build included (PR #318). NM-TV-154 has no room for them;
- less memory for alert checks (issue #307, PR #319), the outage schedule
  during a regional alert (issue #326, PR #327), and setup mode that tries
  the saved Wi-Fi every 30 seconds (issue #42, PR #329);
- place search that finds villages with only a Latin name (PR #371), four
  fixes of the settings page and one time limit for a whole request on the
  ESP32 boards (PR #372). The fixes: advice to set a password (A08), two
  windows that no longer overwrite each other's settings (A09), a time
  limit for the list of power operators (A13), no second copy of a saved
  Wi-Fi network (issue #331). Two saves at the same moment can still undo
  each other (issue #355);
- without a change in the firmware: the average fuel price stays while its
  day is current (issue #130, PR #342, #363), one list for several panels
  (F17, PR #354), the panel's screen in a browser (F16, PR #358);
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
  ESP8266 and SDC2 (PR #65), tested on the Ultra, 0.6.1-dev3 for the same
  boards (PR #377, #378).

Closed from the list before the release:

- Issue #57 (the lowest free stack on the ESP8266 fell to 384 B on
  0.6.1-dev1): closed on 2026-12-17. With PR #52 the Ultra on 0.6.1-dev2
  stays at 948–1120 B, the same range as 0.6.0. The final check with the
  release file moved to issue #83 (see below).
- `tools/build_release_set.py` on a test version (issue #54) and the page
  check of `tools/panel_stress.py` (issue #51), PR #63; more tests for
  both (issue #68, PR #103).
- Browser tests of the settings page in CI (PR #61).

The 24-hour run on the Ultra, passed from 2026-12-25 00:07 to 2026-12-26
00:07 Kyiv time, with MQTT and its commands on. Commit bd7732a, image SHA-256
`8bcf8b2d801ceb98b1cd2c90501e6355368923d0f81da588db2349804303b41e`:

- no unplanned restart, but one planned restart at 08:38:03, so this is not
  24 hours without a break;
- 7,763 of 7,772 alert checks good. None of the nine lost checks was
  refused for memory; their cause is not proven;
- lowest free stack 1,520 B (at least 900 B were asked for), lowest free
  memory 10,440 B;
- the latest alert check came 1,936 ms late; the cause is not known;
- 24 good monobank updates, no memory refusal of the fuel prices;
- a real alert from 08:08 to 12:08 was shown in the readings before and
  after the planned restart, which fell into it. During the restart itself
  the panel shows nothing; how long that took is not written down here.
  Weather, rates and the outage schedule kept updating.

This is an observation of one image, not the approval of the release.

The release is newer than this run: it has the fix of the Wi-Fi library stop
(PR #400) and four small changes (PR #406). Its own files had a shorter check
on the Ultra, written down in
[firmware/0.6.1/TESTED.json](https://github.com/iSentinel/ukraine-status-panel-mini/blob/a1ca8c55/firmware/0.6.1/TESTED.json). It keeps running
there until 2026-12-28.

Still open after the release. The run does not replace these points:

- #83, a long run of the exact final 0.6.1 file, with its commit and SHA-256 written
  down: at least 900 B of free stack, no unexpected restart. The 1,520 B
  above belong to the image of the run. The slow server and the restart
  after an import were checked on 2026-12-24 on an earlier build (d36bd2a),
  where the stack once fell to 788 B; PR #325 fixed that later.
- #307: no alert check fails because of the local network, and no check is
  refused for memory and no restart happens, also under load right after a
  cold start and with many widget messages at once. The run had MQTT and
  careful readers only.
- #146: monobank recovers after a loss of the network, after HTTP 429 and
  with little free memory. The run had none of these.
- #290 and #341: long alerts, the alert map and the time limit of a request
  on a real ESP32-C2 board. An SDC2 of our own is expected in early January.

Open faults with an unknown cause:

- #333: the Wi-Fi library stops itself. The stop of 2026-12-26 is
  understood and fixed (PR #400). The other one ("mac 684") was seen on 24,
  27 and 29 December on two Ultras and is not explained. The newer library
  has the same code in that place. The panel restarts by itself and goes on.
- #42: the slow return to Wi-Fi after an update.

Issue #330 (a firmware upload that sometimes broke off at the start) is fixed
by PR #442 and closed.

The [Ultra Wi-Fi investigation](docs/ULTRA_WIFI_RECOVERY.md)
([#436](https://github.com/iSentinel/ukraine-status-panel-mini/issues/436)) starts with the web connection
limit (#307), delayed DHCP (#42) and observation of intermittent packet
loss (#431). Test changes to the radio or automatic recovery separately.
The plan sets no release date.

C2, NM-TV-154 and Pro keep 0.6.0 in their release lists and get 0.6.1 only
through their test lists (docs/BUILD.md, "Boards not tested on hardware").

## Wi-Fi and first installation follow-up

The [28 December review](docs/WIFI_LOADER_REVIEW_20261228.md) compares the Ultra
loader and the SDC2 installer with the earlier CAW Clock route. The work
below is proposed. Hardware qualification is separate from code review.

- [ ] Add five host regressions. Check a final byte after disconnect (#445),
  an oversized UTF-8 network name, a failed Wi-Fi save, a corrupt OTA
  record read back from flash and a transient read error on first boot.
- [ ] Test the loader with the image it actually downloads (#430). Verify
  network import on first start, reconnect on second start, manual setup
  after an interrupted download and no handover to a manual upload.
- [ ] On SDC2, preserve factory settings on storage errors and verify both
  boot slots before changing the partition table. Check recovery and the
  next normal update on a backed-up board (#370).
- [ ] On Ultra, measure memory refusals under web load (#307) separately
  from packet loss while connected (#431).
- [x] Compare alert gaps with and without a guarded reconnect before
  enabling it by default (#436). Done on 28 December, on by default since
  PR #451.

## 0.6.2: done

Released as v0.6.2 on 2026-12-30. Decided with the owner on 2026-12-26:
besides the fixes, 0.6.2 takes the new functions that were ready, approved
and need little memory. The full list is in [RELEASE_NOTES.md](RELEASE_NOTES.md),
the tests of the released files in
[firmware/0.6.2/TESTED.json](firmware/0.6.2/TESTED.json).

The connection of the Ultra:

- monobank left the ESP8266 builds, and the Wi-Fi code has the whole cache
  of the chip again (PR #479). On the panel of a user who lost most alert
  checks, a test build with this change passed 1206 of 1208 checks;
- the panel joins again when answers stay away, and restarts in time when
  the Wi-Fi sender has stopped (PR #490);
- a firmware download and the PC sensors no longer take each other's memory
  (PR #486).

New functions, all in `main`:

- NM-TV-154: the functions of the other panels, not tested on a real board
  (issue #385, PR #386);
- UPS and power station on the Home server screen (F14, PR #343), saving
  energy at night and on a low UPS battery (F24, PR #353), PC sensors
  without AIDA64, Proxmox and GitHub (F21, PR #357);
- history of events (F13, PR #347) and power statistics (F23, PR #349,
  #351);
- own time of each screen and screens on an event (F12, PR #345), screens
  the owner builds (F11, PR #352), colour themes (F20, PR #348), a timer
  (F19, PR #350);
- smart home messages that wait in line (F15, PR #356) and cards with large
  values on the Home server screen (PR #418);
- about 66 KB more room on SDC2 and C2 (PR #364). Without it the functions
  above do not fit into the SDC2 build with Shelly.

A15 is done (size report of every build, PR #128 and #159). A03 is in the
code and was watched for 24 hours on the Ultra; issue #290 stays open for the
ESP32-C2.

The plan of measurements is in
[docs/OPTIMIZATION_NEXT_20261219.md](docs/OPTIMIZATION_NEXT_20261219.md)
(issue #86, closed).

F01, F02, F03, F05 and F08, planned here before, are already in `main`
(see 0.6.1 above), and so is the second fuel source with the average
prices of Ukraine (docs/FUEL_PRICES.md).

The Home server screen and MQTT integration are implemented; see
[local API](docs/LOCAL_API.md) and the current [firmware matrix](docs/FIRMWARE_MATRIX.md)
for the per-build availability. Do not add widgets to constrained builds
without flash and runtime memory evidence.

## 0.7.0: a steady connection first, then new functions

Decided on 2026-12-30, state of 2026-12-31. The issues are sorted into
[milestones](https://github.com/iSentinel/ukraine-status-panel-mini/milestones).
There is no release date: the owner decides about the release.

In `main`:

1. The connection and the settings page: issues #488, #484, #483, #480, #482,
   #511, #473, #476 and #518, and PR #467, #495, #497, #498 and #538.
2. Room in the flash of the Ultra: issue #481.
3. New functions: two views of the alert map (PR #415) with the occupied
   territory (PR #547), an own alert server (PR #376), rates and crypto as
   two build flags (PR #337), sport (PR #360), events and reminders
   (PR #362), ballistic missiles for Kyiv (PR #460), siren.pp.ua as the first
   source for regions (PR #478), the clock with flip cards (PR #534), the
   list of news after an update (PR #548) and the first part of the new
   settings page (PR #558).
4. SDC2 and C2 without C++ exceptions (PR #312). Without it the functions
   above do not fit into these builds.

Left before the release:

- [ ] Four pull requests, each after a check on an Ultra: siren.pp.ua as the
  backup for Kyiv (PR #555), no blinking digits (PR #559), Wi-Fi losses in the
  event history (PR #560) and the pictures of the settings page (PR #575,
  issue #542).
- [ ] The cause of the minutes in which most requests time out (issue #431).
- [ ] A long run of the exact final build on the Ultra (issues #83, #290, #307).
- [ ] A check on a real SDC2, expected in the first week of January 2027
  (issues #532, #553, #421, #341). Until then the update and test lists of the
  SDC2 and C2 do not get 0.7.0, unless the owner decides otherwise.

Conditions:

- Static memory of the Ultra: the limit in `tools/ram_budget.json` is not
  raised. After each group the alert checks are repeated under load.
- At least 8 KB stay free in the program slot of every build.

## After 0.7.0

- Written, approved and waiting: medicine reminders (issue #541, PR #570),
  15 KB more room on the ESP8266 (PR #576), the round GeekMagic Radar 360
  (issue #506, PR #567) and the Waveshare AMOLED 2.16 (issue #566, PR #572).
  Neither of the two boards is here yet.
- Then first the way back to an earlier version from the settings page
  (issue #485).
- Waits for the SDC2 board: the Wi-Fi of the factory firmware (issue #430,
  PR #434), the installer (issue #370) and the measurements of issues #468,
  #492, #493 and #564.
- The other ideas come one at a time, see the milestone "After 0.7.0". The
  moon phase and the rest of #507 are in issue #517.
- Device statistics (issue #499) need a decision of the owner of their own.
- The Hub (issue #502) is developed in
  [its own repository](https://github.com/iSentinel/ukraine-status-panel-hub);
  the panel must keep working without it.

## Later: fresh components on the ESP32 boards

Decided with the owner on 2026-12-24, after 0.6.1 (issue #361): on the
boards with enough performance the components are kept fresh. First step: a
trial SDC2 build with Arduino-ESP32 4.0.0 (ESP-IDF 6.1.1), compared in size
and memory. A switch comes only after HTTPS, the update over Wi-Fi and the
saved settings are checked on a real board. The ESP8266 core 3.1.2 of the
Ultra is still the newest release.

Two older tasks wait for hardware: limits of the web page parser on the
ESP32 boards (issue #136) and moving the settings from one panel model to
another (issue #314).

## Postponed work, in order of priority

Agreed with the owner on 2026-12-17. Each item is a separate task with
its own pull request, resource check and test on hardware. Details are in
[docs/proposals](docs/proposals/README.md).

1. **Firmware for SmallTV Pro GM32-N16** ([qualification plan](docs/proposals/HARDWARE_PRO_N16_QUALIFICATION.md)):
   started, the board is not here yet (24 December). Intake as soon as it
   arrives (photos, chip and flash size, two matching stock copies, a way
   back to the stock firmware), then the existing Pro firmware on it, and
   a build of its own only if the hardware differs. Not offered to anyone
   until it is tested on the board.
2. **Hardware Lab** ([proposal](docs/proposals/HARDWARE_LAB_PROPOSAL.md)):
   reading which board is connected without writing to it. Follows the
   N16 intake, which needs the same steps.
3. **Test the other boards on hardware**: C2, NM-TV-154, Pro and the
   first SmallTV, whenever an owner of such a board can help. A board
   counts as tested only with a test of the exact 0.6.x file on it.
4. **Modular features F11–F24** ([proposal](docs/proposals/MODULAR_PRODUCT_EVOLUTION.md)):
   most of them are now part of 0.6.1, 0.6.2 or 0.7.0, see above. Left:
   Bluetooth sensors (F18) and the parts that the pull requests name as
   not done. Splitting large source files (A14) goes only in small steps
   together with other work.
5. **Sports and events** ([proposal](docs/proposals/SPORTS_EVENTS_PROPOSAL.md),
   EVT-01–03, SPT-01–05): the "Formula 1" screen is in 0.6.1, off by
   default (PR #75, [docs/SPORTS.md](docs/SPORTS.md)). The next steps are
   part of 0.7.0, see above; SPT-05 stays postponed.
6. **More sources for the PC and server monitor**: LibreHardwareMonitor,
   HWiNFO, Proxmox and GitHub are part of 0.6.2 (PR #357). Left: ServerLab.
   Keep the panel independent of a mandatory agent on the PC, keep messages
   and memory bounded, off by default, and show missing or old values as
   such.

MQTT with Home Assistant and the AIDA64 screen were on this list. Both are
in 0.6.1; on the SDC2 they still have to be checked on a real board.

### Backup source for outage schedules

Done: while SvitloPulse, the primary source, gives no good answer, the
panel reads [outage-data-ua](https://github.com/uapowerguardkit/outage-data-ua)
([docs/POWER_BACKUP.md](docs/POWER_BACKUP.md)). Still to do: a long run on a
real Ultra with the primary source blocked, with the free memory and the
delay of the alert checks written down.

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
