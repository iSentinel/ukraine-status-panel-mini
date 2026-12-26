# 🧰 Installing on SmallTV ESP32-C2, NM-TV-154 and SmallTV Pro

[Українська](INSTALL_ESP32_UA.md) · [Русский](INSTALL_ESP32_RU.md) · [Home](README_EN.md)

> ⚠️ **Not tested on these devices. Install at your own risk.**
> The firmware for them builds and passes the image checks on a computer,
> but nobody has run it on a real device yet. The screen, the backlight or
> the button may not work. Take a backup first (below): the factory
> firmware is not published anywhere, so your own backup is the only way
> back. Keep the official alert channels on.
>
> The authors accept no claims if the device stops working or is
> damaged.

GeekMagic SmallTV on ESP8266, SmallTV-Ultra and SDPro have
[their own guide](INSTALL_EN.md), and so does the SDC2 board
(JUZIPi SD PRO): [INSTALL_SDC2_EN.md](INSTALL_SDC2_EN.md).

## 📟 Which device do I have

| Device | How to tell | Chip | Files |
|---|---|---|---|
| **SmallTV ESP32-C2** | a CH340C chip next to the USB‑C socket | ESP32-C2 (ESP8684), 4 MB | `…-c2…` |
| **NM-TV-154** | the board reads "NM-TV-Miner" | ESP32, 4 MB | `…-nmtv…` |
| **SmallTV Pro** | sold as "SmallTV Pro", touch button on top | ESP32, 8 MB | `…-pro…` |

Files of different devices are not interchangeable: firmware for another
model does not start or leaves the screen dark.

## 📦 Which files you need

All files are in the [release](https://github.com/iSentinel/ukraine-status-panel-mini/releases/latest);
the SHA‑256 sums are in `SHA256SUMS`. Replace `<model>` with `c2`, `nmtv`
or `pro`.

| File | What it is |
|---|---|
| `usp-mini-<version>-<model>.bin` | alerts, weather, power outage schedule (no Shelly) |
| `usp-mini-<version>-<model>-shelly.bin` | the same plus the mains voltage screen from a Shelly meter (not for NM-TV-154 from 0.6.1) |
| `usp-mini-<version>-<model>-nopower.bin` | alerts and weather only |
| `usp-mini-<version>-<model>-factory.bin` | the main build as a whole (boot loader, memory layout, firmware) for the first install over a cable |

The plain file (no `factory`) is for updates over Wi‑Fi; the `factory`
file is only for the first install over a cable. Want the Shelly build or
the one without the power schedule? Install `factory` first, then upload
the plain file you want through the panel's web page.

Check a file's sum: on Windows `certutil -hashfile <file> SHA256`, on
macOS and Linux `shasum -a 256 <file>`. It must match the line in
`SHA256SUMS`.

A cable install needs Python and esptool: `pip install esptool`.
The commands are written for esptool 5 or newer. An older esptool
wants `_` in place of `-` in the command names (`read_flash`).

## 💾 Step 0: backup

Connect the device (step 1 says how for your model) and read the whole
memory. C2 and NM-TV-154 (4 MB):

```
python -m esptool --chip esp32c2 --port <port> read-flash 0x0 0x400000 backup.bin   # C2
python -m esptool --chip esp32 --port <port> read-flash 0x0 0x400000 backup.bin     # NM-TV-154
```

SmallTV Pro (8 MB):

```
python -m esptool --chip esp32 --port <port> read-flash 0x0 0x800000 backup.bin
```

Read it twice and compare the files. Keep it private: it holds your Wi‑Fi
password. To put the factory firmware back:
`python -m esptool --chip <chip> --port <port> write-flash 0x0 backup.bin`.

## 1️⃣ Step 1: install

### SmallTV ESP32-C2

Connect the USB‑C cable to the computer: the board has a CH340C, no
buttons needed. Write the `factory` file at address 0:

```
python -m esptool --chip esp32c2 --port <port> --baud 921600 write-flash 0x0 usp-mini-<version>-c2-factory.bin
```

Use the esptool installed with `pip`, not the one that comes with
PlatformIO: smalltv-mod found that the bundled one hangs on this board.

### NM-TV-154

**Not tested:** nobody has run this firmware on a real NM-TV-154. It was
checked only by trial builds and tests on a computer. Make the backup above
first, and tell us how it went.

The same over the USB cable, with `--chip esp32`:

```
python -m esptool --chip esp32 --port <port> --baud 921600 write-flash 0x0 usp-mini-<version>-nmtv-factory.bin
```

### SmallTV Pro

Our memory layout is the same as the factory one, so the firmware can be
installed **over Wi‑Fi from the factory web page**, without wires:

1. Find the device's address (shown in the factory settings).
2. Open `http://<address>/update`.
3. Upload the **plain** file `usp-mini-<version>-pro….bin` (not
   `factory`). The device restarts into our firmware.

A backup cannot be taken over Wi‑Fi. If you want one, take it over the
pads on the board first (step 0), then install.

Over the pads on the board (the case must be opened; you need a **3.3 V**
USB‑UART adapter):

| Pad | What it is | Wire to |
|---|---|---|
| 1 (square) | GND | adapter GND |
| 2 | TX | adapter RX |
| 3 | RX | adapter TX |
| 4 | 3V3 | adapter 3.3 V |
| 5 | GPIO0 | to GND while powering on (download mode) |

```
python -m esptool --chip esp32 --port <port> --baud 921600 write-flash 0x0 usp-mini-<version>-pro-factory.bin
```

## 2️⃣ Step 2: first setup

As on the cube: the device opens the **USP-mini-Setup** network with a QR
code. Join it and enter your Wi‑Fi network (step 3 "First setup" in the
[main guide](INSTALL_EN.md)).

## ✅ What to check and send us

These are the first runs on these devices, so every report helps a lot.
Check that:

* colours are right (red is not blue), the picture is not upside down or
  shifted;
* the backlight is on and follows the brightness slider;
* the device joins Wi‑Fi, also after a restart;
* alerts, weather, rates and the outage schedule arrive;
* it runs a day without restarts.

Open `http://<address>/api/status` and save the page: it holds no
passwords, but it does show the network name and the home address. Send
it with a description of what is wrong in
[issues](https://github.com/iSentinel/ukraine-status-panel-mini/issues).

## 🔄 Updates

After that the firmware updates from the panel's own page (System →
firmware update) with a plain file without `factory`. The panel takes
only files of its own model.

**Panels with the Shelly build (`-nmtv-shelly`).** From 0.6.1 on there is no
NM-TV-154 build with Shelly: its room is kept for new functions. Such a panel no
longer finds updates by itself and does not say why. Move it once by hand:
on its page press **Check for updates** (with **Get test versions** ticked while the board is untested, see below), pick the main build in the
build list and press **Install this build**, or upload
`usp-mini-<version>-nmtv.bin` as a file. The settings stay. The main build
has no voltage screen and no SvitloBot report by Shelly (choose another
SvitloBot way afterwards). Later updates come as usual.

Until a board is tested on real hardware, **Check for updates** offers it
only the release it already got (0.6.0 for these three boards). A new
release reaches it only with **Get test versions** ticked (System →
firmware update): that is for owners who agree to try an untested file
and to tell us how it works. Once the board is tested, its updates come
in the usual way again.

Sources: memory layout, screen pins and install routes come from
[smalltv-mod](https://github.com/giovi321/smalltv-mod/blob/main/docs/src/content/docs/getting-started/flashing.md).
