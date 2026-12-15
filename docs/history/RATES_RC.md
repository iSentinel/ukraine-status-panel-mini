# USP Mini 0.6.0-rc5 · Universal rates

RC5 adds a dedicated Rates tab to RC4. Save rates updates only the two rotation bits and asset selections.
This is a development build for hardware qualification. No panel was updated during packaging.

Read RC4.md for layout checks, RC3.md for ticker changes and RC2.md for the inherited OTA guard. This kit does not authorize installation.

## Screens

In the main Rates tab, choose the bank and the assets for either independent rotation page.
Both pages are optional. Existing currency choices use the same source IDs and screen bit.
The new crypto page is off by default. Screen bit 64 enables it and miniCurrency.crypto
selects BTC (1), ETH (2) and SOL (4). The selection defaults to all three when omitted.
The bank page keeps its original USD, EUR and PLN prices in UAH.

The crypto page displays Kraken last trades in USD, rounded to cents. One public HTTPS
request gets all three prices without credentials or a separate server. An incomplete reply
leaves the previous snapshot intact. The panel tries every five minutes when eligible.
The values become stale after 15 minutes and disappear after one hour. A failed request
waits ten minutes, or one hour for HTTP 403/429. The displayed time is receipt time.
The schedule has priority over discretionary requests. An active or unknown alert pauses
discretionary HTTPS requests. The status API exposes miniCryptoError, miniCryptoAgeSec,
miniCryptoHttp, miniCryptoMs, miniCryptoHandshakeMs, miniCryptoBytes and miniCryptoTls.

## Files

Open CHECK.html in the verification kit before choosing a file. See CHECK.md for the limits of the check.

- app contains application images. Each directory names a specific board.
- noshelly includes the power schedule. shelly also enables the voltage display.
  nopower excludes both of these features. All three include fiat and crypto.
- factory contains merged ESP32-family images for serial lab work only.
  A factory image includes a bootloader and partition table.
- loader contains the ESP8266 first-install helper. It runs separately from the panel.
- SHA256SUMS covers every binary. Verify it from the extracted archive root.
- matrix.json records actual app sizes and slot margins. It is an offline inventory.
  The stable latest.json endpoint is unchanged.

## Hardware status

ESP8266 Ultra and SDC2 were previously supported. This release candidate needs a new
device run on both. C2 with CH340C, SmallTV Pro and NM-TV-154 remain experimental.
Web installation on those three development profiles is disabled. The C2/SDC2 pair
shares a chip ID while using different pins, as do Pro and NM-TV-154. Each image must
match the physical board and flash layout. Image checks and labels do not authenticate
board identity. No automatic cross-board upgrade is supported.

Before promoting a board, verify the physical model, recovery access, existing partition
map and backup. Test the LCD, clock, panel language, saved configuration, Wi-Fi recovery,
TLS, source freshness and 24-hour stability. Include a real Kraken refresh on each chip
family and mixed rotation with both price pages active. Confirm that stale data ages out
while offline. Check optional GPIO32 touch separately on the two classic ESP32 boards.
Touch controls are outside this candidate.

## Reproduce the checks

For a new build use a new revision and review the new digests. Rebuilding frozen RC binaries with different timestamps changes their hashes.

Use PlatformIO 6.2.0 with the pinned platforms in platformio.ini. Keep separate
build directories for ESP8266, ESP32-C2 and classic ESP32. Give each ESP32 family
its own PLATFORMIO_CORE_DIR because the custom SDK settings rebuild cached libraries.

1. Run python3 tools/gzip_webui.py --check.
2. Run python3 tools/run_host_tests.py --arduinojson /path/to/ArduinoJson/src --images firmware/0.5.4
   with ArduinoJson 7.4.3. The release input checks previously published images.
3. Build each environment with pio run -e NAME. Each prefix usp_mini_release,
   usp_mini_c2, usp_mini_sdc2, usp_mini_pro and usp_mini_nmtv has the three suffixes
   (empty), _noshelly and _nopower. Build usp_mini_loader separately.
4. Collect the outputs under images/NAME/ preserving firmware.bin, firmware.elf and
   the ESP32 bootloader.bin, partitions.bin and firmware.factory.bin. Keep all files
   from one source revision. Compare the source and embedded version labels.
5. Use python3 tools/package_universal_rc.py --review images review.json to
   check all applications and produce a separate list of digests. Compare with
   the compiler output and test logs before merging reviewed entries into
   tools/known_apps.json. The review command never updates that catalog.
6. Run python3 tools/package_universal_rc.py images usp-mini-0.6.0-rc5.zip on Linux
   with readelf installed. The command exits nonzero on a missing or mismatched file.
   SHA256SUMS is inside the resulting ZIP.
