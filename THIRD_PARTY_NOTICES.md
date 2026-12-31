# Third-party code

| Part | Where | License |
|---|---|---|
| [smalltv-mod](https://github.com/giovi321/smalltv-mod) by giovi321: this firmware started as a fork of it | whole project | WTFPL (see `LICENSE`) |
| Device photos shown in the README, linked from smalltv-mod (`docs/public/assets/product-*.png`), not stored here | README links only | see smalltv-mod |
| smalltv-mod loader v3.17.0, unchanged file | release files only, `smalltv-mod-loader-v3.17.0.bin` | WTFPL |
| `tools/c2_link_rv32imc.py` and the SDC2 screen pin map, from smalltv-mod v3.17.0 | `tools/c2_link_rv32imc.py`, `src/board_sdc2.h` | WTFPL |
| [CAW Clock](https://github.com/caw7777/caw-clock) notes on the SDC2 board and its installer, used as information for the SDC2 guide | `INSTALL_SDC2_*.md` | MIT |
| [CAW Clock](https://github.com/caw7777/caw-clock) v1.2.0 installer for SDC2 clocks (`caw-c2/installer`, `caw-c2/src/relay_table.h`, four files of `caw-c2/src/port`), changed to install USP Mini: a test build, not in any release | `installer_sdc2/` (see its `README.md`) | MIT, text in `installer_sdc2/LICENSE-CAW-CLOCK` |
| [ukraine-fuel-prices](https://github.com/serg-ill/ukraine-fuel-prices) by serg-ill: the readers of the price pages of filling station chains, shortened and changed | `tools/fuel_prices.py` | MIT, text in `tools/LICENSE-UKRAINE-FUEL-PRICES` |
| [ESP8266 Arduino core](https://github.com/esp8266/Arduino) 3.1.2: part of every ESP8266 image | downloaded by PlatformIO at build time | [LGPL 2.1](https://github.com/esp8266/Arduino/blob/3.1.2/LICENSE); its parts have their own licences, listed in its [README](https://github.com/esp8266/Arduino/blob/3.1.2/README.md#license-and-credits) |
| [Arduino core for the ESP32](https://github.com/espressif/arduino-esp32) 3.3.13, through the pioarduino platform: part of every SDC2, C2, NM-TV-154 and Pro image | downloaded by PlatformIO at build time | [LGPL 2.1](https://github.com/espressif/arduino-esp32/blob/3.3.13/LICENSE.md) |
| [ESP-IDF](https://github.com/espressif/esp-idf) 5.5, through the pioarduino platform: part of the same images and of the SDC2 installer | downloaded by PlatformIO at build time | Apache-2.0 and the licences of its parts (FreeRTOS MIT, lwIP BSD-3-Clause, mbedTLS Apache-2.0) |
| `ESP8266mDNS` (LEAmDNS) from the [ESP8266 Arduino core](https://github.com/esp8266/Arduino) 3.1.2, with two changes | `lib/ESP8266mDNS/` (see its `README-SMALLTV.md`) | MIT; `src/ESP8266mDNS.h` is LGPL 2.1 or later. The original headers are kept |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) 7.4.3 | downloaded by PlatformIO at build time | MIT |
| [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX) 1.6.9 | downloaded by PlatformIO at build time | see its repository |
| Start sequence of the GC9B72 screen controller from [Arduino_GC9B72](https://github.com/MaliosDark/Arduino_GC9B72) | `src/PanelGc9b72.h` | MIT, `src/LICENSE-ARDUINO-GC9B72` |
| Pin map of the GeekMagic Radar 360 from [esphome-geekmagic-radar-360](https://github.com/scottbambrick/esphome-geekmagic-radar-360) | `src/board_radar360.h` (facts only, no code) | MIT |
| Letters of the 480 x 480 screens: outlines of [DejaVu Sans Bold](https://dejavu-fonts.github.io/), only the characters the firmware uses | `src/MiniOutlineFont.h` | [Bitstream Vera and DejaVu licence](https://dejavu-fonts.github.io/License.html) |
| Digits of the full-screen flip clock: [Bebas Neue](https://github.com/dharmatype/Bebas-Neue), Copyright (c) 2010 Dharma Type | `assets/fonts/BebasNeue-Regular.ttf`, `src/MiniOutlineFont.h` | SIL Open Font License 1.1, text in `assets/fonts/BebasNeue-OFL.txt` |
| Pin map of the Waveshare ESP32-S3-Touch-AMOLED-2.16 from its [examples](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-2.16) | `src/board_amoled216.h` (facts only, no code) | see its repository |
| Meaning of the touch chip's bytes from [SensorLib](https://github.com/lewisxhe/SensorLib), and of the power chip's registers from [XPowersLib](https://github.com/lewisxhe/XPowersLib) | `src/MiniTouchPacket.h`, `src/MiniBattery.h` (facts only, no code) | MIT |
| The classic 5x7 font of the Adafruit GFX library (`glcdfont.c`), the same font the GFX Library for Arduino draws, taken from `examples/font5x8.bin` of the Python package adafruit-circuitpython-framebuf 1.6.12: only the characters the firmware uses, for the screen picture test, not in the firmware | `tests/host_screen/classic_font.h` | MIT, text in the file |
| Region shapes of the alert map: [COD-AB Ukraine](https://data.humdata.org/dataset/cod-ab-ukr) v05, layer ADM1, by SSPE Kartographia and OCHA Ukraine, from the Humanitarian Data Exchange. Changed: drawn as points and made smaller, Sevastopol joined with Crimea | `assets/alert_map/regions.png`, `src/MiniAlertMapShapes.h` (see `docs/ALERT_MAP.md`) | [CC BY 3.0 IGO](https://creativecommons.org/licenses/by/3.0/igo/) |
| Occupied territory on the alert map: contains information from [VIINA](https://github.com/zhukovyuri/VIINA) 2.0 by Yuri Zhukov and Natalie Ayers, which is made available here under the Open Database License (ODbL). Changed: made smaller, lines between the regions filled in | `assets/alert_map/occupied.png`, `src/MiniOccupiedArea.h` (see `docs/ALERT_MAP.md`); both files are under the ODbL 1.0 too | [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/) |
| [ESP Web Tools](https://github.com/esphome/esp-web-tools) 10.5.2 | loaded by the browser install page (`flasher/index.html`), not stored here | Apache-2.0 |

Online services used by the firmware at run time: Kyiv Digital (Kyiv
alerts), [NEPTUN](https://neptun.in.ua/) (regional alerts, targets and the
alert map), [siren.pp.ua](https://github.com/PaulAnnekov/uasiren) (regional
alerts), [alerts.in.ua](https://alerts.in.ua/)
(ballistic missiles during an alert in Kyiv),
Open-Meteo (weather and, when the owner switches it on, the air quality:
forecast data of the Copernicus Atmosphere Monitoring Service, CAMS),
[SvitloPulse](https://svitlopulse.andrewboyko.name/api/) (power schedule)
and its backup [outage-data-ua](https://github.com/uapowerguardkit/outage-data-ua)
(schedules collected from the public pages of the operators). The settings page uses Open-Meteo and GeoNames in the
browser for the place search.

Fuel prices (the "Fuel" screen) are the averages that the filling station
chains WOG, OKKO, KLO, BVS, Marshal and Autotrans publish on their own
sites. A job on GitHub collects them into one file; the panel reads that
file from GitHub (`docs/FUEL_PRICES.md`).

The row "Average" of the same screen is the daily average price over all
filling stations of Ukraine from the open data of
[AZS24](https://azs24.com.ua/vidkryti-dani/) (azs24.com.ua), licence
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The job takes
one number per fuel for the newest day and converts it to kopecks; nothing
else is changed. The file it writes, `fuel-average.json`, names the
source in its field `src`.
