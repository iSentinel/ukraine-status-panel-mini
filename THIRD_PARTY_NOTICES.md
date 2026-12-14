# Third-party code

| Part | Where | License |
|---|---|---|
| [smalltv-mod](https://github.com/giovi321/smalltv-mod) by giovi321: this firmware started as a fork of it | whole project | WTFPL (see `LICENSE`) |
| Device photos shown in the README, linked from smalltv-mod (`docs/public/assets/product-*.png`), not stored here | README links only | see smalltv-mod |
| smalltv-mod loader v3.17.0, unchanged file | release files only, `smalltv-mod-loader-v3.17.0.bin` | WTFPL |
| `tools/c2_link_rv32imc.py` and the SDC2 screen pin map, from smalltv-mod v3.17.0 | `tools/c2_link_rv32imc.py`, `src/board_sdc2.h` | WTFPL |
| [CAW Clock](https://github.com/caw7777/caw-clock) notes on the SDC2 board and its installer, used only as information for the SDC2 guide (no code copied) | `INSTALL_SDC2_*.md` | MIT |
| `ESP8266mDNS` (LEAmDNS) from the [ESP8266 Arduino core](https://github.com/esp8266/Arduino) 3.1.2, with two changes | `lib/ESP8266mDNS/` (see its `README-SMALLTV.md`) | MIT, headers kept in every file |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) 7.4.3 | downloaded by PlatformIO at build time | MIT |
| [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX) 1.6.9 | downloaded by PlatformIO at build time | see its repository |
| [ESP Web Tools](https://github.com/esphome/esp-web-tools) 10.5.2 | loaded by the browser install page (`flasher/index.html`), not stored here | Apache-2.0 |

Online services used by the firmware at run time: Kyiv Digital (Kyiv
alerts), [NEPTUN](https://neptun.in.ua/) (regional alerts and targets),
Open-Meteo (weather), [SvitloPulse](https://svitlopulse.andrewboyko.name/api/)
(power schedule). The settings page uses Open-Meteo and GeoNames in the
browser for the place search.
