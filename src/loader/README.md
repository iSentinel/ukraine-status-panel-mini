# USP Mini loader

A small separate firmware whose only job is to install another firmware
file over Wi‑Fi. It exists for the first install over the factory firmware
of the GeekMagic SmallTV Ultra: the factory update page has room for about
528 KB, and the panel firmware is about 790 KB. The loader (about 350 KB)
fits, and once it runs, the whole flash is free for the panel firmware.

Release file: `usp-mini-loader-<version>.bin`. It is never offered by the
panel's "Check for updates" button.

## What it does

1. The screen shows the loader's open Wi‑Fi network **USP-mini-Loader**, a
   QR code for joining it with a phone camera, and the address
   `http://192.168.4.1`.
2. If a home Wi‑Fi is saved in the chip (the factory firmware usually saves
   it there), the loader also joins it for up to 20 seconds. When it works,
   the screen shows the address in the home network too, and the file can
   be sent from any computer at home.
3. A phone that joins **USP-mini-Loader** opens the upload page by itself
   (like the sign-in page of a hotel Wi‑Fi). The page is in Ukrainian,
   Russian and English.
4. Choose the file and press **Install**. Before anything is installed:
   - the page reads the file, checks its first bytes and computes its
     SHA‑256; if you pasted the SHA‑256 from the release's `SHA256SUMS`,
     the two must match;
   - the loader checks every piece as it arrives (`src/ImageCheck.h`):
     that it is an ESP8266 firmware and not a packed `.bin.gz`, that its
     size fits, and the checksum (CRC) that the file carries inside;
   - at the end the loader compares its own SHA‑256 of what arrived with
     the one from the page.
   Only when everything matches is the new firmware installed and the panel
   restarted. Otherwise nothing changes and the loader keeps running, so you
   can simply try again.

The loader writes nothing else: the Wi‑Fi saved in the chip, the settings
of the panel firmware and its storage stay as they are. It accepts any
whole ESP8266 firmware file, the factory one included.

## Files

| File | What it does |
|---|---|
| `LoaderMain.cpp` | start-up, Wi‑Fi, name lookups for the captive page, web addresses |
| `LoaderUpload.cpp/.h` | receives the file, checks it, installs it |
| `LoaderScreen.cpp/.h` | the screens: start (QR code), progress, refused, done |
| `LoaderConfig.h` | network name, address, home Wi‑Fi wait |
| `loader.html` | the upload page (source of `loader_page.h`) |
| `../ImageCheck.h` | the file check, also tried on a computer: `tests/test_image_check.cpp` |
| `../web/sha256.js` | SHA‑256 in the browser, shared with the panel's own page |

The screen code is the panel's own (`src/Gfx.cpp`), so the panel starts the
same way in both firmwares.

## Build

```
pio run -e usp_mini_loader
```

`python tools/build_release_set.py` builds it together with the panel
images. After a change of `loader.html` run `python tools/gzip_webui.py`.
After a change of the network name, remake the QR code in
`src/MiniSetup.h` with `python tools/make_wifi_qr.py <name> --check`.

## Addresses

| Address | What it answers |
|---|---|
| `GET /`, `GET /update` | the upload page |
| `GET /info` | `{"version": "...", "room": <largest file in bytes>}` |
| `POST /update?sha256=<hex>` | the file, as the form field `firmware`; reply `ok` or a reason code |
| any other | a redirect to the page |
