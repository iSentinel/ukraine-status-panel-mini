# 🇺🇦 Ukraine Status Panel Mini

[Українська](README_UA.md) · [Русский](README_RU.md) · [Home](README.md)

**Ukraine Status Panel Mini** is firmware for the **GeekMagic SmallTV Ultra**
desk cube (ESP8266, 240×240 screen). It shows air raid alerts, the weather and
the power outage schedule, one screen after another. You set it up in a web
page in Ukrainian, Russian or English.

## 📟 Supported devices

<table>
<tr><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-ultra.png" width="200" alt="GeekMagic SmallTV-Ultra"></td><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-8266.png" width="170" alt="GeekMagic SmallTV (ESP8266)"></td><td align="center"><img src="https://raw.githubusercontent.com/giovi321/smalltv-mod/a5d33e14/docs/public/assets/product-sdpro.png" width="200" alt="SDPro Smart Weather Clock"></td><td align="center">⌚</td></tr>
<tr><td align="center"><b>GeekMagic SmallTV-Ultra</b><br>✅ tested</td><td align="center"><b>GeekMagic SmallTV</b> (ESP8266, first version)<br>🟡 same chip and screen, not tested</td><td align="center"><b>SDPro Smart Weather Clock</b><br>🟡 Ultra clone, not tested</td><td align="center"><b><a href="https://www.aliexpress.com/item/1005011924447121.html">JUZIPi SD PRO</a></b> (SDC2 board, ESP32-C2)<br>✅ tested · <a href="INSTALL_SDC2_EN.md">install</a></td></tr>
</table>

The first three have an ESP-12F (ESP8266) with 4 MB flash and a 1.54" 240×240 ST7789 screen. **JUZIPi SD PRO with the SDC2 board** (ESP32-C2 / ESP8684, 4 MB) has its own builds with `-sdc2` in the name and its own install guide: [INSTALL_SDC2_EN.md](INSTALL_SDC2_EN.md). **Not supported:** SmallTV Pro, NM-TV-154 and other ESP32-C2 / ESP8684 versions.
<sub>Device photos: [smalltv-mod](https://github.com/giovi321/smalltv-mod) (WTFPL).</sub>

## 📺 Screens

| Screen | What you see |
|---|---|
| 🕐 Clock | time, date, panel IP address, an optional second clock (another city) |
| 🌦️ Weather | temperature, "feels like", humidity and a forecast for 2–3 days |
| ⚡ Power | planned outages of your group today and tomorrow, time to the next change |
| 🔌 Voltage | mains voltage from a Shelly meter, all three phases for a Pro 3EM |

The bottom line of every screen shows the alert state for your city or region.

## 🚨 Alerts

- **Kyiv city**: Kyiv Digital, with the threat type (missiles, ballistic
  missiles, drones and others).
- **Other regions**: NEPTUN. The builds without Shelly also show what is
  flying in the region (for example "DRONES" or "BALLISTIC, MISSILES +
  DRONES"), from the NEPTUN target list, updated about every 90 seconds.
- **Priority alert screen**: during an alert the panel shows a large alert
  page with a timer and "GO TO SHELTER". Switched off, the screens keep
  rotating with a coloured background or a coloured frame.
- The alert colour follows the most dangerous threat: purple for ballistic
  missiles, red for missiles and alerts, yellow for drones only (Kyiv). In
  regions an alert with drones only stays red: the NEPTUN target list can
  miss targets.

> ⚠️ The panel is a reminder, not an official warning system. Always follow
> official alerts.

## 📦 Which firmware

| File | Alerts | Threat type in regions | Power schedule | Shelly |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-<version>.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-<version>-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-<version>-nopower.bin` | ✅ | ✅ | — | — |

For the SDC2 board the same three builds have `-sdc2` in the name, for example `usp-mini-<version>-sdc2-shelly.bin`.

Download from [Releases](https://github.com/iSentinel/ukraine-status-panel-mini/releases) or the [firmware/0.5.0](firmware/0.5.0/) folder.
The panel has little memory, so the threat type in regions and the Shelly
screen do not fit in one build.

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

## ⚙️ Settings

Open `http://usp-mini.local/` or the IP address shown on the clock screen.

| Tab | What is there |
|---|---|
| 📊 Status | the panel state, alerts, weather and memory |
| 📶 Wi-Fi | up to 4 networks (2.4 GHz only), device name, setup hotspot |
| 📍 Place | find your city: it sets the weather, sunrise and sunset, and can also set the time zone, the alert region and the power operator |
| 🖥️ Screens | which screens to show and for how long, time and date format, second clock, forecast days |
| 💡 Brightness | brightness, light sensor, night mode, sunrise and sunset fade |
| 🚨 Alerts | alerts on or off, region, timer, priority screen, alert colour as a frame |
| ⚡ Power | operator and group of the outage schedule; screen layout (two 12-hour bands, list of the next outages, or a grid of 24 hours); Shelly address and model |
| 🛠️ System | language, firmware update, settings backup, page password, screen orientation and colours, reboot |

## 🛟 Rescue mode

If the panel restarts by itself 3 times in a row, it starts the
`USP-mini-Setup` hotspot (the password is on the screen) and the page
`http://192.168.4.1/` for a firmware update. Settings are not changed. After
10 minutes with nobody connected it restarts normally.

## 🌐 Data sources

Kyiv Digital and [NEPTUN](https://neptun.in.ua/) (alerts), Open-Meteo
(weather), [SvitloPulse](https://svitlopulse.andrewboyko.name/api/) (power
schedule). The place search in the web page uses Open-Meteo and GeoNames in
your browser.

## 🔗 More

- 🛠️ [Build and developer notes](docs/BUILD.md)
- 📝 [Release notes](RELEASE_NOTES.md)
- 📜 [Third-party code and licenses](THIRD_PARTY_NOTICES.md)
