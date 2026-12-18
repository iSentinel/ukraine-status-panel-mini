# Which firmware fits my cube?

Choose the **board** first, then the **file**. Match the board to the install guide.
A similar product name, the USB bridge or the screen size alone can lead to the wrong image.

## 1. Identify the board

| Cube | Chip / flash | Board ID | Light sensor | First install | Hardware evidence |
|---|---|---|---|---|---|
| GeekMagic SmallTV-Ultra | ESP8266 / 4 MiB | `esp8266` | Yes | [Loader and web update](../INSTALL_EN.md) | 0.6.0 tested on Ultra |
| GeekMagic SmallTV, first version | ESP8266 / 4 MiB | `esp8266` | Unverified | [Loader via stock web update](../INSTALL_EN.md) | Untested |
| SDPro Smart Weather Clock | ESP8266 / 4 MiB | `esp8266` | Unverified | [SDP loader and web update](../INSTALL_EN.md) | Untested |
| JUZIPi SD PRO, SDC2 board | ESP8684H / ESP32-C2 / 4 MiB | `sdc2` | — | [CAW Clock installer or serial](../INSTALL_SDC2_EN.md) | 0.6.0 reported working |
| GeekMagic SmallTV ESP32-C2, CH340C | ESP32-C2 / 4 MiB | `c2` | — | [USB factory image](../INSTALL_ESP32_EN.md) | Untested |
| NM-TV-154 | ESP32 / 4 MiB | `nmtv` | — | [USB factory image](../INSTALL_ESP32_EN.md) | Untested |
| GeekMagic SmallTV Pro, 8 MiB | ESP32 / 8 MiB | `pro` | — | [Serial header and factory image](../INSTALL_ESP32_EN.md) | Untested |

The first three cubes share one image family. Only the Ultra has direct evidence here.
SDC2 and C2 use different pin maps. Keep their files separate.
For the **GM32-N16** follow the [hardware intake plan](proposals/HARDWARE_PRO_N16_QUALIFICATION.md).
There is no approved N16 image. The two experimental touch builds for Pro and NM-TV
are compile checks only. Loaders and factory images are for installation only.

## 2. Check the version and channel

Snapshot of 18 December 2026. The same version label can appear on different commits.
Check the build and variant in `/api/status` and the file's SHA-256 against its manifest.

| What you have | Panel images | Available features and limits |
|---|---:|---|
| [Stable 0.6.0](../firmware/0.6.0/SHA256SUMS) · [27d7c46](https://github.com/iSentinel/ukraine-status-panel-mini/tree/27d7c46) | 15 | All five board families have standard, Shelly and NoPower. One weather place, clock with optional second time, rates, crypto and fuel. |
| [ESP8266](../firmware/beta-esp8266.json) and [SDC2](../firmware/beta-sdc2.json) test builds · [0.6.1-dev2 / 3f2fa2e](https://github.com/iSentinel/ukraine-status-panel-mini/pull/65) | 6 | Adds a second weather place, combined weather and world clocks. This historical set still includes SDC2 Shelly. |
| [Development source 3e5be48](https://github.com/iSentinel/ukraine-status-panel-mini/tree/3e5be48) · [CI #533](https://github.com/iSentinel/ukraine-status-panel-mini/actions/runs/50371177075) | 12 | The table below covers these builds. The source still reports `0.6.1-dev2`. No stable 0.6.1 release is implied. |

The [stable list](../firmware/latest.json) serves ESP8266 and SDC2.
[C2](../firmware/latest-c2.json), [NM-TV](../firmware/latest-nmtv.json) and
[Pro](../firmware/latest-pro.json) have separate stable lists held at 0.6.0 pending hardware evidence.
The legacy `esp8266-full` name points to the Shelly file. Count that file once.

## 3. Compare the development builds

**Yes** means the code is present. A dash (—) means this profile lacks the feature or its prerequisite.
Fuel, MQTT and Formula 1 are off by default. Some screens also require a location, a meter or a service key.

Replace `<v>` with the build version. For example, the standard Pro file is
`usp-mini-<v>-pro.bin`. The standard build is called `_noshelly` in PlatformIO.
The unsuffixed **variant ID** `esp8266` or `pro` selects a **Shelly** file.

| Status variant | Update file | Power + bot | Shelly | Totals | Home diagnostics | Fuel | monobank | MQTT out | F1 |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| `esp8266-noshelly` | `usp-mini-<v>.bin` | Yes | — | Yes | Yes | Yes | — | Yes | Yes |
| `esp8266` | `usp-mini-<v>-shelly.bin` | Yes | Yes | Yes | Yes | Yes | — | Yes | Yes |
| `esp8266-nopower` | `usp-mini-<v>-nopower.bin` | — | — | — | — | Yes | — | Yes | Yes |
| `sdc2-noshelly` | `usp-mini-<v>-sdc2.bin` | Yes | — | Yes | Yes | Yes | Yes | — | — |
| `sdc2-nopower` | `usp-mini-<v>-sdc2-nopower.bin` | — | — | — | — | Yes | Yes | Yes | Yes |
| `c2-noshelly` | `usp-mini-<v>-c2.bin` | Yes | — | Yes | Yes | Yes | Yes | — | — |
| `c2-nopower` | `usp-mini-<v>-c2-nopower.bin` | — | — | — | — | Yes | Yes | Yes | Yes |
| `nmtv-noshelly` | `usp-mini-<v>-nmtv.bin` | Yes | — | — | — | — | Yes | — | Yes |
| `nmtv-nopower` | `usp-mini-<v>-nmtv-nopower.bin` | — | — | — | — | — | Yes | Yes | Yes |
| `pro-noshelly` | `usp-mini-<v>-pro.bin` | Yes | — | Yes | Yes | Yes | Yes | Yes | Yes |
| `pro` | `usp-mini-<v>-pro-shelly.bin` | Yes | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| `pro-nopower` | `usp-mini-<v>-pro-nopower.bin` | — | — | — | — | Yes | Yes | Yes | Yes |

**All 12 builds** include Kyiv or regional alerts, threat details and nearest targets where available,
the alert timer and display priority, clock and date with fresh primary weather, world clocks
(up to four cities), two weather places with separate or combined views, exchange and crypto rates,
screen order, brightness schedules, device diagnostics, web settings in Ukrainian, Russian and
English, backup and web update. Device diagnostics are optional and separate from home diagnostics.

- **Power + bot** includes schedules, SvitloBot panel or ping reporting and comparison with an IP estimate. An unreachable host alone cannot prove an outage. Shelly adds voltage, meter comparison and reporting by meter. Totals are estimates for today and keep unknown time separate.
- **Home diagnostics** covers reports for SvitloBot and, where compiled, the meter. NM-TV keeps the basic comparison without daily totals or these extra details.
- **Fuel** includes chain prices, the separate national average and the web generator cost calculator. For currency, PrivatBank offers USD and EUR. Select NBU for PLN on Ultra. On ESP32 monobank also offers PLN as a cross rate.
- **MQTT out** publishes panel state and Home Assistant discovery to a trusted LAN broker. Displaying incoming values depends on [#77](https://github.com/iSentinel/ukraine-status-panel-mini/pull/77) and [#114](https://github.com/iSentinel/ukraine-status-panel-mini/pull/114). Neither is part of this snapshot.
- **F1** shows the next race weekend and session countdown. On SDC2 and C2 choose NoPower for MQTT or F1. To keep the schedule on these boards, choose standard. NM-TV standard keeps F1.

### What happens when RAM is low?

On ESP8266, [#118](https://github.com/iSentinel/ukraine-status-panel-mini/pull/118) lets MQTT disconnect after an alert check
is skipped for lack of memory. Reconnection backs off from 5 to 60 minutes.
An enabled MQTT build can therefore show an offline panel while alerts recover.
[The combined Ultra test](https://github.com/iSentinel/ukraine-status-panel-mini/issues/122) with an active meter is still pending.

| Proposed feature | ESP8266 family and Pro | SDC2 and C2 | NM-TV-154 |
|---|---|---|---|
| [Local home server values](https://github.com/iSentinel/ukraine-status-panel-mini/pull/77) at `fe790aa` | All three profiles | None | NoPower only, replacing the diagnostics screen |
| [Incoming MQTT values](https://github.com/iSentinel/ukraine-status-panel-mini/pull/114) at `5b6492a` | All three profiles | None | None |

These two rows describe proposals only. An outgoing MQTT connection does not imply
a subscription. Recheck both rows after integration and before publishing any files.

### Before changing profiles

Keep a private full backup. Saving or exporting on NoPower drops the SvitloBot key.
Builds without MQTT omit its settings. Plan to re-enter them when switching back.
The next release set retires Shelly on SDC2, C2 and NM-TV. An existing Shelly installation
needs a one-time manual move to the **same board's standard update image** when available.
Check [release notes](../RELEASE_NOTES.md) and [board policy](BUILD.md) first.

### How to maintain the table

Use [the release builder](../tools/build_release_set.py) for filenames,
[release policy](../tools/check_release_dir.py) for held lists and retired profiles,
[PlatformIO](../platformio.ini) and [feature flags](../tools/page_builds.py) for overrides,
and the [board selector](../src/BoardTarget.h), [configuration](../src/config.h),
[screen rules](../src/MiniMode.cpp) and [currency rules](../src/MiniCurrency.h) for defaults
and dependencies. Keep a row tied to its source revision until the next measurement.
See the [resource measurements and proposed automated checks](OPTIMIZATION_PLAN.md).
