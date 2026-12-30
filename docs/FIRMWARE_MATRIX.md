# Which firmware fits my cube?

Choose the **board** first, then the **file**. Match the board to the install guide.
A similar product name, the USB bridge or the screen size alone can lead to the wrong image.

## 1. Identify the board

| Cube | Chip / flash | Board ID | Light sensor | First install | Hardware evidence |
|---|---|---|---|---|---|
| GeekMagic SmallTV-Ultra | ESP8266 / 4 MiB | `esp8266` | Yes | [Loader and web update](../INSTALL_EN.md) | 0.6.2 tested on Ultra |
| GeekMagic SmallTV, first version | ESP8266 / 4 MiB | `esp8266` | Unverified | [Loader via stock web update](../INSTALL_EN.md) | Untested |
| SDPro Smart Weather Clock (JUZIPi SD PRO, ESP8266 board) | ESP8266 / 4 MiB | `esp8266` | Unverified | [SDP loader and web update](../INSTALL_EN.md) | 0.6.2 reported working by one user, installed over Mini-Display 0.3.0 |
| JUZIPi SD PRO, SDC2 board | ESP8684H / ESP32-C2 / 4 MiB | `sdc2` | — | [CAW Clock installer or serial](../INSTALL_SDC2_EN.md) | 0.6.1 and test versions of 0.6.2 reported working |
| GeekMagic SmallTV ESP32-C2, CH340C | ESP32-C2 / 4 MiB | `c2` | — | [USB factory image](../INSTALL_ESP32_EN.md) | Untested |
| NM-TV-154 | ESP32 / 4 MiB | `nmtv` | — | [USB factory image](../INSTALL_ESP32_EN.md) | Untested |
| GeekMagic SmallTV Pro, 8 MiB | ESP32 / 8 MiB | `pro` | — | [Serial header and factory image](../INSTALL_ESP32_EN.md) | Untested |

The first three cubes share one image family. Only the Ultra was tested by us.
SDC2 and C2 use different pin maps. Keep their files separate.
For the **GM32-N16** follow the [hardware intake plan](proposals/HARDWARE_PRO_N16_QUALIFICATION.md).
There is no approved N16 image. The two experimental touch builds for Pro and NM-TV
are compile checks only. Loaders and factory images are for installation only.

## 2. Check the version and channel

The same version label can appear on different commits. Check the build
and variant in `/api/status` and the file's SHA-256 against its list.
The table shows what each update list in [firmware/](../firmware/) offers
now. A file named in two entries of one list (the old `esp8266-full`
name points to the Shelly file) counts once.

<!-- BEGIN lists: made by tools/firmware_matrix.py, do not edit -->
| List | Version | Panel files |
|---|---|---|
| [beta-c2.json](../firmware/beta-c2.json) | `0.6.2` | 3 |
| [beta-esp8266.json](../firmware/beta-esp8266.json) | `0.6.2` | 3 |
| [beta-nmtv.json](../firmware/beta-nmtv.json) | `0.6.2` | 2 |
| [beta-pro.json](../firmware/beta-pro.json) | `0.6.2` | 3 |
| [beta-sdc2.json](../firmware/beta-sdc2.json) | `0.6.2` | 3 |
| [latest-c2.json](../firmware/latest-c2.json) | `0.6.0` | 3 |
| [latest-nmtv.json](../firmware/latest-nmtv.json) | `0.6.0` | 3 |
| [latest-pro.json](../firmware/latest-pro.json) | `0.6.0` | 3 |
| [latest.json](../firmware/latest.json) | `0.6.2` | 6 |
<!-- END lists: tools/firmware_matrix.py -->

`latest.json` is the stable list of ESP8266 and SDC2. C2, NM-TV and Pro
have their own stable lists; they stay on an older version until a panel
of that board is tested (`HELD_BOARDS` in `tools/check_release_dir.py`).
The `beta-*.json` lists are for panels with test updates switched on.

## 3. Compare the builds of the current source

**Yes** means the code is present. A dash (—) means this profile lacks the feature or its prerequisite.
Fuel, MQTT and Formula 1 are off by default. Some screens also require a location, a meter or a service key.

Replace `<v>` with the build version. For example, the standard Pro file is
`usp-mini-<v>-pro.bin`. The standard build is called `_noshelly` in PlatformIO.
The unsuffixed **variant ID** `esp8266` or `pro` selects a **Shelly** file.
A release of this source uses the version shown here; a stable release is
published only by the owner's decision.

<!-- BEGIN builds: made by tools/firmware_matrix.py, do not edit -->
Version in the source: `0.7.0-dev1`.

| Status variant | Update file | Power + bot | Shelly | Totals | Home diagnostics | Fuel | monobank | MQTT out | Widgets | MQTT in | F1 | AIDA64 | Alert map | Own alert server |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `esp8266-noshelly` | `usp-mini-<v>.bin` | Yes | — | Yes | Yes | Yes | File | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `esp8266` | `usp-mini-<v>-shelly.bin` | Yes | Yes | Yes | Yes | Yes | File | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `esp8266-nopower` | `usp-mini-<v>-nopower.bin` | — | — | — | — | Yes | File | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `sdc2-noshelly` | `usp-mini-<v>-sdc2.bin` | Yes | — | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `sdc2` | `usp-mini-<v>-sdc2-shelly.bin` | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `sdc2-nopower` | `usp-mini-<v>-sdc2-nopower.bin` | — | — | — | — | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `c2-noshelly` | `usp-mini-<v>-c2.bin` | Yes | — | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `c2` | `usp-mini-<v>-c2-shelly.bin` | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `c2-nopower` | `usp-mini-<v>-c2-nopower.bin` | — | — | — | — | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `nmtv-noshelly` | `usp-mini-<v>-nmtv.bin` | Yes | — | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `nmtv-nopower` | `usp-mini-<v>-nmtv-nopower.bin` | — | — | — | — | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `pro-noshelly` | `usp-mini-<v>-pro.bin` | Yes | — | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `pro` | `usp-mini-<v>-pro-shelly.bin` | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `pro-nopower` | `usp-mini-<v>-pro-nopower.bin` | — | — | — | — | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
<!-- END builds: tools/firmware_matrix.py -->

**All builds in the table** include Kyiv or regional alerts, threat details and nearest targets where available,
the alert timer and display priority, clock and date with fresh primary weather, world clocks
(up to four cities), two weather places with separate or combined views, exchange and crypto rates,
screen order, brightness schedules, device diagnostics, web settings in Ukrainian, Russian and
English, backup and web update. Device diagnostics are optional and separate from home diagnostics.

- **Power + bot** includes schedules, SvitloBot panel or ping reporting and comparison with an IP estimate. An unreachable host alone cannot prove an outage. Shelly adds voltage, meter comparison and reporting by meter. Totals are estimates for today and keep unknown time separate.
- **Home diagnostics** covers reports for SvitloBot and, where compiled, the meter.
- **Fuel** includes chain prices, the separate national average and the web generator cost calculator. For currency, PrivatBank offers USD and EUR. NBU offers PLN too, and monobank offers it as a cross rate. "File" in the monobank column: the panel reads the bank's rates from the project's [hourly file](MONOBANK_RATES_FILE.md), not from the bank itself.
- **MQTT out** publishes panel state and Home Assistant discovery to a trusted LAN broker.
- **Widgets** adds the Home server screen. Send a title and up to four values to [`POST /api/widgets`](LOCAL_API.md). Every profile supports it.
- **MQTT in** feeds the same screen from [one MQTT topic](MQTT_HOME_ASSISTANT.md) in every profile. Leave the topic empty to disable input. Publish fresh values before they expire. The panel skips retained messages.
- **NM-TV-154** has these functions since 0.7.0, except Shelly. Nobody has run them on a real NM-TV-154: they were checked by trial builds and tests on a computer only.
- **F1** shows the next race weekend and session countdown. Every profile has it.

### What happens when RAM is low?

On ESP8266, [#118](https://github.com/iSentinel/ukraine-status-panel-mini/pull/118) lets MQTT disconnect after an alert check
is skipped for lack of memory. Reconnection backs off from 5 to 60 minutes.
An enabled MQTT build can therefore show an offline panel while alerts recover.
The combined Ultra test with an active meter is tracked in [#122](https://github.com/iSentinel/ukraine-status-panel-mini/issues/122).

### Before changing profiles

Keep a private full backup. Saving or exporting on NoPower drops the SvitloBot key.
Builds without MQTT omit its settings. Plan to re-enter them when switching back.
The next release set retires Shelly on NM-TV. An existing Shelly installation there
needs a one-time manual move to the **same board's standard update image** when available.
Check [release notes](../RELEASE_NOTES.md) and [board policy](BUILD.md) first.

### How the tables stay current

The two tables between the marker lines are made by
[tools/firmware_matrix.py](../tools/firmware_matrix.py), never by hand.
It reads the update lists in `firmware/`, the version in `src/config.h`,
the release builds of [the release builder](../tools/build_release_set.py)
and the build flags of each one in [platformio.ini](../platformio.ini),
with the defaults of the source headers. Which feature needs which other
one is in [tools/feature_list.py](../tools/feature_list.py), the list of
every optional feature. After a change of any of them run
`python3 tools/firmware_matrix.py`. CI runs it with `--check` and fails
when the page is out of date (`tests/test_firmware_matrix.py`).
The text outside the tables (boards and notes) is kept by hand.
See the [resource measurements and proposed automated checks](OPTIMIZATION_PLAN.md).
