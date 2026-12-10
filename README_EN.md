# 🇺🇦 Ukraine Status Panel Mini

[Українська](README_UA.md) · [Русский](README_RU.md) · [Home](README.md)

**Ukraine Status Panel Mini** is firmware for the **GeekMagic SmallTV Ultra**
desk cube (ESP8266, 240×240 screen). It shows air raid alerts, the weather and
the power outage schedule, one screen after another. You set it up in a web
page in Ukrainian, Russian or English.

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
  missiles, red for missiles and alerts, yellow for drones only.

> ⚠️ The panel is a reminder, not an official warning system. Always follow
> official alerts.

## 📦 Which firmware

| File | Alerts | Threat type in regions | Power schedule | Shelly |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-<version>.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-<version>-shelly.bin` | ✅ | — | ✅ | ✅ |
| `usp-mini-<version>-nopower.bin` | ✅ | ✅ | — | — |

Download from [Releases](https://github.com/iSentinel/ukraine-status-panel-mini/releases).
The panel has little memory, so the threat type in regions and the Shelly
screen do not fit in one build.

## 🧰 Install

- **Factory firmware or another firmware on the cube**: follow
  [INSTALL_EN.md](INSTALL_EN.md). It takes two steps: the loader, then the
  panel firmware.
- **USP Mini already installed**: open the panel's web page,
  **System → Manual update (OTA)**, choose the `.bin` file and press
  **Upload & flash**. Settings are kept.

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
| ⚡ Power | operator and group of the outage schedule; Shelly address and model |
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
