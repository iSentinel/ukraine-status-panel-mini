# USP Mini installer for SDC2 clocks (test build)

A small separate program for the JUZIPi SD PRO clock with the SDC2 board
(ESP32-C2) that still runs its **factory firmware**. The factory update page
installs it, and it then puts USP Mini on the clock by itself. With it the
middle step of the [SDC2 guide](../INSTALL_SDC2_EN.md), installing CAW Clock
first, is not needed.

> ⚠️ **Test build. Not tried on a real clock yet.** It builds and its flash
> layout change is checked on a computer, but nobody has run it on an SDC2
> clock. Only a tester who has a full copy of the clock's flash and a 3.3 V
> USB-serial adapter should try it (see "Backup and recovery" in the
> [SDC2 guide](../INSTALL_SDC2_EN.md)). It is not part of any release.
> Everybody else: use the guide with CAW Clock, which is tested.

## What it does on the clock

The screen shows **USP MINI <version>** and the current step:

1. **JOINING WI-FI**: it joins the home Wi-Fi the factory firmware saved.
   If there is none, or it cannot join, it opens its own network
   **USP-Install-XXXXXX**. The key is on the screen; the page
   `http://192.168.4.1` asks for the name and password of the home Wi-Fi.
2. **DOWNLOADING**: it downloads `usp-mini-<version>-sdc2.bin` (USP Mini
   without the Shelly screen) of the one release it was built for, over
   HTTPS, from the `firmware/<version>/` folder of this repository on
   GitHub. That is the same place the panel's own update uses.
3. **CHECKING**: it reads the file back from the flash and compares its
   SHA-256 with the one built into the installer.
4. **INSTALLING**: only now it changes the flash layout to the one USP Mini
   uses (two 1.5 MB program slots and 960 KB for settings) and selects the
   downloaded firmware. **Do not unplug the clock at this step.**
5. **DONE, STARTING USP MINI**: the clock restarts into USP Mini, which
   opens the **USP-mini-Setup** network with a QR code. From here follow
   step 3, "First setup", of the [normal guide](../INSTALL_EN.md).

What to know:

* **Back up the clock before installing.** Step 2 already overwrites part
  of the factory file storage at `0x190000`. Returning to the factory
  program or restoring the partition table cannot recover those files.
  A failed download or a wrong checksum shows the reason in red and the
  installer tries again in 30 seconds. After 3 failed runs in a row on the
  factory layout it tries to start the factory program.
* The installer checks the clock before it writes anything: 4 MB of flash,
  not encrypted, and exactly one of the two layouts it knows (the factory one
  or the one of USP Mini). Otherwise the screen says **UNEXPECTED FLASH**,
  nothing is installed, and after 30 seconds the clock starts the firmware it
  had before. If that firmware cannot be found, the message stays.
* The settings memory (NVS) holds the Wi-Fi of the factory firmware. The
  installer never erases it to repair it: when it cannot be used, the screen
  says **UNEXPECTED FLASH, SETTINGS MEMORY** and the clock goes back in the
  same way.
* If the installer itself crashes 3 times in a row, it starts the factory
  firmware again as well.
* The new flash layout is read back after writing. If it is wrong, it is
  written again, up to 3 times; if that does not help, the factory layout
  is put back. Only if that fails too, the screen shows **DO NOT UNPLUG**
  and the installer keeps trying: without a layout the clock cannot start.
* After step 4 there is **no way back** to the factory firmware without
  your own copy of the flash: the factory firmware is not published.
* USP Mini takes the Wi-Fi that the installer used from the chip at its
  first start and then removes it there (`src/ChipWifi.h`). Not checked on a
  board yet.
* The installer always installs the build without Shelly. The other two
  builds (with the Shelly screen, or without the power schedule) can be
  installed afterwards from the panel's page, "Firmware update".
* If the factory page says "Failed" after about a minute, switch the clock
  to a screen without GIF animation and upload the file again.

See the [comparison with CAW Clock](../docs/WIFI_LOADER_REVIEW_20261228.md)
for factory Wi-Fi import, boot selection and recovery checks.

## Build

The installer is tied to one firmware file: the version and the SHA-256 of
`usp-mini-<version>-sdc2.bin` are built into it. The script takes them from
the release folder, builds and checks the result:

```
pip install platformio loguru
python3 tools/build_sdc2_installer.py            # newest release in firmware/
python3 tools/build_sdc2_installer.py --version 0.5.4
python3 tools/build_sdc2_installer.py --help
```

Result: `dist/SDC2-USP-Mini-Installer-<version>.bin`. Keep the name: the
factory page only takes files whose name starts with `SDC2`, of at most
768 KB (the script fails when the file is larger).

The first build downloads ESP-IDF 5.5 through the pioarduino platform and
takes several minutes. Every pull request builds the installer too (job
"sdc2-installer" of the "CI" workflow) and keeps the file with the run, as
"sdc2-installer-test-build".

## Test on a clock (for the tester)

1. Read the whole flash twice with the serial adapter and compare the two
   copies (commands are in the [SDC2 guide](../INSTALL_SDC2_EN.md)).
2. Check the SHA-256 of the installer file against the one printed by the
   build.
3. Upload the file on the factory page, **Firmware Update (OTA)**.
4. Please write down and send us: every text the screen showed and about
   how long each step took, whether USP Mini started, and the "Status" page
   of USP Mini after the first setup. If something failed: the red text on
   the screen and what the clock did next.

### What must pass before users get it

Until all of this is done on a real clock, the guides keep CAW Clock as
the first step. Put your own copy of the flash back before each try, so
that every try starts from the factory firmware.

| # | Try | Passed when |
|---|---|---|
| 1 | The normal way: the clock is on the home Wi-Fi | USP Mini starts and joins the same Wi-Fi by itself, also after a restart; alerts and weather arrive |
| 2 | An update of USP Mini from its own page after try 1 | the new version starts, the settings are kept |
| 3 | The home Wi-Fi is switched off right after the upload | **USP-Install-XXXXXX** opens, the phone stays connected to it, and after the Wi-Fi is back and entered the installation finishes |
| 4 | Try 3 with a Wi-Fi name in Ukrainian and a long password | the same |
| 5 | The router has no internet | the reason in red; after 3 failed runs the factory firmware starts again |
| 6 | Power off during **DOWNLOADING** | the clock starts the installer again and it finishes |

Do not try to unplug the clock during **INSTALLING**: it can leave the
clock without a flash layout, and then only the serial adapter helps.

## Files

| File | What it is |
|---|---|
| `src/installer.cpp` | The installer itself. |
| `src/relay_table.h` | Builds the new flash layout from the factory one. Checked on a computer by `tests/test_sdc2_installer_table.cpp`. |
| `src/start_check.h` | Decides at the start whether the clock is suitable, before anything is written. Checked on a computer by `tests/test_sdc2_installer_start.cpp`. |
| `src/download_start.h` | Judges the start of the download before the first erase. Checked on a computer by `tests/test_sdc2_installer_download.cpp`. |
| `src/wifi_form.h` | Reads the Wi-Fi form of the setup page and refuses what does not fit. Checked on a computer by `tests/test_sdc2_installer_form.cpp`. |
| `src/last_step.h`, `src/boot_choice.h` | The last step: chooses the program that starts next and changes the layout. Checked on a computer, with every write failing in turn, by `tests/test_sdc2_installer_last_step.cpp`. |
| `src/table_write.h` | Writes the new layout, checks it and puts the old one back if needed. Checked on a computer by `tests/test_sdc2_installer_table_write.cpp`. |
| `src/port/` | The few screen and timing calls the installer uses. |
| `partitions-factory.csv` | The factory flash layout the installer is built for. |
| `certs/github_roots.pem` | The certificate roots trusted for the download. |
| `sdkconfig.defaults`, `platformio.ini`, `CMakeLists.txt`, `boards/` | Build settings (ESP-IDF, small size, no serial output). |

## Where the code comes from

The installer is the one of [CAW Clock](https://github.com/caw7777/caw-clock)
v1.2.0 (`caw-c2/installer`), which is tested on SDC2 clocks, with these
changes: it downloads USP Mini instead of CAW Clock, the names, texts and
colours, and the crow picture is left out; a wrong write of the flash layout
is repaired; it stops searching for the home Wi-Fi while the setup network is
open, and that page takes the longest Wi-Fi names and passwords; the flash is
checked before anything is written, the settings memory is never erased,
the boot choice is read back as a whole, and crashes in a row bring the
factory firmware back. The steps are the original ones. CAW Clock is under the MIT licence: see
[LICENSE-CAW-CLOCK](LICENSE-CAW-CLOCK).
