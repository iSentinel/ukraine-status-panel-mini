# 🧰 Installing over the factory firmware

[Українська](INSTALL_UA.md) · [Русский](INSTALL_RU.md) · [Home](README_EN.md)

How to put Ukraine Status Panel Mini on a GeekMagic SmallTV cube that runs
the factory (or another) firmware. No soldering and no opening the case:
everything is done over Wi‑Fi in a browser, in two steps.

> The firmware replaces the factory one completely. The factory firmware
> can only come back from a backup taken over UART before the install (see
> "Backup" at the end). You do this at your own risk.
>
> The path "factory → loader → panel" is checked against the code, but has
> not yet been tried on a real cube with the factory firmware. Keep a UART
> adapter at hand for the first install.

## 📦 Files to download

All files are on the [Releases](https://github.com/iSentinel/ukraine-status-panel-mini/releases) page. They are also in the
repository folder [firmware/0.4.0](firmware/0.4.0/) (open a file and press **Download raw file**).

| File | What it is |
|---|---|
| `smalltv-mod-loader-v3.17.0.bin` | The loader, step 1. Unchanged file from the [smalltv-mod v3.17.0 release](https://github.com/giovi321/smalltv-mod/releases/tag/v3.17.0) (WTFPL license). |
| `usp-mini-<version>-shelly.bin` | Full firmware: alerts, weather, power outage schedule and the Shelly voltage screen. |
| `usp-mini-<version>.bin` | Without Shelly. During an alert in a region it shows what is flying (drones, missiles and so on). |
| `usp-mini-<version>-nopower.bin` | Alerts and weather, without the power schedule and without Shelly. |
| `usp-mini-<version>-full.bin` | Everything: alert target kinds, power schedule and Shelly. Uses the most memory. |
| `SHA256SUMS` | Checksums of all files. |

Step 2 needs **one** of the three panel firmwares. You can switch to
another one later at any time in the panel's web page; settings are kept.

**Check the files before step 2, this is required.** The loader checks only
the first byte of the file and its size, so it will write a damaged file.
On Windows: `certutil -hashfile <file> SHA256`, on macOS or Linux:
`shasum -a 256 *.bin`. The sum must match the line in `SHA256SUMS`.

## 📟 Which device

| Fits | How to tell |
|---|---|
| GeekMagic **SmallTV‑Ultra** (ESP‑12F / ESP8266, 4 MB) | factory firmware says "Ultra", for example `Ultra-V9.0.50` |
| GeekMagic **SmallTV**, first version (ESP8266) | the same ESP‑12F module, no USB chip, USB‑C for power only |
| SDPro Smart Weather Clock (an Ultra clone) | factory firmware `SDPro_V1.x` (see the note in step 1) |

**Does not fit:** SmallTV Pro, NM‑TV‑154, SmallTV with ESP32‑C2 / ESP8684.
If there is a CH340C chip next to the USB‑C socket, or the device is sold
as "Pro", this firmware is not for it.

## 🔁 Coming from another (not factory) firmware

The path is the same: the loader, then the panel firmware. There is one
limit. The panel prepares its storage by itself only when the place of its
settings holds foreign data without a LittleFS file system (this is the
case after the factory firmware). If the previous firmware left its own
LittleFS file system with files there, the panel does not erase it and
shows `CONFIG OFF`. Then only a UART recovery helps (end of this guide).

## ❓ Why two steps

The factory firmware leaves about 528 KB for an update, and the panel
firmware is about 750 KB. So a small loader (316 KB) goes first, and the
loader then takes the panel firmware.

## 1️⃣ Step 1. The loader through the factory firmware

1. Switch the cube on and wait until it joins your Wi‑Fi (2.4 GHz only).
   Find its address (IP), for example `192.168.1.57`.
2. On a computer in the same network open `http://<cube-address>/update`.
3. Choose `smalltv-mod-loader-v3.17.0.bin` and press **Update** (not
   "Update FileSystem").
4. The cube restarts and **the screen goes dark: this is normal**, the
   loader does not use the screen. After about a minute an open Wi‑Fi
   network **SmallTV-Loader** appears.

`Not Enough Space` means the wrong file was chosen: this step needs the
loader. **SDPro** accepts only files whose name starts with `SDP`: rename
the loader to `SDP_loader.bin`. If the page says "Failed" and the cube works
as before, switch off the GIF animation in the factory firmware and try
again.

## 2️⃣ Step 2. The panel firmware through the loader

1. Connect the computer to the open network **SmallTV-Loader**. It has no
   internet, that is fine; do not let the computer leave it.
2. Open **`http://192.168.4.1/update`** (with `/update`).
3. The page has two forms. In the top one, **Firmware**, choose the checked
   panel firmware file and press **Update Firmware**. Leave the
   **FileSystem** form alone.
4. `Update Success! Rebooting...` means everything is written.
   **Do not unplug the power** until the panel screen appears (up to
   2 minutes).

`Update error: …` means writing failed; switch the cube off and on and
repeat step 2. If the browser drops the upload (`ERR_CONNECTION_RESET`),
try another browser.

## 3️⃣ Step 3. First setup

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
4. Open `http://usp-mini.local/` or the panel address and set it up:
   **Place** (your city: it also sets the time zone, the alert region and
   the power operator), **Alerts**, **Power** (your group; the `-nopower`
   build has no such tab), **System** (language, page password).

The loader is no longer needed: later versions are installed in the panel's
web page, **System** → **Firmware update** (0.4.0: **Manual update (OTA)**).

## 🩺 If something goes wrong

| What you see | What to do |
|---|---|
| The screen is dark after step 1 | That is expected. Look for the `SmallTV-Loader` network. |
| The loader page does not open | Use `http://192.168.4.1/update`, with `/update`. |
| The loader says `Update error: …` | Writing failed. Check the file's sum, switch the cube off and on, repeat step 2. |
| The `SmallTV-Loader` network is gone after a failed upload | Switch the cube off and on, the loader starts again. |
| The screen says `CONFIG OFF / Service required` | The panel could not prepare its storage safely. Only a UART recovery fixes this (below). |
| The panel does not join the home network | The network must be 2.4 GHz and the password right. |
| The panel keeps restarting | After 3 such restarts in a row it starts rescue mode: the `USP-mini-Setup` network with the password on the screen and the page `http://192.168.4.1/` for a firmware update. |
| The cube does not start | Only a UART recovery (below). |

## 💾 Backup and UART recovery (advanced)

You need a **3.3 V** USB‑UART adapter and `esptool` (`pip install esptool`).

1. Remove the two screws at the bottom and take the board out. It has the
   pads `3V3`, `GND`, `TXD0`, `RXD0`, `GPIO0`, `RST`.
2. Connect `3V3` to 3.3 V, `GND` to GND, `TXD0` to the adapter's RX,
   `RXD0` to its TX.
3. Connect `GPIO0` to `GND`, power the cube, release `GPIO0`.
4. Backup of the factory firmware (do this **before** step 1):
   `esptool.py --port COM5 read_flash 0x0 0x400000 stock-backup.bin`
5. Recovery: `esptool.py --port COM5 erase_flash`, then
   `esptool.py --port COM5 write_flash 0x0 <panel firmware file>` and step 3.
   To bring the factory firmware back, write `stock-backup.bin` at `0x0`
   after `erase_flash`.

Replace `COM5` with your adapter's port (on Linux, for example,
`/dev/ttyUSB0`).
