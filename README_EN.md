# 🇺🇦 Ukraine Status Panel Mini

[Українська](README_UA.md) · [Русский](README_RU.md) · [Home](README.md)

**Ukraine Status Panel Mini** is firmware for the **GeekMagic SmallTV**
desk cubes and similar clocks (ESP8266 and ESP32, 240×240 screen, list
below). It shows air raid alerts, the weather and
the power outage schedule, one screen after another. You set it up in a web
page in Ukrainian, Russian or English.

## 📟 Supported devices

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

## 📺 Screens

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

| Screen | What you see |
|---|---|
| 🕐 Clock | time, date, a small weather picture and the temperature in your city, panel IP address, an optional second clock (another city) |
| 🌍 World clock (off by default) | the time of up to four cities of your choice; a small +1 or -1 when a city already has another date |
| 🌦️ Weather | temperature, "feels like", humidity, wind, an ice warning, a forecast for 2, 3 or 5 days and, if switched on, the air quality |
| ⚡ Power | planned outages of your group today and tomorrow, time to the next change |
| 🔌 Voltage | mains voltage from a Shelly meter, all three phases for a Pro 3EM |
| 💱 Exchange rates | USD, EUR and PLN: PrivatBank (card), monobank or the National Bank |
| ⛽ Fuel (off by default) | prices of petrol A-95, diesel and gas at up to four chains of your choice: WOG, OKKO, KLO, BVS, Marshal, Autotrans, and the average of Ukraine; the web page also counts the cost of running a generator |
| 🗺️ Alert map (off by default) | all of Ukraine with every region in the colour of its alert, stripes when only some districts have one, and when the list came ([docs/ALERT_MAP.md](docs/ALERT_MAP.md)) |
| 🏎️ Sport and events (off by default) | Formula 1: the next race weekend with a countdown, the last result, drivers and teams. Football: matches and a table ([docs/SPORTS.md](docs/SPORTS.md)). Your own events and those of a calendar, with reminders ([docs/EVENTS.md](docs/EVENTS.md)). |
| 💊 Medicine reminders (off by default) | What to take, how much and when; answers on the settings page, a history and a CSV file ([docs/MEDICINES.md](docs/MEDICINES.md)). The panel only reminds and has no sound. |
| 🪙 Crypto (off by default) | up to three coins out of 24, prices in US dollars from Kraken |
| 🏠 Home server (off by default) | a title and up to four values that your smart home sends to the panel ([local API](docs/LOCAL_API.md)), for example the charge of a UPS; shown only while they are fresh |
| 🖥️ PC sensors (off by default) | processor, graphics, memory, drive, network and FPS of a Windows PC with AIDA64, with the load or the temperature in large digits, from a ready profile to import ([docs/AIDA64.md](docs/AIDA64.md)), or with LibreHardwareMonitor or HWiNFO ([docs/SERVER_SCREENS.md](docs/SERVER_SCREENS.md)) |
| 💡 SvitloBot (off by default) | whether the power is on or off, for how long, and the last report |

The bottom line of every screen shows the alert state for your city or region.

## 🚨 Alerts

- **Kyiv city**: Kyiv Digital, with the threat type (missiles, ballistic
  missiles, drones and others), and siren.pp.ua when it does not answer,
  without the threat type. Ballistic missiles also from the public report
  of alerts.in.ua ([more](docs/ALERT_SOURCES.md)).
- **Other regions**: siren.pp.ua, and NEPTUN when it does not answer
  ([more](docs/ALERT_SOURCES.md)). The builds without Shelly also show what is
  flying in the region (for example "DRONES" or "BALLISTIC, MISSILES +
  DRONES"), from the NEPTUN target list, updated about every 90 seconds.
  When NEPTUN knows where a target is, the panel also names the nearest
  one: what it is, about how far from your place and on which side (for
  example "DRONES ~23 KM / NE OF YOU").
- **Your own alert server** (off by default): a small program on a computer at
  home can tell the panel about an alert as an additional source
  ([docs/ALERT_RELAY.md](docs/ALERT_RELAY.md)).
- **Priority alert screen**: during an alert the panel shows a large alert
  page with a timer and "GO TO SHELTER". Switched off, the screens keep
  rotating with a coloured background or a coloured frame.
- **Full-screen alert in rotation** (off by default): with the priority
  screen off, the large alert screen becomes one more screen of the
  rotation while an alert is on, and goes away after the all-clear.
- The alert colour follows the most dangerous threat: purple for ballistic
  missiles, red for missiles and alerts, yellow for drones only (Kyiv). In
  regions an alert with drones only stays red: the NEPTUN target list can
  miss targets.

> ⚠️ The panel is a reminder, not an official warning system. Always follow
> official alerts.

## 💡 SvitloBot

The panel can tell your [SvitloBot](https://svitlobot.in.ua/) Telegram
channel when the power goes off and on. The channel key is in the
`@SvitloUkraineBot` bot, button "📊 Статус розгорнутий". Settings: the
**SvitloBot** tab, in every build.

- **Panel itself**: for a panel without a UPS. While there is power the
  panel pings once a minute. It goes off with the mains, and after about
  4 silent minutes SvitloBot reports "no power" by itself.
- **By Shelly**: for a panel and a router on a UPS (builds with Shelly).
  The panel pings while the Shelly answers with 50 V or more. When the
  Shelly is silent (or reads no voltage) for longer than the chosen time
  (2 minutes by default, 1-5 possible) and missed 3 checks in a row, the
  panel sends "no power" once, so the message comes at once. When the
  Shelly answers again, the panel pings again.
- **By ping of a home device**: for a panel and a router on a UPS, in
  every build (also without Shelly). Every 15 seconds the panel pings a
  device that runs only from the mains (a TV, a computer, a smart plug, a
  second router) and follows the same rules as with a Shelly.

Good to know:
- Reserve a fixed IP address for the Shelly (or the pinged device) in the
  router: a changed address looks like an outage. The pinged device must
  not sleep and must not be on the UPS.
- Until the Shelly (or the device) has answered once after the panel starts, "no power" is
  never sent, so a restart of the panel gives no false message.
- With the router not on a UPS the internet goes with the power and nothing
  can be sent. SvitloBot still notices the outage by itself in ~4 minutes.
- The requests use plain HTTP (like the ESPHome SvitloBot firmware on the
  ESP8266), so no memory goes to encryption. The channel key travels
  unencrypted.
- If another device (a phone, a router) pings the same channel, SvitloBot
  may answer "too many requests" (at most 2 in 45 seconds).

## 📦 Which firmware

Each model has up to three published builds (from 0.6.1 the NM-TV-154 has no `-shelly` build). The tables below show exactly how they differ. The file without a suffix is the build without Shelly; `-shelly` is the full build; `-nopower` has neither Shelly nor the outage schedule. The experimental touch builds are not published and are not in the tables.

| What the build has | `usp-mini-<version>.bin` | `…-shelly.bin` | `…-nopower.bin` |
|---|:-:|:-:|:-:|
| 🚨 Alerts, with the threat type and the nearest target in regions | ✅ | ✅ | ✅ |
| 🌦️ Weather, 🕐 clock, 🌍 world clock, 💱 exchange rates, 🪙 crypto | ✅ | ✅ | ✅ |
| ⚡ Power outage schedule | ✅ | ✅ | — |
| 💡 SvitloBot: report by the panel itself or by ping of a device | ✅ | ✅ | — |
| 💡 SvitloBot: report by Shelly | — | ✅ | — |
| 🔌 Mains voltage from a Shelly meter | — | ✅ | — |
| 📊 Plan vs actual on the Power screen: by ping, or also by Shelly; today's totals on the models in the table below | ✅ | ✅ | — |

For the ESP32 boards the same three builds have the board in the name: `-sdc2`, `-c2`, `-nmtv` or `-pro`, for example `usp-mini-<version>-pro-shelly.bin`. From 0.6.1 the NM-TV-154 has no Shelly build (its room is kept for new functions): a panel with the former Shelly build moves to the main build once by hand (see the release notes). The C2, NM-TV-154 and Pro boards also have a `-factory` file for the first install over a cable.

What depends on the model:

| | Ultra, SmallTV, SDPro (ESP8266) | SD PRO (SDC2) | SmallTV (ESP32-C2) | NM-TV-154 | SmallTV Pro |
|---|:-:|:-:|:-:|:-:|:-:|
| 💱 monobank rates | ✅ ¹ | ✅ | ✅ | ✅ | ✅ |
| ⛽ Fuel prices and the generator running cost on the web page | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| ⛽ Average fuel price of Ukraine (the row "Average") | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 🩺 Shelly and SvitloBot diagnostics: age of the data, failures in a row, last report taken (screens and status page) | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 📊 Today's power totals on the "Plan vs actual" Power screen | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 🩻 Diagnostics screen: firmware, uptime, Wi-Fi, memory, age of the alerts, weather and Shelly data | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 🏠 Home server values (`/api/widgets`) | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 🏎️ Sport screen | ✅ | ✅ | ✅ | ✅ | ✅ |
| 🏠 MQTT report to a broker and Home Assistant | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 🗺️ Alert map of Ukraine | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 🖥️ Own alert server as an additional source | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 🖥️ PC sensors from AIDA64 | ✅ | ✅ | ✅ | ✅ ⁴ | ✅ |
| 💡 Light sensor (automatic brightness) | ✅ ² | — | — | — | — |
| 👆 Touch button | — | — | — | — ³ | — ³ |

¹ From the version after 0.6.2 the ESP8266 models read the monobank rates from a file that this project collects several times a day, not from the bank itself ([how](docs/MONOBANK_RATES_FILE.md)). 0.6.2 has no monobank on these models: choose PrivatBank or the National Bank.

² The Ultra has it. The other ESP8266 models run the same firmware; whether they have the sensor is not checked.

³ The board has a touch button, but the published builds do not use it. The experimental touch builds are not published; the NM-TV-154 one is made without the outage schedule.

⁴ Nobody has run these functions on a real NM-TV-154. This board got them in 0.7.0, checked only by trial builds and tests on a computer. Make a backup before installing, and tell us how it went. There is no Shelly build for it.

The tables describe 0.6.2 and the code in development after it, not the files of an older release: the 0.6.1 files, for example, have no backup source of the outage schedule. A new feature that some builds leave out gets its row here when it is added.

Download from [Releases](https://github.com/iSentinel/ukraine-status-panel-mini/releases) or the [firmware/0.6.2](firmware/0.6.2/) folder.

Every update file of the current source and the version of each update list: [docs/FIRMWARE_MATRIX.md](docs/FIRMWARE_MATRIX.md) (kept current by CI).

> **Before you switch to another build**, save a full backup of the settings (System tab) and keep it to yourself: it holds your keys. The panel gives the full copy only when a page password is set (same tab). Saving on a `-nopower` file drops the SvitloBot key. Files without MQTT do not keep its settings.

## 🧰 Install

- **Factory firmware or another firmware on the cube**: follow
  [INSTALL_EN.md](INSTALL_EN.md). It takes two steps: the loader, then the
  panel firmware.
- **USP Mini already installed**: open the panel's web page,
  **System → Firmware update** and press **Check for updates**: the page
  downloads the file for your build from GitHub, checks its SHA-256 sum and
  installs it (from 0.4.1; the computer with the page needs internet).
  Or choose a `.bin` file yourself and press **Upload & flash** (in 0.4.0
  the section is called **Manual update (OTA)**). Settings are kept.
  From 0.4.2 the panel itself looks for a newer version of its build every
  12 hours and shows "↑0.4.x" after the IP address on the clock screen.
  From the next version it also says so on the whole screen for 8 seconds
  (when the new version is found, then every 4 hours), with the address
  of the web page. Never during an alert: an alert removes the message.
  For testers the same card has **Get test versions**: the panel and the
  button then also offer test builds made before a release.
  To go back, tick **Show earlier versions** there
  ([docs/EARLIER_VERSIONS.md](docs/EARLIER_VERSIONS.md)).

## ⚙️ Settings

Open `http://usp-<model>-<6 characters>.local/`, for example `http://usp-ultra-a1b2c3.local/`, or the IP address shown on the clock screen. The model word is `ultra` (ESP8266 build: SmallTV-Ultra, the first SmallTV and SDPro), `sdc2`, `c2`, `nmtv` or `pro`; the 6 characters are the end of the Wi-Fi MAC address.

> **Name change after the update.** Panels that used the automatic name `usp-mini-<12 characters>` get the new short name after the update. Bookmarks and router entries made by the old name stop working; an address reservation made by MAC keeps working. A name you typed yourself on the Wi-Fi tab stays.

| Tab | What is there |
|---|---|
| 📊 Status | the panel state, alerts, weather and memory |
| 📶 Wi-Fi | up to 4 networks (2.4 GHz only), device name, setup hotspot |
| 📍 Place | find your city: it sets the weather, sunrise and sunset, and can also set the time zone, the alert region and the power operator; a second weather place with a weather screen of its own (for example Kyiv while you live in Warsaw) |
| 🖥️ Screens | which screens to show and for how long, time and date format, look of the clock (plain digits or flip cards), second clock, the four cities of the world clock; any of the status dots in the corner can be switched off |
| 🌦️ Weather | forecast for 2, 3 or 5 days; which lines the weather screen shows (feels like, humidity, wind, ice warning); air quality; a moving weather picture |
| 💡 Brightness | brightness, light sensor, night mode, sunrise and sunset fade |
| 🚨 Alerts | alerts on or off, region, timer, priority screen, alert colour as a frame |
| ⚡ Power | operator and group of the outage schedule; screen layout (two 12-hour bands, list of the next outages, or a grid of 24 hours); Shelly address and model |
| 💡 SvitloBot | power reports to a SvitloBot channel: panel itself, by Shelly or by ping of a device |
| 🏠 MQTT | optional report of the panel state to an MQTT broker and Home Assistant ([details](docs/MQTT_HOME_ASSISTANT.md)) |
| 🖥️ AIDA64 | optional reading of PC sensors from AIDA64: address of the PC, ready profile, colour limits, readings now ([details](docs/AIDA64.md), [if the PC does not answer](docs/AIDA64_FIREWALL_EN.md)) |
| 🛠️ System | language, firmware update, settings backup, page password, screen orientation and colours, reboot |

### 📶 If the panel often loses the connection

The panel works only in a 2.4 GHz Wi-Fi network. Wireless keyboards and mice
with a USB receiver use the same frequency, and some of them disturb Wi-Fi
devices nearby. This happened with a keyboard 30 cm away from a panel: a part
of the data did not arrive, and some alert checks failed.

- **How to check:** switch the wireless keyboard and mouse off for 10 minutes,
  then on for 10 minutes, and repeat this two or three times. If the failures
  come with them and go without them each time, they are the likely cause. Once
  is not enough: failures come unevenly.
- **What can help:** move the panel away from them, put the USB receiver
  farther from the panel on an extension cable, or connect the keyboard by
  cable.

A panel with ESP8266 (the `ultra` build) softens this by itself but cannot
remove it fully.

## 🛟 Rescue mode

If the panel restarts by itself 3 times in a row, it starts the
`USP-mini-Setup` hotspot (the password is on the screen) and the page
`http://192.168.4.1/` for a firmware update. Settings are not changed. After
10 minutes with nobody connected it restarts normally.

What else the panel does by itself when a server does not answer, and what
the reasons of a restart mean: [How the panel recovers by itself](docs/SELF_RECOVERY.md).

## 🌐 Data sources

Kyiv Digital, [siren.pp.ua](https://github.com/PaulAnnekov/uasiren),
[NEPTUN](https://neptun.in.ua/) and [alerts.in.ua](https://alerts.in.ua/) (alerts), Open-Meteo
(weather and, when switched on, the air quality: forecast data of the
Copernicus Atmosphere Monitoring Service, CAMS),
[SvitloPulse](https://svitlopulse.andrewboyko.name/api/) (power
schedule; when it does not answer,
[outage-data-ua](https://github.com/uapowerguardkit/outage-data-ua), [how](docs/POWER_BACKUP.md)). Fuel prices come from the public price pages of the chains,
collected into one small file ([how](docs/FUEL_PRICES.md)); the
average of Ukraine is the open data of [AZS24](https://azs24.com.ua/vidkryti-dani/)
(CC BY 4.0). The place search in the web page uses Open-Meteo and GeoNames in
your browser.

## 🔗 More

- 🧩 [A firmware with your own set of features](docs/CUSTOM_BUILD.md)
- 🛠️ [Build and developer notes](docs/BUILD.md)
- 🏠 [Panel requests for a smart home](docs/LOCAL_API.md)
- 📝 [Release notes](RELEASE_NOTES.md)
- 📜 [Third-party code and licenses](THIRD_PARTY_NOTICES.md)
