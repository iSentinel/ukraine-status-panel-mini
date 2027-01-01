<p align="center">
  <a href="README_UA.md"><img src="https://img.shields.io/badge/🇺🇦_Українська-FFD700?style=for-the-badge" alt="Українська"></a>
  <a href="README_RU.md"><img src="https://img.shields.io/badge/🇷🇺_Русский-3B82F6?style=for-the-badge" alt="Русский"></a>
  <a href="README_EN.md"><img src="https://img.shields.io/badge/🇬🇧_English-0A84FF?style=for-the-badge" alt="English"></a>
</p>

<h1 align="center">🇺🇦 Ukraine Status Panel Mini</h1>
<p align="center"><strong>Air raid alerts, weather and the power outage schedule on a tiny desk cube.</strong></p>
<p align="center">GeekMagic SmallTV family · ESP8266 and ESP32 · 240×240 screen · Web settings in 3 languages · Optional Shelly</p>

<p align="center">
  <img src="https://img.shields.io/badge/ESP8266%20·%20ESP32--C2%20·%20ESP32-4%E2%80%938MB-E7352C?style=for-the-badge&logo=espressif" alt="ESP8266, ESP32-C2, ESP32">
  <img src="https://img.shields.io/badge/PlatformIO-espressif8266%204.2.1-F5822A?style=for-the-badge&logo=platformio&logoColor=white" alt="PlatformIO">
  <a href="https://github.com/iSentinel/ukraine-status-panel-mini/releases"><img src="https://img.shields.io/github/v/release/iSentinel/ukraine-status-panel-mini?style=for-the-badge&color=0A84FF" alt="Release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-WTFPL-22C55E?style=for-the-badge" alt="License WTFPL"></a>
</p>

---

## Screens

<p align="center">
  <img src="assets/screens/clock.png" width="200" alt="Clock">
  <img src="assets/screens/weather.png" width="200" alt="Weather">
  <img src="assets/screens/currency.png" width="200" alt="Exchange rates">
</p>
<p align="center">
  <img src="assets/screens/power.png" width="200" alt="Power outage schedule (grid)">
  <img src="assets/screens/power-list.png" width="200" alt="Power outage schedule (list)">
  <img src="assets/screens/voltage.png" width="200" alt="Shelly voltage">
</p>
<p align="center">
  <img src="assets/screens/alert-kyiv.png" width="200" alt="Kyiv alert">
  <img src="assets/screens/alert-region.png" width="200" alt="Regional alert">
  <img src="assets/screens/alert-frame.png" width="200" alt="Alert frame round the clock screen">
</p>
<p align="center">
  <img src="assets/screens/alert-nearest.png" width="200" alt="Regional alert with the nearest target">
  <img src="assets/screens/fuel.png" width="200" alt="Fuel prices">
  <img src="assets/screens/crypto.png" width="200" alt="Crypto rates">
</p>
<p align="center">
  <img src="tests/screens/map-uk.png" width="200" alt="Alert map of Ukraine">
  <img src="tests/screens/world-4-uk.png" width="200" alt="World clock">
  <img src="tests/screens/weather-two-places.png" width="200" alt="Weather in two places">
</p>
<p align="center">
  <img src="tests/screens/sports-uk.png" width="200" alt="Formula 1">
  <img src="tests/screens/aida64-large-temperature.png" width="200" alt="PC sensors with large temperature">
  <img src="tests/screens/aida64-gpu-fps-uk.png" width="200" alt="PC sensors with FPS">
</p>
<p align="center">
  <img src="tests/screens/widgets-rows-colours-uk.png" width="200" alt="Values from the home server">
  <img src="tests/screens/svitlobot-uk.png" width="200" alt="SvitloBot as a timer">
  <img src="tests/screens/clock-no-dots.png" width="200" alt="Clock with the status dots hidden">
</p>
<p align="center">
  <img src="tests/screens/theme-blue-yellow-weather-uk.png" width="200" alt="Colour themes">
  <img src="tests/screens/own-home-uk.png" width="200" alt="A screen of your own">
  <img src="tests/screens/timer-round-uk.png" width="200" alt="Timer">
</p>
<p align="center">
  <img src="tests/screens/power-bands-uk.png" width="200" alt="Power outage schedule (two bands)">
  <img src="tests/screens/widgets-battery-uk.png" width="200" alt="Battery of a UPS or a power station">
  <img src="tests/screens/widgets-cards-two-uk.png" width="200" alt="Large values from the home server">
</p>
<p align="center"><sub>Pictures are drawn on a PC from the firmware's own drawing code (0.5.4 to 0.6.2), with made-up data.</sub></p>

## Supported devices

<table>
<tr><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-ultra.png" width="200" alt="GeekMagic SmallTV-Ultra"></td><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-8266.png" width="170" alt="GeekMagic SmallTV (ESP8266)"></td><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-sdpro.png" width="200" alt="SDPro Smart Weather Clock"></td><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/e546abcc8a520a0e59e7fbe0eb4d7b643d269f7d/docs/public/assets/product-sdc2.jpg" width="160" alt="JUZIPi SD PRO (SDC2)"></td></tr>
<tr><td align="center"><b>GeekMagic SmallTV-Ultra</b> (ESP8266)<br>✅ tested · <a href="INSTALL_EN.md">install</a></td><td align="center"><b>GeekMagic SmallTV</b> (ESP8266, first version)<br>🟡 not tested, at your own risk · <a href="INSTALL_EN.md">install</a></td><td align="center"><b>SDPro Smart Weather Clock</b> (JUZIPi SD PRO on ESP8266, Ultra clone)<br>🟢 0.6.2 works for a user · <a href="INSTALL_EN.md">install</a></td><td align="center"><b><a href="https://www.aliexpress.com/item/1005011924447121.html">JUZIPi SD PRO</a></b> (SDC2 board, ESP32-C2)<br>✅ tested · <a href="INSTALL_SDC2_EN.md">install</a></td></tr>
<tr><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-c2.png" width="170" alt="GeekMagic SmallTV (ESP32-C2)"></td><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-esp32.png" width="170" alt="NM-TV-154"></td><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-pro.png" width="170" alt="GeekMagic SmallTV Pro"></td></tr>
<tr><td align="center"><b>GeekMagic SmallTV</b> (ESP32-C2, CH340C)<br>🟡 not tested, at your own risk · <a href="INSTALL_ESP32_EN.md">install</a></td><td align="center"><b>NM-TV-154</b> (ESP32)<br>🟡 not tested, at your own risk · <a href="INSTALL_ESP32_EN.md">install</a></td><td align="center"><b>GeekMagic SmallTV Pro</b> (ESP32, 8 MB)<br>🟡 not tested, at your own risk · <a href="INSTALL_ESP32_EN.md">install</a></td></tr>
</table>

The ESP8266 devices (first three) have an ESP-12F with 4 MB flash and a 1.54" 240×240 ST7789 screen; they share one firmware file. The ESP32 devices have their own builds with the model in the file name (`-sdc2`, `-c2`, `-nmtv`, `-pro`). Devices marked 🟡 run the same code but nobody has tested them yet: take a backup before installing, and tell us how it went.

> ⚠️ Nobody has tested the builds marked 🟡 on a real device. You install them at your own risk: the authors accept no claims if the device stops working or is damaged.

<sub>Device photos: [smalltv-mod](https://github.com/giovi321/smalltv-mod) (WTFPL).</sub>

### 🔜 Planned

These devices are planned for support. There is no firmware to download for them yet: it will appear after a check on the real device.

<table>
<tr><th>Device</th><th>Clock</th><th>Alert</th><th>Power outages</th></tr>
<tr><td align="center"><img src="https://ae-pic-a1.aliexpress-media.com/kf/S1d05b93b162d4b4eab4056951fb66413o.png" width="170" alt="GeekMagic Radar 360"><br><b>GeekMagic Radar 360</b> (ESP32-S3)<br>round 2.1", 360×360<br>shop: <a href="https://www.aliexpress.com/item/1005013407945060.html">AliExpress</a></td><td align="center"><img src="assets/screens/planned/radar360-clock.png" width="200" alt="GeekMagic Radar 360: Clock"></td><td align="center"><img src="assets/screens/planned/radar360-alert.png" width="200" alt="GeekMagic Radar 360: Alert"></td><td align="center"><img src="assets/screens/planned/radar360-power.png" width="200" alt="GeekMagic Radar 360: Power outages"></td></tr>
<tr><td align="center"><img src="https://www.waveshare.com/media/catalog/product/cache/1/image/560x560/9df78eab33525d08d6e5fb8d27136e95/e/s/esp32-s3-touch-amoled-2.16-1.jpg" width="170" alt="Waveshare ESP32-S3-Touch-AMOLED-2.16"><br><b>Waveshare ESP32-S3-Touch-AMOLED-2.16</b> (ESP32-S3)<br>AMOLED 2.16", 480×480, touch<br>shop: <a href="https://www.waveshare.com/esp32-s3-touch-amoled-2.16.htm">Waveshare</a> · <a href="https://www.aliexpress.com/item/1005011930415731.html">AliExpress</a></td><td align="center"><img src="assets/screens/planned/amoled216-clock.png" width="200" alt="Waveshare ESP32-S3-Touch-AMOLED-2.16: Clock"></td><td align="center"><img src="assets/screens/planned/amoled216-alert.png" width="200" alt="Waveshare ESP32-S3-Touch-AMOLED-2.16: Alert"></td><td align="center"><img src="assets/screens/planned/amoled216-power.png" width="200" alt="Waveshare ESP32-S3-Touch-AMOLED-2.16: Power outages"></td></tr>
<tr><td align="center"><img src="https://www.waveshare.com/media/catalog/product/cache/1/image/560x560/9df78eab33525d08d6e5fb8d27136e95/e/s/esp32-s3-touch-lcd-3.49-5.jpg" width="170" alt="Waveshare / SpotPear ESP32-S3-Touch-LCD-3.49"><br><b>Waveshare / SpotPear ESP32-S3-Touch-LCD-3.49</b> (ESP32-S3)<br>long bar 3.49", 640×172, touch<br>shop: <a href="https://www.waveshare.com/esp32-s3-touch-lcd-3.49.htm">Waveshare</a> · <a href="https://www.aliexpress.com/item/1005009982360416.html">AliExpress</a> · <a href="https://www.aliexpress.com/item/1005009894437640.html">AliExpress (SpotPear)</a></td><td align="center"><img src="assets/screens/planned/strip349-clock.png" width="200" alt="Waveshare / SpotPear ESP32-S3-Touch-LCD-3.49: Clock"></td><td align="center"><img src="assets/screens/planned/strip349-alert.png" width="200" alt="Waveshare / SpotPear ESP32-S3-Touch-LCD-3.49: Alert"></td><td align="center"><img src="assets/screens/planned/strip349-power.png" width="200" alt="Waveshare / SpotPear ESP32-S3-Touch-LCD-3.49: Power outages"></td></tr>
<tr><td align="center"><img src="https://cdn-static.spotpear.com/uploads/picture/product/esp32/ESP32-S3-AI-1.54-MUMA/0%E9%A6%96%E5%9B%BE1-ESP32-S3-AI-1.54-MUMA-04-1.jpg" width="170" alt="SpotPear ESP32-S3 1.54&quot; MUMA"><br><b>SpotPear ESP32-S3 1.54" MUMA</b> (ESP32-S3)<br>1.54", 240×240<br>shop: <a href="https://spotpear.com/shop/ESP32-S3-AI-1.54-inch-LCD-Display-TouchScreen-N16R8-muma-DeepSeek.html">SpotPear</a> · <a href="https://www.aliexpress.com/item/1005008884232596.html">AliExpress</a></td><td align="center"><img src="tests/screens/clock-uk.png" width="200" alt="SpotPear ESP32-S3 1.54&quot; MUMA: Clock"></td><td align="center"><img src="tests/screens/alert-kyiv-ballistic-uk.png" width="200" alt="SpotPear ESP32-S3 1.54&quot; MUMA: Alert"></td><td align="center"><img src="tests/screens/theme-forest-power-uk.png" width="200" alt="SpotPear ESP32-S3 1.54&quot; MUMA: Power outages"></td></tr>
</table>

The screens show what to expect: they are drawn on a PC from the firmware's own drawing code, with made-up data. They are not photos of a working device, and details may still change.

<sub>Device photos: the shops linked in the table (Waveshare, SpotPear, AliExpress).</sub>

## What it does

<table>
<tr><td>🚨 <b>Air raid alerts</b>: Kyiv (Kyiv Digital, backup siren.pp.ua) or any region (siren.pp.ua, backup NEPTUN), with the threat type</td><td>⏱️ Alert timer and a full-screen alert page</td></tr>
<tr><td>🌦️ <b>Weather</b> now and for up to 3 days (Open-Meteo)</td><td>🕐 <b>Clock</b> with the date and a second time zone</td></tr>
<tr><td>⚡ <b>Power outage schedule</b> for your group (SvitloPulse)</td><td>🔌 <b>Mains voltage</b> from a Shelly meter (optional)</td></tr>
<tr><td>🌐 <b>Web settings</b> in Ukrainian, Russian and English</td><td>🌙 Night mode and sunrise / sunset brightness</td></tr>
<tr><td>💱 <b>Exchange rates</b>: PrivatBank, monobank or the National Bank</td><td>🔲 Alert frame round the other screens</td></tr>
<tr><td>🗺️ <b>Alert map</b> of all Ukraine</td><td>🖥️ <b>PC sensors</b> and FPS from AIDA64</td></tr>
<tr><td>🏠 <b>MQTT and Home Assistant</b>, values and messages from your home</td><td>🌍 World clock, a second weather place, Formula 1, fuel prices and crypto</td></tr>
<tr><td>🔄 Firmware update over Wi‑Fi from the web page</td><td>🛟 Rescue mode if the panel keeps restarting</td></tr>
</table>

## Which firmware to choose

[Compare models, versions and features for each firmware file](docs/FIRMWARE_MATRIX.md). Check the board ID before choosing an image.

| File | 🚨 Alerts | 🎯 Threat type in regions | ⚡ Power schedule | 💡 SvitloBot | 🔌 Shelly |
|---|:-:|:-:|:-:|:-:|:-:|
| `usp-mini-<version>.bin` | ✅ | ✅ | ✅ | ✅ | — |
| `usp-mini-<version>-shelly.bin` | ✅ | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-<version>-nopower.bin` | ✅ | ✅ | — | — | — |
| `usp-mini-loader-<version>.bin` | loader for the first install over the factory firmware | | | | |
| `smalltv-mod-loader-v3.17.0.bin` | spare loader | | | | |

ESP32 filenames include `-sdc2`, `-c2`, `-nmtv` or `-pro`. For example, `usp-mini-<version>-pro-shelly.bin` is for the 8 MiB Pro. From 0.6.1 NM-TV-154 has no Shelly build: its room is kept for new functions. Such a panel needs a one-time manual move from the former Shelly build to the standard image for the same board when available (see the release notes). The C2, NM-TV-154 and Pro boards also have a `-factory` file for the first install over a cable.

What else differs between the builds and the models (monobank, fuel prices, today's power totals, light sensor, touch button): see the tables in [README_EN.md](README_EN.md#-which-firmware).

Nobody has run the firmware on a real NM-TV-154: its functions were checked only by trial builds and tests on a computer. The experimental touch build for this board is made without the outage schedule and is not published.

Download from [Releases](https://github.com/iSentinel/ukraine-status-panel-mini/releases) (with the list of changes) or from the [firmware/0.6.2](firmware/0.6.2/) folder, with `SHA256SUMS`.
Keep a private full backup before switching builds (it needs a page password: System tab, Password). Saving on NoPower drops the SvitloBot key. Builds without MQTT omit its settings.

## Install

| | 🇺🇦 | 🇷🇺 | 🇬🇧 |
|---|---|---|---|
| 📘 Guide | [README_UA.md](README_UA.md) | [README_RU.md](README_RU.md) | [README_EN.md](README_EN.md) |
| 🧰 First install over the factory firmware | [INSTALL_UA.md](INSTALL_UA.md) | [INSTALL_RU.md](INSTALL_RU.md) | [INSTALL_EN.md](INSTALL_EN.md) |

Already running USP Mini? In the web page open **System → Firmware update** and press **Check for updates** (from 0.4.1), or upload a `.bin` there (0.4.0: **System → Manual update (OTA)**).

## For developers

- [Event history: power cuts, alerts and restarts kept on the panel](docs/EVENT_HISTORY.md)
- [Diagnostic firmware: sends reports about its work, installed only by hand](docs/DIAG_FIRMWARE.md)
- [Optimization plan and measured flash and RAM use by build](docs/OPTIMIZATION_PLAN.md)
- 🛠️ [Build and developer notes](docs/BUILD.md): PlatformIO environments, `tools/build_release_set.py`, source tree
- 🧩 [A firmware with your own set of features](docs/CUSTOM_BUILD.md): `tools/build_custom.py` or a form in GitHub Actions
- 🧮 [Several panels](docs/SEVERAL_PANELS.md): one list with versions, and what differs in their settings (`tools/panels.py`)
- 📦 [Move the settings](docs/MOVE_SETTINGS.md) to another panel: what moves, what stays, what to correct
- 📝 [Release notes](RELEASE_NOTES.md)
- 📜 [Third-party code and licenses](THIRD_PARTY_NOTICES.md)

## Privacy and safety

- 🔒 No passwords, keys or home addresses in the source or the release files.
- 🔌 Shelly is read only: the panel never switches anything.
- 📶 The panel talks only to the alert, weather and schedule services it shows, to time servers (`pool.ntp.org`, `time.nist.gov`), to your Shelly in the home network and, when you switch it on, to SvitloBot (`api.svitlobot.in.ua`, plain HTTP).
- ⚠️ Alerts on the panel are a reminder, not an official warning system. Follow official alerts.

---

<p align="center"><strong>Alerts. Weather. Power. One small cube.</strong></p>
