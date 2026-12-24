# 🧰 Installing on the JUZIPi SD PRO clock with the SDC2 board (ESP32-C2)

[Українська](INSTALL_SDC2_UA.md) · [Русский](INSTALL_SDC2_RU.md) · [Home](README_EN.md)

> ✅ **Tested on one SDC2 clock**: an hour with alerts, weather and the
> power schedule, no failures. This is the first version for this board,
> so tell us if something is wrong (list below).

> ⚠️ **No way back without a backup.** The CAW Clock installer changes the
> clock's flash layout. The factory firmware is not published anywhere, so
> it can only come back from your own copy, read over the board's pads
> **before** step 1 (see "Backup" at the end).

## 📟 Is this my clock

* On the clock's factory web page the firmware version starts with
  **SDC2**, and the update page only takes files whose name starts with
  `SDC2`.
* The chip inside is an **ESP8684** (an ESP32-C2); the USB-C port is for
  power only.

If the version starts with `SDP`, or you have a GeekMagic SmallTV, that is
another board: use the [normal guide](INSTALL_EN.md). Never install the
ESP8266 files on an SDC2 board, or the other way round.

## 📦 Files you need

| File | From | What it is |
|---|---|---|
| `SDC2-CAW-Clock-Installer-1.2.0.bin` | [CAW Clock 1.2.0](https://github.com/caw7777/caw-clock/releases/tag/v1.2.0) | CAW Clock installer, step 1. 626000 bytes, SHA-256 `b9a9a0fcdea8c0125fe85b4403efbff2f5f3ee642e2da8432c3df85ce4a8051d`. Do not rename it. |
| `usp-mini-<version>-sdc2-shelly.bin` | [our release](https://github.com/iSentinel/ukraine-status-panel-mini/releases/latest) | Up to 0.6.0: everything, with the Shelly voltage screen. Not made from 0.6.1 on. |
| `usp-mini-<version>-sdc2.bin` | [our release](https://github.com/iSentinel/ukraine-status-panel-mini/releases/latest) | The same without Shelly. |
| `usp-mini-<version>-sdc2-nopower.bin` | [our release](https://github.com/iSentinel/ukraine-status-panel-mini/releases/latest) | Alerts and weather, no power schedule. |

The SDC2 files are in the [release](https://github.com/iSentinel/ukraine-status-panel-mini/releases/latest)
and in the [firmware/0.6.0](firmware/0.6.0/) folder, with the sums in
`SHA256SUMS`. SDC2 needs the file without `factory` in its name.

Check a firmware file on your computer:

```
python tools/verify_sdc2_image.py usp-mini-<version>-sdc2.bin
```

## 1️⃣ Step 1: CAW Clock instead of the factory firmware

The clock must be on your home Wi-Fi with internet access, as after the
factory setup.

1. Download `SDC2-CAW-Clock-Installer-1.2.0.bin` and compare its SHA-256
   with the table above (Windows: `certutil -hashfile <file> SHA256`,
   macOS and Linux: `shasum -a 256 <file>`).
2. Open the clock's factory web page, **Firmware Update (OTA)**, pick the
   file and upload it.
3. The clock restarts into the installer: the crow, **CAW CLOCK**, then
   **JOINING WI-FI**, **DOWNLOADING**, **CHECKING**, **INSTALLING**,
   **DONE**. It takes a few minutes. Do not unplug it while it shows
   **INSTALLING**.
4. CAW Clock starts and shows the address of its web page.

If the factory page says "Failed" after about a minute, switch the clock
to a screen without GIF animation and upload the installer again. Details
are in the [CAW Clock guide](https://github.com/caw7777/caw-clock/blob/v1.2.0/INSTALL.md#d-from-the-factory-firmware-sdc2).

## 2️⃣ Step 2: our firmware through CAW Clock

1. Open the CAW Clock web page, **System** tab, **Install a file**.
2. Pick **one** `usp-mini-<version>-sdc2…bin` file and upload it.
3. The clock restarts into our firmware. Whatever CAW Clock kept in its
   storage (pictures, settings) is erased: that is expected.
4. From here it is the same as on the cube: the clock opens the
   **USP-mini-Setup** network with a QR code; join it and enter your Wi-Fi
   (see step 3, "First setup", of the [normal guide](INSTALL_EN.md)).

## ✅ What to check after the first start

Please tell us if any of these is wrong:

* colours are right (red is not blue) and the picture is not upside down;
* the backlight is on and follows the brightness slider (if it works the
  other way round, tick "Backlight is active-low" on the panel's page);
* the bottom rows of the screen are fully visible (CAW Clock's notes say
  3 bottom rows of pixels may hide on this board);
* the clock joins Wi-Fi, also after a restart, and alerts and weather
  arrive;
* "Status" on the panel's page shows no `tls` errors (if requests are
  skipped for lack of memory, send us the `tls` values from there).

## 🔄 Updates

From then on the firmware is updated from the panel's own page, as on the
cube. An SDC2 panel only sees and offers SDC2 files, and an ESP8266 cube
only its own.

**Panels with the Shelly build (`-sdc2-shelly`).** From 0.6.1 on there is no SDC2
build with Shelly: the program slot has no room left. Such a panel no
longer finds updates by itself and does not say why. Move it once by hand:
on its page press **Check for updates**, pick the main build in the
build list and press **Install this build**, or upload
`usp-mini-<version>-sdc2.bin` as a file. The settings stay. The main build
has no voltage screen and no SvitloBot report by Shelly (choose another
SvitloBot way afterwards). Later updates come as usual.

If a new firmware crashes right after start, the panel enters rescue mode
after 3 crashes in a row, with its hotspot and update page (as on the
cube). The panel tells the boot loader that the firmware works only after
30 seconds of normal running.

## 💾 Backup and recovery

The USB-C port of this clock is for power only, so you need a **3.3 V**
USB-serial adapter (not 5 V):

| Adapter | SDC2 board (pads on the back) |
|---|---|
| TX | `RXD0` |
| RX | `TXD0` |
| GND | `G` or any ground |
| — | hold `IO9` to ground while powering on (download mode) |

The commands are written for esptool 5 or newer. An older esptool
wants `_` in place of `-` in the command names (`read_flash`).

Read the whole flash (4 MB) before step 1:

```
python -m esptool --chip esp32c2 --port <port> read-flash 0x0 0x400000 sdc2-backup.bin
```

Read it twice and compare the two files. Keep the copy private: it holds
your Wi-Fi password. To write it back:

```
python -m esptool --chip esp32c2 --port <port> write-flash 0x0 sdc2-backup.bin
```

Then release `IO9` and power-cycle the clock.

Sources: the flash layout, the screen pins and the route through CAW Clock
come from
[smalltv-mod v3.17.0](https://github.com/giovi321/smalltv-mod/blob/v3.17.0/docs/src/content/docs/getting-started/flashing.md)
and [CAW Clock 1.2.0](https://github.com/caw7777/caw-clock/blob/v1.2.0/INSTALL.md).
