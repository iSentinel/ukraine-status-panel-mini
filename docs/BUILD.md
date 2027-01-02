# Ukraine Status Panel Mini: build and developer notes

For users: see [README_EN.md](../README_EN.md). This page is about building
the firmware, the release files and the source tree.

Firmware for the GeekMagic SmallTV Ultra (ESP-12F / ESP8266, 4 MiB flash,
240 x 240 screen). The panel shows, one screen after another:

- **Clock** with the date and the panel IP address.
- **Weather** for a chosen city (Open-Meteo), with an optional line about
  the air quality (Open-Meteo Air Quality, off by default).
- **Power** – today's planned outage schedule for your group (SvitloPulse,
  with a backup source: [POWER_BACKUP.md](POWER_BACKUP.md)).

An air raid alert (Kyiv from Kyiv Digital and siren.pp.ua, a region from siren.pp.ua and NEPTUN: [ALERT_SOURCES.md](ALERT_SOURCES.md)) is shown at the
bottom of every screen and can take over the whole screen.

During the alert of a chosen region the panel also shows the nearest target
NEPTUN tracks at a known point: its kind, how far it is from the weather
place and on which side, for example "БПЛА ~23 КМ" and "НА ПН-СХ ВІД ВАС",
or "ПН-СХ НАБЛИЖАЄТЬСЯ" when its course leads towards the place (within 45
degrees of the straight line). The distance is about right, not exact: the
list is a minute or two old and NEPTUN's points come from open reports.
Targets farther than 300 km, targets of which only the region is known and
targets NEPTUN no longer confirms are not shown. The line needs the weather
place to be set; with Kyiv city as the alert place (Kyiv Digital) there is
no target list and no such line. NEPTUN is not an official warning system.

## Settings

Open `http://usp-<model>-<6 characters>.local/` (see [UNIQUE_HOSTNAME.md](UNIQUE_HOSTNAME.md)) or `http://<panel IP>/` in a browser. The IP
is shown on the clock screen.
The page follows the language picked under **System -> Language**
(Ukrainian, Russian or English).

Without a Shelly meter you can use the build without the voltage screen
(`pio run -e usp_mini_release_noshelly`): it keeps a little more memory
free. Its status shows the variant `esp8266-noshelly`, and the web page
hides the Shelly settings. Settings exports work in both builds. During a
regional alert this build also names the kinds of targets in the region
(from the NEPTUN target list), for example "БПЛА".

For alerts only, without the power outage schedule, use
`pio run -e usp_mini_release_nopower`: the build without Shelly, minus the
Power screen and its requests, SvitloBot reporting and host monitoring
(variant `esp8266-nopower`). All five `nopower` builds omit the SvitloBot
runtime, settings fields, status and screen. The shared web page hides both
features. Older configs/imports with SvitloBot fields are accepted but those
fields and screen bit 256 are ignored; export/save on a nopower build does not
retain the SvitloBot key. Keep a private full backup before changing variants.

The nearest target can be left out of any build with the flag
`-D USP_MINI_NEAREST=0` (it is on wherever the target list is read). The
kinds of targets in the region stay.

The MQTT / Home Assistant report (`docs/MQTT_HOME_ASSISTANT.md`) can be
left out of any build with the flag `-D USP_MINI_MQTT=0`: no MQTT code, no
"mqtt" settings, and the web page hides the MQTT tab.

The fuel prices screen (`docs/FUEL_PRICES.md`) can be left out of any
build with the flag `-D USP_MINI_FUEL=0`: the screen is then never shown,
the prices file is not downloaded, and the web page hides the fuel
settings. A fork that collects its own prices file names its address with
`-D USP_FUEL_URL=...` (see `src/MiniFuel.h`). No published build leaves
the screen out.

The currency screen and the crypto screen can each be left out of any
build, with `-D USP_MINI_CURRENCY=0` and `-D USP_MINI_CRYPTO=0`. The
screen is then never shown, its prices are not downloaded, its values are
not in `/api/status`, and the web page has no card for it. The two do not
need each other: the few functions that the crypto, fuel, sports and air
quality code shares with the currency screen are in every build. The
saved choices (`miniCurrency`) and the two screen switches are kept, so
they are back after an update to a build with the screens. Without the
currency screen `USP_MINI_MONO_IRAM` does nothing, because monobank is
one of its sources. No published build uses the two flags.

The home server screen (values sent to `/api/widgets`,
`docs/LOCAL_API.md`) can be left out of any build with the flag
`-D USP_MINI_WIDGETS=0`: the screen is never shown, `/api/widgets` is not
there, and the web page hides the screen. All published builds have the
screen. Panels without it keep its
bit in the saved order, so the order stays the same after moving between
builds.

The alert map (`docs/ALERT_MAP.md`) is built in only with the flag
`-D USP_MINI_ALERT_MAP=1`. Every build sets it. The flag also decides whether the web page explains the map.

The own alert server as an additional source (`docs/ALERT_RELAY.md`) is
built in only with the flag `-D USP_MINI_ALERT_RELAY=1`. Every panel build
sets it.

The sports screen (`docs/SPORTS.md`), and with it the events and reminders
(`docs/EVENTS.md`), can be left out of any build with
the flag `-D USP_MINI_SPORTS=0`: the screen is then never shown, the
calendar file is not downloaded, and the web page hides its row. A fork
that collects its own calendar names its address with
`-D USP_SPORTS_URL=...` (see `src/MiniSports.h`). No published build uses the flag.

The medicine reminders (`docs/MEDICINES.md`) can be left out on their own
with `-D USP_MINI_MEDS=0`. A build without the events has none of them.
Every published build has them.

The row "Average" of the fuel screen (the average price of Ukraine, a
second file) can be left out on its own with `-D USP_MINI_FUEL_AVERAGE=0`:
the fuel screen stays, the second file is never asked, the screen and the
web page do not show the row. A saved choice of the row is kept (a backup
from another build loses nothing); when it was the only choice, the
default chains are shown. Every build with the fuel screen has the row.

The history of events (`docs/EVENT_HISTORY.md`) can be left out of any
build with the flag `-D USP_MINI_HISTORY=0`: nothing is written,
`/api/history` is not there, and the settings page has no card for it.
Every build has it now; the owner of the panel switches it on.

The world clock screen can be left out of any build with the flag
`-D USP_MINI_WORLD_CLOCK=0`: the screen is never shown, the
`worldClocks` setting is not kept (an imported list is ignored), and the
web page hides its settings. No build uses the flag.

The own time of each screen, the pinned screen and the screens shown on
an event ([SCREEN_ORDER.md](SCREEN_ORDER.md)) can be left out of any
build with the flag `-D USP_MINI_SMART_ROTATION=0`: every screen then has
the common time, the `miniRotation` setting is not kept, and the web page
hides these fields. Every published build has them.

The screens the owner builds ([OWN_SCREENS.md](OWN_SCREENS.md)) can be left
out of any build with the flag `-D USP_MINI_OWN_SCREENS=0`: the web page
then hides their editor, and a save on such a build drops the stored ones.
Every published build has them.

The look of the clock with flip cards: [FLIP_CLOCK.md](FLIP_CLOCK.md).
The moving weather picture: [WEATHER_MOTION.md](WEATHER_MOTION.md).

The round screens and the GeekMagic Radar 360, which so far is only
compiled: [RADAR360.md](RADAR360.md).

Two more boards that are only compiled: the SpotPear MUMA 1.54"
([MUMA154.md](MUMA154.md)) and the long Waveshare / SpotPear 3.49"
([STRIP349.md](STRIP349.md)).

The colour themes ([THEMES.md](THEMES.md)) can be left out of any build
with the flag `-D USP_MINI_THEMES=0`: the screens then have the usual
colours, and the web page hides the list. Every published build has them.

The timer ([TIMER.md](TIMER.md)) can be left out of any build with the
flag `-D USP_MINI_TIMER=0`: the web page then hides its card. Every
published build has it.

Energy saving ([ENERGY_SAVING.md](ENERGY_SAVING.md)) can be left out of
any build with the flag `-D USP_MINI_SAVING=0`: its settings are not kept,
and the web page hides its card. Every published build has it.

Today's power totals on the "Plan vs actual" Power screen
(`src/MiniPowerDayStats.h`) can be left out of any build with the flag
`-D USP_MINI_POWER_TOTALS=0`: the bottom line then always shows the
reading now, the panel does not send `miniPowerTotals` in `/api/status`,
and the web page hides the hint about the totals. No build uses the flag
(`tests/test_power_totals_flag.py` checks this).

The small weather picture and the temperature in the date line of the
clock screen ("Чт 17.12.2026 ☁ -3°C", `src/MiniClockWeather.h`) can be left out of any
build with the flag `-D USP_MINI_CLOCK_WEATHER=0`: the clock screen then
shows only the week day and the date, as before 0.6.1. No published
build uses it now.

The New Year look of the clock screen (`src/MiniNewYear.h`) can be left out
of any build with the flag `-D USP_MINI_NEW_YEAR=0`. It comes on 31 December
at 00:00 and goes on 2 January at 00:00 by the panel's own clock, without a
setting: a garland, fir trees, snow and a countdown on 31 December, the
year and a greeting on 1 January. In the first hour of the year fireworks
come with it, and it stays in place of the other screens. An alert, the test
alert and an unknown time always give the usual screens. Every published
build has it. `tests/test_new_year.cpp` checks the dates, the `new-year-*` cases
of `tests/screen_cases.cpp` the pictures.

- **Wi-Fi**: saved networks, device name, setup hotspot.
- **Place**: find your city (weather and sunrise/sunset use it); it can
  also set the time zone, the alert region and the power operator for you.
  The time zone can be changed here too.
- **Screens**: **Screen rotation** (which screens to show and how many
  seconds each one stays), time and date format, an optional **second
  clock** (another city's time under the date), the **world clock** (up
  to four cities on a screen of their own) and the weather forecast.
- **Brightness**: brightness, auto-brightness, night mode and the
  sunrise/sunset schedule.
- **Alerts**, **Power**: alert region, power operator and group. Leave the
  operator and group empty to hide the power screen.
  Under Power there is also **Voltage (Shelly)**: the IP address, model and
  phase of a Shelly meter for the voltage screen (empty: no screen).
  Under Power, **Large hour cells** gives the 24-hour grid taller cells
  (tomorrow's band only when it is known); two more boxes keep the
  progress bar and the note "plan, not live" with large cells.
  Under Alerts, **Alert colour as a frame** shows an alert as a red or
  yellow frame round the screen edges instead of a coloured background.
- **SvitloBot**: power reports to a svitlobot.in.ua channel. "Panel
  itself" pings once a minute while the panel works; "By Shelly" and "By
  ping" ping while the Shelly sees mains (or a home device answers ICMP
  ping) and send `channelPingOff` once after the chosen time without it
  (see [README_EN.md](../README_EN.md)).
- **System**: language, firmware update, settings backup, web password,
  panel orientation and backlight, colours, reboot and factory reset.

`GET /api/status` returns the panel state as JSON, including how long the
last HTTPS handshakes took (`miniPowerHandshakeMs`, `miniWeatherHandshakeMs`,
`miniAlertHandshakeMs`) and the lowest free memory since boot (`lowHeap`).
`miniAlertLateMaxMs` is the most an alert check started later than planned
since boot ([LOAD_TIMING.md](LOAD_TIMING.md) says how to measure it under
load).
`miniSvitlobot` ("off", "waiting", "power on", "power off"),
`miniSvitlobotLast`, `miniSvitlobotHttp` and `miniSvitlobotError` show the
SvitloBot reports. The channel key is never sent to the web page.

Shelly and SvitloBot diagnostics (also on the voltage and SvitloBot
screens): `miniShellyAgeSec` (seconds since the last good Shelly reading,
only after one) and `miniShellyFails` (failed readings in a row);
`miniMainsCheckAgeSec` (seconds since the Shelly or the ping device was
last checked for SvitloBot, only after a check), `miniSvitlobotAcceptedAgeSec`
(seconds since the service last took a report, only after one) and
`miniSvitlobotFails` (reports in a row it did not take). What the panel
sees (the check of the source) and what it delivered (the reports) are kept
apart, so a lost report is never taken for a power outage. The ages are
counted from the panel's own millisecond counter, so they are right only
below about 49.7 days. A build with `USP_MINI_HOME_DIAG=0` leaves these
diagnostics out: its screens look as in 0.6.1 and the status has none of
these fields. No build does so today. `tests/test_home_diag_boards.py` checks the list.

The diagnostics screen (screen 13, bit 8192 of `miniScreens`, off by
default) shows the panel's own state on one screen of the rotation: the
firmware version, how long it has been running, the Wi-Fi signal, free
memory now and the lowest since the start, and how long ago the alerts,
the weather and the Shelly meter last answered well. A value is yellow when
it needs a look (a weak signal below -80 dBm, no Wi-Fi, a source whose last
request failed, or whose last good answer is too old to use, by the same
limits as the alert, weather and voltage screens) and grey when the source
is switched off. The uptime keeps counting past the 49.7-day turn of the
panel's millisecond counter; the ages of the sources are right below that
limit, as in the status. The screen uses
only what the panel already knows: no requests of its own, no passwords,
keys or addresses. The text rules are in `src/MiniDiagScreen.h`
(`tests/test_diag_screen.cpp`). `miniDiagScreen: true` in the status tells
the web page that the build has the screen; `USP_MINI_DIAG_SCREEN=0` builds
it out (no build does so today): it cannot be asked for by name, a rotation of only that screen
shows the clock, and the settings file and the web page keep the saved
choice for a later build with the screen.
A saved screen order that lacks some of the screens added after the first
eight (an older firmware, or a test build of another branch) gets each
missing one in its place from `kAddedScreens` in `src/MiniScreenOrder.h`;
which ones are missing is read from the list, not from its length. A
list with a screen this firmware does not know (saved by a newer firmware
before a downgrade) is not taken: the panel keeps its stored order.

## Build and update

Needs [PlatformIO](https://platformio.org/).

```
pio run -e usp_mini_release
```

The local image is `.pio/build/usp_mini_release/firmware.bin`.

#### Smaller settings page

The published images hold a settings page whose JavaScript and CSS are made
smaller by `terser` and `clean-css-cli` (`tools/webui_minify.py`). It works
the same and takes about 2 KB less flash. An ordinary `pio run` does not do
this and does not need Node.js. To build an image with the same page as a
published one, install Node.js 22 and then, in the project folder:

```
npm ci
USP_WEBUI_MINIFY=1 pio run -e usp_mini_release
```

The versions of both tools are fixed in `package.json` and
`package-lock.json`; the build stops when another version is installed.
`tools/build_release_set.py` and CI always switch this on. The script stops
when an image does not hold this page.

#### Build commit

The build prints `Build commit: …`, the git commit the source came from
(`python3 tools/build_commit.py` gives the same answer):

- the full commit id: the files were exactly that commit;
- ending in `-dirty`: tracked files were edited, or there were new files
  that git does not ignore;
- ending in `-unchecked`: git could not tell whether files were edited;
- `unknown`: no git, or the project folder is not the top of its own git
  repository.

The panel reports it in `/api/status` as `build` (next to `version`) and
shows the version with the first 12 characters of the commit on the Wi-Fi
setup screen. This names the source, not the file: two builds of one
commit with other tools can differ. To be sure which image a panel runs,
for example when checking an update or a rollback, also record the
variant (`variant` in `/api/status`) and the SHA-256 of the `.bin` you
uploaded, and compare them with the release list (`SHA256SUMS`).
The client below accepts only catalogued files. This example checks a known
Ultra release against a panel and exits without uploading. Replace PANEL_IP
with the panel address.

```
pip install requests loguru
python tools/ota_upload.py --check-only --host PANEL_IP --image firmware/0.5.4/usp-mini-0.5.4.bin
```

See [Host verification](HOST_VERIFICATION.md) for the supported images. The OTA client rejects unlisted local builds.

`tools/ota_upload.py` and `tools/verify_usp_mini_image.py` explain their options with `--help`.

### Rescue mode

If the panel keeps restarting by itself (3 times in a row, each within
30 seconds), it starts in rescue mode: the `USP-mini-Setup` hotspot (its
password is on the screen, a new random one each time) and the web page at `http://192.168.4.1/` for a
firmware update. Saved settings are not changed. Power cuts and restarts
you ask for in the web page do not count.
After 10 minutes with nobody joined to the hotspot it restarts normally.

### First install

On the first start the panel checks its storage. If the storage is blank
or only holds data left by another firmware (for example the factory one)
and no LittleFS volume, it is formatted and the panel starts the open `USP-mini-Setup` hotspot with a
QR code on the screen. Connect to it and enter your Wi-Fi in the web page.
Storage that USP Mini already used is never formatted automatically.

## Release files

Install Node.js 22 and run `npm ci` once (see "Smaller settings page").
`python tools/build_release_set.py` builds every release image, checks each
one with the check of its board (`tools/verify_release_images.py`, the same
check the release job runs) and puts them into `dist/` with a `SHA256SUMS`
file:

| File | What it is |
|---|---|
| `usp-mini-<version>.bin` | main build: alerts with target kinds, weather, power schedule (no Shelly) |
| `usp-mini-<version>-shelly.bin` | everything, with the Shelly voltage screen (most memory) |
| `usp-mini-<version>-nopower.bin` | alerts and weather, without the power schedule or SvitloBot |
| `usp-mini-loader-<version>.bin` | our loader for the first install from the factory firmware ([src/loader](../src/loader/README.md)) |
| `smalltv-mod-loader-v3.17.0.bin` | the older loader, kept as a spare (with `--loader`) |
| `usp-mini-<version>-<board>[-shelly\|-nopower].bin` | the same three builds for each ESP32 board: `sdc2`, `c2`, `nmtv`, `pro` |
| `usp-mini-<version>-<board>-factory.bin` | C2, NM-TV-154 and Pro: the main build with the boot loader and the memory layout, for the first install over a cable ([INSTALL_ESP32_EN.md](../INSTALL_ESP32_EN.md)) |

Factory files are never put into an update list: a panel installs only the
plain program file over Wi-Fi.

The script also writes the update lists that the panels and the web page
read. `latest.json` lists the ESP8266 and SDC2 builds; `latest-c2.json`,
`latest-nmtv.json` and `latest-pro.json` list the builds of the newer
boards. A panel reads at most 2048 bytes of a list (the released 0.5.x
panels too), so one list for all boards would be too large;
`tools/check_release_dir.py` refuses a larger list.

Our loader is built with `pio run -e usp_mini_loader`; the script builds
it with the images. It is checked like them, listed in `SHA256SUMS`, and
never put into `latest.json`, so a panel never offers it as an update.

The spare loader is the unchanged file from the
[smalltv-mod v3.17.0 release](https://github.com/giovi321/smalltv-mod/releases/tag/v3.17.0)
(WTFPL). The script checks its SHA-256 before copying it.

The file check of our loader can be tried on a computer with real files:

```
g++ -std=c++17 -Wall -Wextra -I src tests/test_image_check.cpp -o /tmp/test_image_check
/tmp/test_image_check dist/usp-mini-<version>.bin
```

The other tests in `tests/` run the same way; each file says at its top
how to build it. `test_update_check.cpp` (version rules of the update
check) also needs the one-file `ArduinoJson.h` 7.4.3 from the
[ArduinoJson releases](https://github.com/bblanchon/ArduinoJson/releases):
add `-I <its folder>`.

All of them at once (the release job does the same before it publishes):

```
pip install -r tests/requirements.txt
python3 tools/run_host_tests.py --arduinojson <ArduinoJson folder> --images firmware/<version>
```

### Browser tests of the settings page

The `tests/*.cjs` files open the real settings page (`src/webui.html`) in a
headless Chromium browser, without a panel and without internet: the
answers of the panel and of Open-Meteo are made up. Use Node.js 22
or newer, as CI does. The Playwright version is fixed in
`package-lock.json` (1.63.0): it still installs on Node.js 20, but
Playwright no longer tests on that version. Once, in the project folder:

```
npm ci
npx playwright-core install --with-deps --only-shell chromium
```

Then all of them at once (CI runs the same in the "Web page tests" job):

```
python3 tools/run_web_tests.py
```

One test alone: `WEBUI_HTML=src/webui.html node tests/place_search.cjs`.

`tests/panel_tabs.cjs` covers the tabs without a test of their own: the
alert districts (every district of every region, and that its key and
name fit the panel's fields), the brightness schedules, the Shelly meter
and the colours. A new field of one of these tabs gets its check there.
`tests/overview.cjs` covers the menu and the cards at the top of the Status
tab, and that every tab fits the width of a phone and of a computer.
`tests/overview_pictures.cjs` covers the map, the outage schedule and the
weather drawn on these cards; `tests/test_view_json.cpp` the reply they are
drawn from.
`tests/page_language.cjs` finds sentences without a Ukrainian or Russian
text: a new text needs its row in the `I18N` table of the page.
`tests/bad_link.cjs` opens the page on a bad connection.

To look through every tab in every language and width, also on a real
panel, and to explain connection trouble:
[LINK_AND_PAGE_TOOLS.md](LINK_AND_PAGE_TOOLS.md).

The same tests on the page of every build, also the ones that leave out
parts of a turned-off feature:
`python3 tools/run_web_tests.py --each-build`. CI runs this with `--minify`,
on the smaller pages of the published images. How a part of the
page is marked for a feature flag: [WEB_PAGE_PARTS.md](WEB_PAGE_PARTS.md).

### Tests with places all over the world

The panel is used in Ukraine and abroad, so some tests run the same
checks for many places and time zones:

- `tests/test_world_clock_sets.cpp` (host) checks every zone the settings
  page can give the panel against the zone database of the computer
  (`/usr/share/zoneinfo`) for a whole year, and every set of world clocks
  in `tests/world_zones.json` with the panel's own zone of that set: the
  hours, minutes and "+1" / "-1" / "+2" / "-2" day marks, and that the city
  names can be drawn and fit their tiles.
- `tests/world_clock_sets.cjs` (browser) checks that the page works out
  the rules written in `tests/world_zones.json` and saves each set of
  clocks as the panel expects.
- `tests/place_sets.cjs` (browser) checks different cities for the
  weather, the second weather place, the alert region, the power operator
  and the time zone, at home and abroad, and the alert region of every
  Ukrainian region.
- `tests/test_place_sun.cpp` (host) checks sunrise and sunset for places
  from the equator to beyond the polar circle.

To add a zone found with the city search, add it to `zones` in
`tests/world_zones.json` with the rule the page gives for it (run
`tests/world_clock_sets.cjs`: a wrong rule is shown in its message). To
add a set of clocks, add it to `sets`. Both tests pick up the changes.

The page works out a rule from the browser's zone data, and the host test
compares it with the computer's zone database. When a country changes its
clocks, the two can disagree until both are updated. Such a zone is moved
from `zones` to `divergent` in `tests/world_zones.json`, with the entry of
the IANA tz database NEWS that explains it, and moved back once browsers
and computers have caught up. CI writes the version of the zone database
and of the browser to its log.

### Tests of the settings

`tests/test_settings.cpp` (host) builds the real settings code
(`src/Settings.cpp`) on a computer. The chip and the file system are
replaced by small stand-ins in `tests/host_settings`: the files are kept
in memory, and a test can make a save fail (full disk, failed rename) or
start with a blank, a damaged or an empty volume. It checks the default
settings, that passwords and keys never reach the page, the takeover of
settings files of older firmware, the refusal of wrong values, and that
the file system is formatted only on a first install.

A new setting gets its checks there: its default, a value that is taken,
a wrong value that is refused, and a line in the full settings (`kFull`)
so the round trip through the file covers it.

### Tests of the answers of the services

`tests/test_service_answers.cpp` (host) gives whole answers of the weather
service (Open-Meteo) and of the Kyiv alert service to the code that reads
them, then spoils one thing at a time and expects the answer to be refused
and the screen data to stay as it was. The answers are files in
`tests/samples`; its `README.md` says which are real answers and which are
written by hand in the documented shape. The regional alert list (NEPTUN)
has its own tests, `tests/test_regional_*.cpp`.

### Pictures of the screens

`tests/test_screens.py` (host) draws the panel's screens with the real
screen code (`src/MiniMode.cpp`, `src/Gfx.cpp` and the fonts) on a
computer and compares each picture point by point with its reference in
`tests/screens/`. The cases are in `tests/screen_cases.cpp`: the clock,
weather, power, voltage, rates, fuel, world clock and alert screens in the
three languages with different settings and places, and the start-up,
Wi-Fi setup and fault screens. Each panel screen is drawn as on the panel,
where a minute later only the changed parts are drawn again, and then
drawn again whole: both pictures must be the same.

```
python3 tests/test_screens.py --arduinojson <ArduinoJson folder>
```

When a screen changes on purpose, run it with `--update`, look at the
changed pictures in `tests/screens/` and commit them with the change. A
new screen or setting that changes a screen gets its case and its picture
in the same pull request. What the pictures show and what they do not:
[tests/screens/README.md](../tests/screens/README.md).

To try the same screens by hand, with running time, alerts and the settings
page: [SCREEN_SIMULATOR.md](SCREEN_SIMULATOR.md).

How to install on a panel with the factory firmware (loader, then the
panel firmware): see [INSTALL_EN.md](../INSTALL_EN.md)
([UA](../INSTALL_UA.md), [RU](../INSTALL_RU.md)).

### SDC2 board (ESP32-C2 / ESP8684), test build

```
pio run -e usp_mini_sdc2_noshelly
python tools/verify_sdc2_image.py .pio/build/usp_mini_sdc2_noshelly/firmware.bin
```

The first build downloads the ESP32 platform and can take 20-40 minutes.
Keep the project in a folder whose path has no spaces. The SDC2 builds
rebuild the Espressif libraries with the options in `custom_sdkconfig`, and
that rebuild fails on a path with spaces; PlatformIO then quietly uses the
old libraries. Check that
`~/.platformio/packages/framework-arduinoespressif32-libs/esp32c2/qio_qspi/include/sdkconfig.h`
has `CONFIG_MBEDTLS_SSL_OUT_CONTENT_LEN 4096`.
The options also turn off the messages that the Espressif libraries write
to the serial port of the SDC2 (`CONFIG_LOG_DEFAULT_LEVEL_NONE`): their
texts took about 60 KB of the program slot. The C2 builds do the same. To
look into a fault inside these libraries, take the four `CONFIG_LOG_`
lines out and build again; the build may then be too large for a release.
The internal checks of the libraries (`assert`) are still there and still
restart the panel, but without their texts (the two
`CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_` lines): the serial port shows the
address of a failed check, not its file and line. `firmware.elf` of the
same build turns the address into a file and a line.
Use `firmware.bin`, not `firmware.factory.bin`: the panel installs only the
app image. The other SDC2 builds are `usp_mini_sdc2` (with Shelly) and
`usp_mini_sdc2_nopower`. The SDC2, C2 and Pro have the same features as
the Ultra in each of the three builds (owner's decision of 24.12.2026),
the NM-TV-154 in its two builds (owner's decision of 26.12.2026, not tested
on a real NM-TV-154);
`tests/test_build_flags.py` compares the flags. `python tools/build_release_set.py`
puts `usp-mini-<version>-sdc2.bin`, `-sdc2-shelly.bin` and
`-sdc2-nopower.bin` into `dist/`.
Since 0.6.1 only the NM-TV-154 has no build with Shelly (the room is kept
for new functions; the project rule that Shelly goes first): there is no
`-nmtv-shelly.bin` and no list entry for it
(`RETIRED_BUILDS` in `tools/check_release_dir.py`). Released panels
of the former Shelly build accept only a file with that name, so they
find no update by themselves: they move to the main build once by hand
(`RELEASE_NOTES.md`). A panel offers updates only for its own board.
The NM-TV-154 builds leave out the texts of the internal checks (`assert`)
of the Espressif libraries (`CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT`)
to save room in the program slot. A failed check still restarts the panel,
but the serial port shows its address, not its file and line;
`firmware.elf` of the same build turns the address into both.

The SDC2, C2 and NM-TV-154 builds have no C++ exceptions, which saves
more room. This was checked in the finished program and by tests on a
computer only. It has not run on a real SDC2 or C2 yet, and never on an
NM-TV-154, because nobody in the project has it.
Do not use `try`, `catch` or `throw` in `src/`. `new (std::nothrow)`
still returns `nullptr` when the memory is over: `src/NothrowNew.cpp`
takes care of it, because the version in the ESP-IDF library would
restart the panel. CI checks the finished program with
`tools/check_no_exceptions.py`.

How to install: [INSTALL_SDC2_EN.md](../INSTALL_SDC2_EN.md).

### Publishing a release

1. Raise `FW_VERSION` in `src/config.h`, set `FW_VERSION_SUFFIX` there to
   `""` (a test suffix such as `-dev14` goes into the file names and the
   release job refuses it), and add the changes to `RELEASE_NOTES.md`.
   Write the four to six most important ones, in the three page languages,
   in the card `newsCard` of `src/webui.html`: panels show it after the
   update.
   `tests/news_card.cjs` fails while the card names another version.
2. `python tools/build_release_set.py --loader <loader file>`; test the
   images on a panel. The script stops when a build flag sets
   `FW_VERSION` or `FW_VERSION_SUFFIX` (in `PLATFORMIO_BUILD_FLAGS`,
   `PLATFORMIO_BUILD_SRC_FLAGS` or a release environment of
   `platformio.ini`): the version must come only from `src/config.h`, or
   the panel would report another version than its update list (#105).
3. Copy `dist/*` except the `latest*.json` lists to `firmware/<version>/`,
   copy the release lists of the tested boards (`dist/latest.json`, and
   `dist/latest-<board>.json` only for a board that is not in
   `HELD_BOARDS`, see below) to `firmware/`, and write
   `firmware/<version>/RELEASE.md`: the release text (files table and the
   changes in Ukrainian, Russian and English). Panels see the new version
   under **Check for updates** as soon as the lists in `firmware/` are on the
   main branch (GitHub may serve the old list for up to 5 minutes).
   Copy `usp-mini-<version>-elf.zip` too: it is needed to find the place of a
   crash later (`tools/crash_where.py`), and the check refuses a release
   without it.
   Then run `python tools/make_beta_lists.py dist/latest*.json`: the
   test lists (see below) must name the release too, and the host tests
   fail while a board's test list is missing or older than its release.
   Then choose the releases that panels may go back to: usually add the
   previous one to `EARLIER` in `tools/make_history_lists.py`, after a
   check on a panel that it keeps the settings, and run
   `python tools/make_history_lists.py`. It writes
   `firmware/history-<board>.json` for **Show earlier versions**
   ([EARLIER_VERSIONS.md](EARLIER_VERSIONS.md)). The new release is in
   these lists too, so the host tests fail until this is done.
   Then run `python3 tools/firmware_matrix.py`: the tables of
   `docs/FIRMWARE_MATRIX.md` must show the new lists, and the host tests
   fail while they do not. Do the same after a change of the version in
   `src/config.h` or of the build flags of a release build.
4. Record each test on a panel, with the very file that was put on it:

   ```
   python tools/record_tested.py <version> dist/usp-mini-<version>-shelly.bin \
       --panel "SmallTV Ultra (ESP8266, Shelly)" --result PASS \
       --note "what was tested"
   ```

   The script finds the file in `firmware/<version>/SHA256SUMS` by its
   SHA-256 and adds a record to `firmware/<version>/TESTED.json`: file,
   build (from the file name), SHA-256, panel, date, `PASS` or `FAIL`, and
   the note. Only panel images can be recorded, not a loader or a factory
   file. A file rebuilt after the test has other bytes and is refused.

   From 0.6.1 on, the host tests and the release job refuse the release
   when `TESTED.json` is missing, when a record's SHA-256 is not the one
   of the released file, when a record is `FAIL`, or when a board of
   `REQUIRED_BOARDS` in `tools/check_release_dir.py` (the ESP8266 SmallTV
   Ultra and the SDC2) has no `PASS` record. The Ultra test is always
   needed. When the SDC2 cannot be tested this time, write the reason by
   hand into `TESTED.json` (once); the SDC2 is then shown as not tested,
   never as passed:

   ```
   "not_tested": [{"board": "sdc2", "reason": "the test panel is offline"}]
   ```

   The release job logs every build without a passed test.
5. Commit and push. Then either push the tag
   (`git tag v<version> && git push origin v<version>`), or open the
   **Actions** tab on GitHub, pick **Release**, press **Run workflow** and
   type the version (for example `0.4.0`).

The `Release` workflow (`.github/workflows/release.yml`) checks the sums,
the images and the test record again and makes the GitHub release with
these files, `TESTED.json` and the text, first as a draft. It then downloads the files of
the draft and compares them with `SHA256SUMS`
(`tools/check_published_release.py`); only when every file matches is the
draft published. It does not rebuild the firmware, so the release holds
exactly the files that were tested. When the comparison fails, the release
stays a draft: delete it on the **Releases** page, find the cause and run
the workflow again.

Only the newest release stays in `firmware/`, together with every older
folder that a release list (see below) or a list of earlier versions
(`history-<board>.json`) still names. After the GitHub release is
published, delete the folders that no list names: their files stay in the
GitHub releases of those versions. Before
that run `python tools/keep_known_apps.py VERSION`, for example with
`0.6.2`: it keeps the checksums of these files, so that the upload tool
still accepts them. Commit `tools/known_apps.json` together with the
deletion.

### Boards not tested on hardware

From 0.6.1 on, a board that has not been tested on a real device does not
get a new release through its release list. Today these are the C2,
NM-TV-154 and Pro boards, listed in `HELD_BOARDS` in
`tools/check_release_dir.py` with the version and the SHA-256 of their
kept list. Their lists (`firmware/latest-c2.json` and so on) stay exactly
as they were at 0.6.0, and the files they name stay in `firmware/0.6.0/`.
The new release reaches them only through their test lists
(`beta-<board>.json`), so only panels with **Get test versions** ticked
see it. Panels read these lists straight from the main branch, so the
host tests check them on every pull request (`tests/test_check_release_dir.py`),
and the release job checks them again: a changed list or a missing file
stops both. `build_release_set.py` still
writes these lists into `dist/`, with a warning, because
`make_beta_lists.py` makes the test lists from them.

A board counts as tested only after a test of the exact release file on
that board (ROADMAP.md, "Devices"). Then remove it from `HELD_BOARDS` in
its own pull request; from the next release on its list gets new versions
again.

The first SmallTV and the SDPro clock run the same file as the tested
SmallTV-Ultra and read the same `latest.json`: the panel cannot tell these
devices apart, so they get releases together with the Ultra.

### Checking a release file

Before it makes the release, the `Release` workflow asks GitHub to sign a
record (an attestation) for every file named in `SHA256SUMS`. The record
holds the file's SHA-256, this repository, the `Release` workflow, the
commit it ran on and the reference that started it (the tag, or `main`
when started by hand). The workflow runs only on commits of the main
branch and signs only after every check and host test passed. The signing
key is made by GitHub for that one run, so there is no key to keep or to
lose.

To check a downloaded file, with the GitHub command line tool `gh`:

1. Find the commit of the release tag yourself, not from the record:

   ```
   git ls-remote https://github.com/iSentinel/ukraine-status-panel-mini \
       refs/tags/v0.6.1 'refs/tags/v0.6.1^{}'
   ```

   The commit is on the line ending in `^{}`; when there is no such line,
   on the only one.
2. Check the file against that commit:

   ```
   gh attestation verify usp-mini-0.6.1.bin \
       --repo iSentinel/ukraine-status-panel-mini \
       --signer-workflow iSentinel/ukraine-status-panel-mini/.github/workflows/release.yml \
       --source-digest <commit from step 1> \
       --deny-self-hosted-runners
   ```

The check passes only for a file that the `Release` workflow of this
repository checked and signed on that commit of main.

To compare all files of a release with the folder in the repository and
see which of them were tested on a panel (`TESTED.json`), from a copy of
the repository at the release tag:

```
gh release download v0.6.1 --repo iSentinel/ukraine-status-panel-mini \
    --dir /tmp/published
python tools/check_published_release.py 0.6.1 /tmp/published
```

What the record does not say:

* It does not prove that the release was published: the record is made
  before the tag and the release, and a later step can still fail. Take
  the file from the GitHub release page of that tag.
* It does not prove that the file was built from that commit: the files
  are built on the computer of the maintainer with
  `tools/build_release_set.py`, not on GitHub.
* The panel itself does not check these records; it checks the SHA-256
  from the update list and the board mark of the file.

### Publishing a test version

A panel with **Get test versions** ticked (System → Firmware update) reads
the test list of its board, `firmware/beta-<board>.json`, instead of its
release list (`latest.json` or `latest-<board>.json`). The test list has
the same shape and names the newest build for testers: a test version
such as `0.6.1-dev3`, or the latest release. A test version is the release
number, `-` and a label of small letters, digits, `.` and `-`; 20
characters at most. A release is newer than its test builds, and `dev14`
is newer than `dev3`.

1. Set `FW_VERSION_SUFFIX` in `src/config.h` (for example `"-dev3"`) and
   run `python tools/build_release_set.py`; test the images on a panel.
   The script takes only `-dev` and a number as the suffix: with any
   other text (`-rc1`, `-dev`, `-dev3-x`) it stops before it builds.
2. Copy the images of the boards you want to offer from `dist/` to
   `firmware/<version>/` (for example `firmware/0.6.1-dev3/`), and
   `usp-mini-<version>-elf.zip` with them when the Ultra is offered.
3. `python tools/make_beta_lists.py dist/latest*.json --board sdc2` writes
   `firmware/beta-sdc2.json`; without `--board` it writes the list of every
   board in the set. `python tools/make_beta_lists.py --check` compares
   the lists with the files.
4. Commit and push to the main branch. Testers see the build under
   **Check for updates**, and their panels show it within 12 hours.

No release is made for a test version, and the release lists stay as
they are: panels without the tick never see test builds. The folder of an
old test version can be deleted once no test list names it.

## Checks and the install page on GitHub

`.github/workflows/ci.yml` runs on every pull request and on pushes to
`main` and `dev/` branches: it runs the host tests and builds every
firmware variant listed in `platformio.ini`. The memory use of each variant
is shown in the summary of the run. For a pull request the same variants
are also built from the base branch, the difference is shown, and a growth
of more than 256 bytes of RAM gets a warning. The summary also shows where
the change is (`tools/compare_build_size.py --new-dir --base-dir`): the
size of the update file, of the compressed settings page inside it, of
each section of `firmware.elf` that changed and of the 10 symbols that
changed most. The ELF file is read by `tools/elf_sizes.py`, without a
compiler tool.

To find where a panel crashed, save its `/api/status` and run
`python3 tools/crash_where.py status.json`. The status holds only addresses.
The names of the functions are in `firmware.elf`. From 0.7.0 on this file of
each ESP8266 build is kept in `usp-mini-<version>-elf.zip` next to the images;
for an older version the tool builds the commit of the panel again and checks
that the result is the published file. A crash names only its version, not its
build, so give the commit and the variant that ran at that moment with
`--crash-build`; without them the answer is marked `NOT VERIFIED`. The status holds the name of the Wi-Fi
network: publish the answer of the tool, not the status.

The static RAM of each ESP8266 build (`usp_mini_release`,
`usp_mini_release_noshelly`, `usp_mini_release_nopower`,
`usp_mini_loader`) has a budget in `tools/ram_budget.json`. Every byte of
static RAM is taken from the free memory the alert check needs for its
secure connection, so CI fails when a build goes above its budget
(`tools/check_ram_budget.py`) and warns when less than 64 bytes are left.
A change that really needs more RAM raises the number in that file in the
same pull request, so the growth is seen in review. To check a local
build:

```
pio run -e usp_mini_release | tee build.log
python3 tools/check_ram_budget.py --variant usp_mini_release --log build.log
```

The same workflow builds the test installer for SDC2 clocks on their
factory firmware (`installer_sdc2/`, see its `README.md`) with
`tools/build_sdc2_installer.py` and keeps the file with the run. It is a
test build: not tried on a real clock and not part of any release.

`.github/workflows/pages.yml` publishes the browser install page
(`flasher/index.html`) for the C2, NM-TV-154 and Pro boards. It needs
Settings -> Pages -> Source -> "GitHub Actions" switched on once. To look
at the site on a computer:

```
python3 tools/make_flasher_site.py --out /tmp/site
python3 -m http.server --directory /tmp/site 8000
```

The SDC2 board and the ESP8266 cubes cannot be installed from this page:
they have no data lines on the USB socket.

## Files

| Path | What it is |
|---|---|
| `src/main.cpp` | Start-up order and the main loop |
| `src/MiniMode.cpp` | Drawing of all screens |
| `src/MiniClient.cpp` | Downloads: alerts, weather, power schedule |
| `src/MiniTrust.h` | Certificates the panel trusts |
| `src/WebPortal.cpp`, `src/webui.html` | Web page and its API |
| `src/Settings.cpp` | Settings file (`/config.json`) |
| `src/MiniShelly.h` | Shelly voltage: request address, fields, voltage levels |
| `src/MiniHostPing.cpp` | Background ping of one home device (SDK ping on the ESP8266, ESP-IDF ping on the ESP32) |
| `src/MiniSvitlobot.h` | SvitloBot rules: key check, request address, when to ping or send "no power" (tried by `tests/test_svitlobot.cpp`) |
| `tools/gzip_webui.py` | Makes the settings page of every build; run it only after editing `src/loader/loader.html` or `src/web/diag.html` |
| `tools/page_builds.py` | Which settings page each variant gets; checks the page inside a built image |
| `tools/build_names.py` | The one list of builds: build names, file names, slot sizes. Writes it for the panel (`src/UpdateBuilds.h`) and the page (`src/web/update_builds.js`) |
| `tools/check_ram_budget.py`, `tools/ram_budget.json` | CI check of the static RAM of the ESP8266 builds against their budget |
| `src/MiniDecimal.h` | Writes numbers with a fraction. Use it instead of `%f`, which the ESP8266 builds leave out to save 16 KB (`tools/no_float_printf.py`) |
| `src/MiniSmoothText.cpp` | Draws smooth (anti-aliased) text |
| `src/MiniSmoothFont.h` | The smooth fonts (made by `tools/make_fonts.py`, do not edit) |
| `tools/make_fonts.py` | Rebuilds `src/MiniSmoothFont.h` from a TrueType font |
| `tools/ota_upload.py` | Uploads a firmware image over Wi-Fi |
| `tools/usp_link_check.py`, `tools/usp_link_report.py` | Watch the connection of a panel, then explain the measurements |
| `tools/mock_panel.py`, `tools/link_faults.py` | A made-up panel for the settings page, also with a bad connection |
| `tools/check_page.cjs` | Looks through every tab of the settings page, of a made-up or a real panel |
| `tools/build_sdc2_installer.py` | Builds the test installer for SDC2 clocks on their factory firmware (`installer_sdc2/`) |
| `factory_test/` | Test on a real Ultra: factory firmware, loader, USP Mini on the same Wi-Fi, and back ([README](../factory_test/README.md)) |
| `tools/leave_out_unused.py` | Build step that leaves out library functions nothing calls: pictures and video on the screen, old ciphers. It saves 34 KB on the Ultra |
| `tools/check_server_ciphers.py` | Asks every server of the panel which of the offered ciphers it takes |
| `tools/verify_usp_mini_image.py` | Checks a firmware image file |
| `tools/build_custom.py` | Builds the firmware with the features you choose ([CUSTOM_BUILD.md](CUSTOM_BUILD.md)) |
| `tools/feature_sizes.py` | Builds the firmware once without each feature and writes what each one costs |
| `tools/build_release_set.py` | Builds and checks all release images, writes `SHA256SUMS` |
| `tools/verify_release_images.py` | Checks every file of a release folder with the check of its board |
| `tools/record_tested.py` | Records a release file tested on a panel in `firmware/<version>/TESTED.json` |
| `tools/check_published_release.py` | Compares the downloaded files of a GitHub release with `SHA256SUMS` |
| `docs/openapi.yaml` | The local API for programs. After a change of `kRoutes` in `src/WebPortal.cpp` change it too (`tests/test_openapi.py` fails until you do) |
| `src/TrustRef.h` | Names a list of trusted certificates: by its number on the ESP8266, by its text on the other boards |
| `src/MiniTrustDer.h` | Certificates in binary form for the ESP8266 (made by `tools/make_trust_der.py`, do not edit) |
| `tools/make_trust_der.py` | Rebuilds `src/MiniTrustDer.h` after a change in `src/MiniTrust.h` |
| `tools/crash_where.py` | Tells in which functions a panel crashed, from its saved `/api/status` |
| `tools/panel_soak.py` | Watches a panel over its status page (power, services or a full day) and reviews saved logs |
| `tools/panel_stress.py` | Keeps a panel busy (settings page, status, screen switching, test alert, message) and checks that it does not restart; changes no setting |
| `tools/weather2_rate_check.py` | Watches the request counter of the second weather place in the status and tells whether the log proves that requests were at least 60 seconds apart (PASS, FAIL or NOT PROVEN). Only reads the status. See `docs/SECOND_WEATHER_QUALIFICATION.md`, check 4b |
| `tools/fuel_prices.py` | Collects the fuel prices of the chains into the file the Fuel screen reads (`docs/FUEL_PRICES.md`) |
| `tools/publish_fuel_prices.py` | One round of the fuel prices: the old file, the collector, publication to the branch `fuel-data`; used by GitHub and by a timer at home |
| `INSTALL_UA.md`, `INSTALL_RU.md`, `INSTALL_EN.md` | First install over the factory firmware |
| `THIRD_PARTY_NOTICES.md` | Third-party code and its licenses |
| `assets/screens/` | Screen pictures for the README, drawn from the firmware code on a PC |

After editing `src/webui.html` just build the firmware: every build makes
its page from this file. After editing `src/loader/loader.html` or `src/web/diag.html` run
`python tools/gzip_webui.py`. A build that sets a feature flag to 0 gets a smaller page without that feature's
parts ([WEB_PAGE_PARTS.md](WEB_PAGE_PARTS.md)).
Install Zopfli first (`pip install zopfli`): it packs the page about 3 KB
smaller than zlib, and CI uses it too. Without it the script and the build
use zlib, say so in their output, and the page takes that much more flash.
After changing the list in `tools/build_names.py` run
`python tools/build_names.py` (a host test fails until you do).
After changing a certificate in `src/MiniTrust.h` run
`python tools/make_trust_der.py` (a host test fails until you do).
The ESP8266 panel program has only the binary form. A build in CI fails when
the text form gets into it.

### Screen fonts

The smooth fonts are made from DejaVu Sans Bold (free to use and to embed,
see https://dejavu-fonts.github.io/License.html). To change their sizes or
characters, edit the list at the top of `tools/make_fonts.py` and run
`python tools/make_fonts.py` (needs `pillow` and `loguru`;
`--help` lists the options). It writes `src/MiniSmoothFont.h`.
