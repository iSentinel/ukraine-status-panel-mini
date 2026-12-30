# 🧰 Installing over the factory firmware

[Українська](INSTALL_UA.md) · [Русский](INSTALL_RU.md) · [Home](README_EN.md)

How to put Ukraine Status Panel Mini on a GeekMagic SmallTV cube that runs
the factory (or another) firmware. No soldering and no opening the case:
everything is done over Wi‑Fi in a browser, in two steps.

> The firmware replaces the factory one completely. The factory firmware
> can only come back from a backup taken over UART before the install (see
> "Backup" at the end). You do this at your own risk.
>
> Our loader `usp-mini-loader` has been tried on a real cube. For the first
> install it is still good to have a UART adapter at hand.

## 📦 Files to download

All files are on the [Releases](https://github.com/iSentinel/ukraine-status-panel-mini/releases) page. They are also in the
repository folder [firmware/0.6.2](firmware/0.6.2/) (open a file and press **Download raw file**).

| File | What it is |
|---|---|
| `usp-mini-loader-<version>.bin` | The loader, step 1. Shows its network and a QR code on the screen and checks the file before installing it. |
| `smalltv-mod-loader-v3.17.0.bin` | Spare loader (see the end of step 2). Unchanged file from the [smalltv-mod v3.17.0 release](https://github.com/giovi321/smalltv-mod/releases/tag/v3.17.0) (WTFPL license). |
| `usp-mini-<version>-shelly.bin` | Full firmware: alerts with target kinds, weather, power outage schedule and the Shelly voltage screen. |
| `usp-mini-<version>.bin` | Without Shelly. During an alert in a region it shows what is flying (drones, missiles and so on). |
| `usp-mini-<version>-nopower.bin` | Alerts and weather, without the power schedule and without Shelly. |
| `SHA256SUMS` | Checksums of all files. |

Step 2 needs **one** of the three panel firmwares. You can switch to
another one later at any time in the panel's web page; settings are kept.

**Check the files before step 2.** Our loader itself checks the size and
the inner checksum of the file, and also its SHA‑256 if you paste the one
from `SHA256SUMS`. The spare loader checks only the first byte of the file
and its size, so with it checking the sum is required.
On Windows: `certutil -hashfile <file> SHA256`, on macOS or Linux:
`shasum -a 256 *.bin`. The sum must match the line in `SHA256SUMS`.

## 📟 Which device

| Fits | How to tell |
|---|---|
| GeekMagic **SmallTV‑Ultra** (ESP‑12F / ESP8266, 4 MB) | factory firmware says "Ultra", for example `Ultra-V9.0.50` |
| GeekMagic **SmallTV**, first version (ESP8266) | the same ESP‑12F module, no USB chip, USB‑C for power only |
| SDPro Smart Weather Clock (JUZIPi SD PRO on ESP8266, an Ultra clone) | factory firmware `SDPro_V1.x` or `SDP_V1.x` (see the note in step 1). An SD PRO with the **SDC2** board (ESP32‑C2) needs [another guide](INSTALL_SDC2_EN.md) |

**Does not fit:** SmallTV Pro, NM‑TV‑154, SmallTV with ESP32‑C2 / ESP8684.
If there is a CH340C chip next to the USB‑C socket, or the device is a
GeekMagic SmallTV Pro, this firmware is not for it.

The name JUZIPi SD PRO alone does not tell which board is inside. If you no
longer see the factory version, find out the chip before you choose a loader:
ESP8266 (this guide) or ESP32‑C2 / ESP8684 (SDC2).

> ⚠️ **We test on SmallTV‑Ultra only.** On an SDPro, version 0.6.2 works
> for one user, who installed it over Home Assistant Mini-Display. Nobody
> has tested the first SmallTV yet. You install on both at your own risk: the
> authors accept no claims if the device stops working or is damaged.

## 🔁 Coming from another (not factory) firmware

The path is the same: the loader, then the panel firmware. There is one
limit. The panel prepares its storage by itself only when the place of its
settings holds foreign data without a LittleFS file system (this is the
case after the factory firmware). If the previous firmware left its own
LittleFS file system with files there, the panel does not erase it and
shows `CONFIG OFF`. Then only a UART recovery helps (end of this guide).

**SDPro with [Home Assistant Mini-Display](https://github.com/piotrkochan/homeassistant-minidisplay)**
(the screen says "WAITING FOR DASHBOARD"). Version 0.3.0 keeps its files in
another place, so they do not get in the way. This holds if the cube had only
the factory firmware before it. A reset in Mini-Display does not clear what an
older firmware left.

1. Open `http://<cube-address>/update`, choose the loader under **Upload
   manually** and press **Upload firmware**. The file need not be renamed.
2. Go on with step 2 below. Until the panel firmware is installed, the
   loader can also put the Mini-Display file back; the panel itself accepts
   only its own files.
3. The user's screen had the right colours at once. If red and blue are
   swapped on yours, choose **System** → **Colour order** → **BGR** and save.

## ❓ Why two steps

The factory firmware leaves about 528 KB for an update, and the panel
firmware is about 800 KB. So a small loader (up to 496 KB) goes first, and
the loader then takes the panel firmware.

## 1️⃣ Step 1. The loader through the factory firmware

1. Switch the cube on and wait until it joins your Wi‑Fi (2.4 GHz only).
   Find its address (IP), for example `192.168.1.57`.
2. On a computer in the same network open `http://<cube-address>/update`.
3. Choose `usp-mini-loader-<version>.bin` and press **Update** (not
   "Update FileSystem").
4. The cube restarts and shows the open Wi‑Fi network **USP-mini-Loader**
   on the screen, with a QR code for joining it and the address
   `http://192.168.4.1`.

`Not Enough Space` means the wrong file was chosen: this step needs the
loader. **SDPro** accepts only files whose name starts with `SDP`: rename
the loader, for example to `SDP_usp-mini-loader.bin`. If the page says
"Failed" and the cube works as before, switch off the GIF animation in the
factory firmware and try again.

## 2️⃣ Step 2. The panel firmware through the loader

**By itself, if the cube was on your Wi‑Fi** (Ultra, loader 0.6.2 or
newer). Right after step 1 the loader finds the network of the factory
firmware, downloads the latest release and installs it; no phone is needed. Do
not unplug the power until the panel screen appears. If there is no network or
something fails, **USP-mini-Loader** opens and you go on as described below.
Do you want another file? While the download runs (not after "Done,
restarting"), switch the cube off and on: the loader then opens its page and
downloads nothing by itself.

**Without a file on the phone** (loader 0.6.2 or newer). Do steps 2 and 3
below, choose the home Wi-Fi (2.4 GHz) in the list on the page or type its
name, enter the password and press **Download and install**. The panel takes the latest release from GitHub
itself (the full build, with the Shelly screen), checks it and installs
it; the screen shows every step. If something fails, the screen shows the
reason and the **USP-mini-Loader** network opens again.

> ⚠️ The loader's network is open: someone nearby could read the Wi-Fi
> password you type. If that matters, install a file (below). If the panel
> already knows your network, its name is filled in: leave the password empty.
> Loader 0.6.2 or newer finds the network saved by the factory firmware of
> the Ultra.

**With a file:**

1. Download the checked panel firmware file to the phone or computer
   **beforehand**: the loader's network has no internet.
2. Join the open network **USP-mini-Loader**: with a phone through the QR
   code on the screen, or by hand. Do not let the device leave it.
3. The loader page opens by itself. If it does not, open
   `http://192.168.4.1`.
4. If the file button does nothing, the page is open in the network
   sign-in window, not in a browser. Open `http://192.168.4.1` in Chrome or
   Safari while staying on **USP-mini-Loader** (the page has a **Copy**
   button for the address):
   - Android: in that window open the menu (⋮) and choose "Use this network
     as is";
   - iPhone: press "Cancel" and choose "Use Without Internet".
5. Choose the file, paste its SHA‑256 from `SHA256SUMS` if you like, and
   press **Install**.
6. "Installed" means the file was checked and written. **Do not unplug the
   power** until the panel screen appears (up to 2 minutes).

If the page reports an error, nothing was installed: the loader keeps
running, so you can simply try again.

### Spare loader: smalltv-mod

If our loader does not work for you, install
`smalltv-mod-loader-v3.17.0.bin` in step 1 instead. After it **the screen
goes dark: this is normal**, and after about a minute an open network
**SmallTV-Loader** appears. Connect the computer to it and open
**`http://192.168.4.1/update`** (with `/update`). In the top form,
**Firmware**, choose the checked panel firmware file and press **Update
Firmware**; leave the **FileSystem** form alone.
`Update Success! Rebooting...` means everything is written. `Update error: …`
means writing failed: switch the cube off and on and try again. If the
browser drops the upload (`ERR_CONNECTION_RESET`), try another browser.

## 3️⃣ Step 3. First setup

If loader 0.6.2 or newer downloaded the release over your Wi‑Fi, the
panel (also 0.6.2 or newer) joins that network by itself: skip points 1 to
3. After an installation with a file from the phone you enter the network. If
the panel cannot join, it opens **USP-mini-Setup**.

1. On the first start the panel prepares the storage left by the previous
   firmware, opens the open network **USP-mini-Setup** and shows a QR code
   for it on the screen.
2. Join `USP-mini-Setup` and open `http://192.168.4.1` if the page does not
   open by itself.
3. The page starts in Ukrainian; you can switch the language under
   **Система**. On the **Wi-Fi** tab press **Шукати мережі** (Scan
   networks), pick your network, enter the password and press
   **Зберегти й підключитися** (Save & connect). The panel restarts and
   shows its address.
4. Open `http://usp-ultra-xxxxxx.local/` (`xxxxxx` is the end of the Wi-Fi MAC; the clock screen shows the full name) or the panel address and set it up:
   **Place** (your city: it also sets the time zone, the alert region and
   the power operator), **Alerts**, **Power** (your group; the `-nopower`
   build has no such tab), **System** (language, page password).

The loader is no longer needed: later versions are installed in the panel's
web page, **System** → **Firmware update** (0.4.0: **Manual update (OTA)**).

## 🩺 If something goes wrong

| What you see | What to do |
|---|---|
| The file button does nothing | Open `http://192.168.4.1` in Chrome or Safari while staying on `USP-mini-Loader` (step 2, point 4). |
| The loader page does not open by itself | Open `http://192.168.4.1` by hand. |
| The loader reports an error | Nothing was installed. Check the file's sum against `SHA256SUMS` and try again. |
| The screen is dark after the spare loader | That is expected. Look for the `SmallTV-Loader` network, address `http://192.168.4.1/update`. |
| The loader's network is gone | Switch the cube off and on, the loader starts again. |
| The screen says `CONFIG OFF / Service required` | The panel could not prepare its storage safely. Only a UART recovery fixes this (below). |
| The panel does not join the home network | The network must be 2.4 GHz and the password right. |
| The panel keeps restarting | After 3 such restarts in a row it starts rescue mode: the `USP-mini-Setup` network with the password on the screen and the page `http://192.168.4.1/` for a firmware update. |
| The cube does not start | Only a UART recovery (below). |

## 💾 Backup and UART recovery (advanced)

You need a **3.3 V** USB‑UART adapter and `esptool` (`pip install esptool`).
The commands are written for esptool 5 or newer. An older esptool
wants `_` in place of `-` in the command names (`read_flash`).

1. Remove the two screws at the bottom and take the board out. It has the
   pads `3V3`, `GND`, `TXD0`, `RXD0`, `GPIO0`, `RST`.
2. Connect `3V3` to 3.3 V, `GND` to GND, `TXD0` to the adapter's RX,
   `RXD0` to its TX.
3. Connect `GPIO0` to `GND`, power the cube, release `GPIO0`.
4. Backup. Do it now, before you erase or write anything. To keep the
   factory firmware, take the backup before the first install of this
   guide. Read the memory twice:
   `python -m esptool --port COM5 read-flash 0x0 0x400000 stock-backup.bin`
   `python -m esptool --port COM5 read-flash 0x0 0x400000 stock-backup-2.bin`
   Compare the two files (their SHA-256 sums must be the same); when they
   differ, read again. Keep the backup private: it holds your Wi‑Fi
   password.
5. Recovery, only with a checked backup:
   `python -m esptool --port COM5 erase-flash`, then
   `python -m esptool --port COM5 write-flash 0x0 <panel firmware file>`.
   When esptool cannot connect for a command, repeat step 3 and run it
   again. To bring the factory firmware back, write `stock-backup.bin` at
   `0x0` after `erase-flash`.
6. Switch the power off, make sure `GPIO0` is not connected to `GND`, and
   switch the power on: the cube starts normally.

Replace `COM5` with your adapter's port (on Linux, for example,
`/dev/ttyUSB0`).
