# Planned hardware qualification: GeekMagic SmallTV Pro GM32-N16 / V05-23

> **Status: idea, not planned.** Kept for reference after the owner review of the 2026-12-15 audit. Nothing here is a commitment or confirmed support. Work starts only as a separate, agreed task. See the [proposals index](README.md).

Device status: **ordered by the owner, awaiting delivery and exact hardware identification.** This is a fact about the purchase, not a commitment to support the board. Owner reports the device is in transit; seller may deliver another revision. This is not a supported or hardware-qualified target yet. Existing SmallTV Pro 8 MiB support remains unchanged.

## HW-PRO-N16-01 — evidence and identification

Owner-supplied seller/customer photographs show SmallTV Pro, GeekMagic branding, factory firmware V3.3.75EN, AP SSID SmallTV PRO and 192.168.4.1. Board marking V05-23, module marking GM32-N16 / WiFi+BT / N4XX, six unlabelled service holes, top capacitive touch area, USB-C, unpopulated RX8025T footprint. The buyer review identifies a classic ESP32-D0WD-V3 rev 3.1; this is a report, not our measurement. Do not infer physical flash size or PSRAM from module suffix alone. No pinout is confirmed for the six-hole header.

Reference current code: src/board_pro.h, platformio.ini env:usp_mini_pro, partitions/usp_pro_8mb_ota.csv, INSTALL_ESP32_EN.md. Known Pro pins are hypotheses for N16: SCLK 18, MOSI 23, DC 2, RESET 4, BL 25 inverted, touch 32; verify before driving unknown pins.

## HW-PRO-N16-02 — intake and recovery

Intake starts as soon as the board arrives. The steps below, including the read-only chip check and the two stock backups, are qualification steps done during intake; they are not conditions for starting it. Only experimental flashing waits for two matching backups and a checked recovery route.

- Photograph actual front, rear, PCB sides, module marking, display flex, connector and factory version. Record purchase listing and board revision privately. If delivered device differs, classify it separately; do not mark N16 qualified.
- Inspect stock UI, screen, short/long touch, brightness, Wi-Fi reconnect, update route and power behavior. Keep independent official alert channels.
- Identify GND, supply, TX/RX, boot and reset by continuity and known reference; do not assume the order of the six contacts or connect 5 V logic. Use 3.3 V UART logic, one suitable power supply, common ground; avoid backfeeding. USB-C data capability is unverified on this sample.
- With device in ROM download mode, use esptool 5.x read-only commands (replace port):
  `python -m esptool --port COM3 flash-id`
  `python -m esptool --port COM3 read-flash 0 ALL stock-a.bin`
  `python -m esptool --port COM3 read-flash 0 ALL stock-b.bin`
  Verify actual lengths against detected physical capacity and equal SHA-256 digests. Keep backups private (credentials may be present). Record chip/revision and security configuration; stop on read protection or inconsistent copies. Do not erase, change eFuses or write before recovery feasibility is established.
- Check the two copies offline with `python3 tools/inspect_stock_dump.py stock-a.bin stock-b.bin --flash-size <size from flash-id>`: it compares the copies, reads the chip type and flash size from the boot loader header and checks the partition table (MD5 when present, size, alignment, bounds, overlaps). It covers only the classic ESP32 layout (boot loader at 0x1000, table at 0x8000), refuses two names for the same file, and saves its JSON report only to a new file, so it cannot overwrite a backup. The report holds only checksums, sizes and partition names; it never talks to the device and never writes to the copies.
- Analyze captured factory partition table and image metadata offline; distinguish actual flash capacity, configured image size, OTA slots and filesystem. Record checksums; never publish raw private dump. Verify recovery route before any experimental flash.

## HW-PRO-N16-03 — compatibility-first development

If actual hardware matches known Pro and factory layout, first evaluate compatibility with existing Pro code in a private lab build (no blind OTA). If memory/layout or pins differ, create distinct proposed env `usp_mini_pro_n16` and explicit board/manifest identity only after evidence. Keep 8 MiB profile working. Select flash size and partition CSV from measured hardware, not from N16 name. Do not publish a guessed 16 MiB factory image. Preserve device identity checks; don't offer an incompatible image to existing Pro devices. A partition change needs verified UART recovery and migration of settings; a normal app OTA must not be assumed to update partitions.

A larger flash capacity would allow more program/filesystem space but not automatically more SRAM. Reuse common ESP32 code and renderer; add only confirmed pin/driver differences. First test screen colors/orientation, brightness, touch and network; then all native features and OTA. Optional BLE, MQTT and history require separate memory/timing qualifications, not part of first port.

## HW-PRO-N16-04 — qualification gates

- Verified hardware identity, two matching stock backups and documented recovery.
- Controlled first boot, correct display/backlight, touch events (including long hold), Wi-Fi/AP, settings and reboot.
- Correct native alerts, unknown/stale behavior, weather, power, rates, Shelly/SvitloBot where configured.
- Full CI matrix, exact image SHA-256, per-variant Flash/RAM/IRAM/heap/stack metrics, existing resource limits intact.
- Normal/slow/bad network timing qualification (at least 30 min each, existing <=22 s alert lateness gate), 24 h soak, restart and OTA recovery tests on exact image. No new stable release until real hardware evidence is recorded.
- RTC RX8025T footprint is unpopulated in photographs. Any RTC retrofit is a separate experimental hardware investigation: trace I2C/power/backup supply and components first; no automatic detection or populated-hardware claim.

Milestone: hardware intake when delivered; initial port after evidence; optional advanced features after baseline qualification. No fixed version or date promised. Documentation only — no firmware code, release manifest, build or OTA changes.

## HW-PRO-N16-05 — supplied photo evidence inventory

The owner supplied three photos from the seller's listing (2026-12-16). They are reference photos of the product as sold, not photos of a received or tested lab unit. Do not read them as proof of a measured 16 MiB flash chip. The source images are not project-authored; source: the seller listing linked below. The owner confirmed permission to keep them in this repository (2026-12-16).

Source listing for Pro: https://www.aliexpress.com/item/1005010250156249.html . Related TC14 reference listing: https://www.aliexpress.com/item/1005012095184366.html (a separate device, not a Pro revision).

The `.avif` files are the original bytes as supplied. The `.jpg` files are converted copies (quality 85) so that every browser can show them.

| Photo | Contents | Dimensions | Original `.avif` bytes | Original `.avif` SHA-256 |
|---|---|---|---:|---|
| [factory-screen](pro-n16/factory-screen.jpg) | SmallTV Pro V3.3.75EN, AP mode, SSID SmallTV PRO, 192.168.4.1, "Touch here" area on top | 960×720 | 25644 | `8708b52373357ce5eab0cdfc2c0aeb3ca5adf218fd692d5bbccbec7b71c362c4` |
| [pcb-module-side](pro-n16/pcb-module-side.jpg) | Module GM32-N16, WIFI+BT, N4XX; board V05-23; six service holes | 960×720 | 29000 | `33c166d8601531fb94f61e019833fcd4f6a972c735d1b4f500be3b61bc1b872d` |
| [pcb-reverse](pro-n16/pcb-reverse.jpg) | USB-C, display flex connector, unpopulated RX8025T footprint, six-pin header row | 960×720 | 14707 | `f0b71e6cc78730a7f7708795daec06481f1b742fd981165141d9ac1d11568a51` |

![Factory screen](pro-n16/factory-screen.jpg)
![Module side](pro-n16/pcb-module-side.jpg)
![Reverse side](pro-n16/pcb-reverse.jpg)

Not available in the repository: the photo of the board installed in the case, and the separate TC14 vendor specification image mentioned in the original review. They are not described further here. TC14 is a separate device and is not covered by this Pro plan.
