# USP Mini loader

A small separate firmware whose only job is to install another firmware
file over Wi‑Fi. It exists for the first install over the factory firmware
of the GeekMagic SmallTV Ultra: the factory update page has room for about
528 KB, and the panel firmware is about 790 KB. The loader (about 480 KB)
fits, and once it runs, the whole flash is free for the panel firmware.

Release file: `usp-mini-loader-<version>.bin`. It is never offered by the
panel's "Check for updates" button.

## What it does

**On a panel with a known home Wi‑Fi it needs no phone.** Started right after
its own installation, the loader looks for the Wi‑Fi of the factory firmware
(see "The home Wi‑Fi is carried over"), joins it, and downloads and installs
the latest release (step 3). If there is no such Wi‑Fi or something fails, it
opens its page as described here. **To get the page instead**, for example to
install another file, switch the panel off and on while the loader is still
downloading, not after "Done, restarting": after the power was switched on it
always starts with the page.

1. The screen shows the loader's open Wi‑Fi network **USP-mini-Loader**, a
   QR code for joining it with a phone camera, and the address
   `http://192.168.4.1`.
2. A phone that joins **USP-mini-Loader** opens the upload page by itself
   (like the sign-in page of a hotel Wi‑Fi). The page is in Ukrainian,
   Russian and English.

   That sign-in window often cannot choose files: the **Choose file**
   button may do nothing, on Android and on iPhone. Then open
   `http://192.168.4.1` in Chrome or Safari while staying on
   **USP-mini-Loader**. On Android, first choose "Use this network as is"
   in the window's menu (⋮); on iPhone, press "Cancel" and then "Use
   Without Internet". The page says this under the button and has a
   **Copy** button for the address.
3. **From the Internet**: choose the home Wi‑Fi in the list (or type its
   name, for a hidden network), enter its password and press **Download and
   install**. The list holds the 20 strongest networks of 2.4 GHz found when
   the loader started; it is made again after a failed try. When the loader finds the Wi‑Fi of
   the factory firmware, the name is filled in and the password may stay
   empty.
   The loader closes its own network, joins the home Wi‑Fi, reads
   `firmware/latest.json` from GitHub and installs the full ESP8266 build of
   that release (with the Shelly screen), with the checks below. The
   screen shows every step. When the time, the list or the file does not
   arrive, the loader waits 5 seconds and tries again, three times in all.
   An answer that arrives whole but is wrong is not asked for again.
   If it still fails, nothing is installed, the screen shows the reason, and
   **USP-mini-Loader** opens again: join it and press **Download and
   install** once more.

   **The loader's network is open**, so a typed password can be read by
   someone nearby; the page says so. To avoid it, send a file (step 4), or
   use the saved Wi‑Fi with an empty password: then no password is sent.
   After this installation the panel joins the same Wi‑Fi by itself.
4. **With a file from this device**: choose the file and press **Install**. Before anything is installed:
   - the page reads the file, checks its first bytes and computes its
     SHA‑256; if you pasted the SHA‑256 from the release's `SHA256SUMS`,
     the two must match;
   - the loader checks every piece as it arrives (`src/ImageCheck.h`):
     that it is an ESP8266 firmware and not a packed `.bin.gz`, that its
     size fits, and the checksum (CRC) that the file carries inside;
   - at the end the loader compares its own SHA‑256 of what arrived with
     the one from the page;
   - after the file is marked for installation, the loader reads the copy
     back from the flash and compares its SHA‑256 once more.
   Only when everything matches is the panel restarted, and the new
   firmware installed. Otherwise nothing changes and the loader keeps running, so you
   can simply try again.

The loader's own network and the home Wi‑Fi are never open together: the
page has no password, so only someone next to the panel should reach it, and
the ESP8266 has one radio, so a second network would move the loader's own
network to another channel and drop the phone.

Limits of the download: 30 s to join the Wi‑Fi, 20 s to get the time (the
certificate check needs it), 15 s without data, 5 minutes for the file, 30 s and
2 KB for the list, 34 KB of free memory. These hold for each of the three
tries, so a very slow connection can take about 20 minutes to give up. Known limit: the headers of an
answer are read by the library, which only stops after 15 s without data,
so a server that sends them very slowly could hold the loader longer. The file must have exactly the
name of the full build of that version. GitHub's certificate is checked with the list of the panel
(`src/MiniTrust.h`).

The new file is written to the last 1020 KB before the panel's storage
area (`kRoom` in `LoaderConfig.h`), away from the loader itself. If the chip
restarts while the boot loader copies it into place, the copy is repeated
from an intact source. A power cut during that copy (about 30 seconds after
the restart) is not covered: the copy order is kept in memory that needs
power, and a half-copied firmware can only be repaired over UART. So keep
the panel powered until the new firmware shows its screen.

The screen texts are in English, with the small built-in font, to keep the
loader small.

## The home Wi‑Fi is carried over

At its start the loader looks for the Wi‑Fi that the panel used before: first
in the settings file of the factory firmware (`/config.json`, seen with
V9.0.40 and V9.0.50), then in the chip's own memory. It only reads there. If
reading ever crashes the loader, it starts again without looking for the file.

After installing a release from the Internet, right before the restart, the
loader saves the network that worked for the download in the chip's own
memory. **Not after a file from the phone:** the loader cannot know that such
a file is USP Mini, and anyone near the panel can send one. The panel then
asks for the Wi‑Fi. USP Mini takes it from there at its
very first start and then removes it from the chip (`src/ChipWifi.h`). A
panel that already has settings keeps its own networks. When the Wi‑Fi cannot
be joined, the panel opens **USP-mini-Setup** as usual.

The loader sends only the saved network name to the page. A password
typed into the form travels over the loader's open setup network.

Automatic handover requires a release that can import the network on first
start. Check the loader together with the image selected by the public
release list. See the [Wi-Fi and installation review](../../docs/WIFI_LOADER_REVIEW_20261228.md)
for the compatibility checks and interrupted download tests.

The loader writes nothing else: the settings of the panel firmware and its
storage stay as they are. It accepts any
whole ESP8266 firmware file, the factory one included.

## Files

| File | What it does |
|---|---|
| `LoaderMain.cpp` | start-up, own Wi‑Fi, name lookups for the captive page, web addresses |
| `LoaderInstall.cpp/.h` | checks a file piece by piece and installs it; used by both ways |
| `LoaderUpload.cpp/.h` | receives the file from the phone |
| `LoaderOnline.cpp/.h` | downloads the latest release |
| `LoaderFetch.h` | asks GitHub for the list and the file and names what went wrong, tried on a computer: `tests/test_loader_fetch.cpp` |
| `LoaderRetry.h` | which failures are tried again, tried on a computer: `tests/test_loader_retry.cpp` |
| `LoaderFactory.h` | takes the Wi‑Fi from the settings of the factory firmware, tried on a computer: `tests/test_loader_factory.cpp` |
| `FactoryFile.c/.h` | reads one file of the factory firmware's storage |
| `LoaderBody.h` | reads an answer within its limits, tried on a computer: `tests/test_loader_body.cpp` |
| `LoaderNetworks.h` | picks the networks for the list, tried on a computer: `tests/test_loader_networks.cpp` |
| `LoaderRelease.h` | picks the file from the list of the release, tried on a computer: `tests/test_loader_release.cpp` |
| `LoaderScreen.cpp/.h` | the screens: start (QR code), progress, refused, done |
| `LoaderConfig.h` | network name, address, room for the new file |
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
images and stops if it grows above 496 KB (the factory update page has
room for 540672 bytes). After a change of `loader.html` run `python tools/gzip_webui.py`.
After a change of the network name, remake the QR code in
`src/MiniSetup.h` with `python tools/make_wifi_qr.py <name> --check`.

## Addresses

| Address | What it answers |
|---|---|
| `GET /`, `GET /update` | the upload page |
| `GET /info` | `{"version": "...", "room": 1044480, "saved": "...", "fault": "...", "networks": ["..."]}`: largest file in bytes, saved Wi‑Fi name, reason code of the last failure, names of the networks around, the strongest first |
| `POST /online` | form fields `name` and `password` of the home Wi‑Fi; reply `ok` or `wifi-form`, then the loader's network closes |
| `POST /update?sha256=<hex>` | the file, as the form field `firmware`; reply `ok` or a reason code |
| any other | a redirect to the page |
