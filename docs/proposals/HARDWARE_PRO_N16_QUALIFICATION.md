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

The images themselves are **not** in the repository. The table below only describes them and records their expected size and SHA-256, so that they can be checked when they are added. Until then, the descriptions are second-hand notes, not attached evidence.

The following images were supplied by the owner from purchase listings/customer reviews. They are reference photos, not photos of a received or tested lab unit. Do not interpret them as evidence of a measured 16 MiB flash chip. Preserve the original WebP bytes and attribution to the source material; the source images are not project-authored.

Source listing for Pro: https://www.aliexpress.com/item/1005010250156249.html . Related TC14 reference listing: https://www.aliexpress.com/item/1005012095184366.html (a separate device, not a Pro revision).

| Intended repository path | Contents | Dimensions | Bytes | SHA-256 |
|---|---|---|---:|---|
| `docs/hardware/pro-n16/assembled-board.webp` | Installed board, GM32-N16 shield and six service holes | 723×960 | 81896 | `7c86e3a89bec75c5714714e2bd2522619a475087fd0aa7f83d4318aad18e8772` |
| `docs/hardware/pro-n16/pcb-module-side.webp` | Module close-up, V05-23 and N4XX markings | 960×720 | 45838 | `0f68e28408a7bd793ea1c697beff9aef9d40de51f984185c7aa0e0743464bacb` |
| `docs/hardware/pro-n16/factory-screen.webp` | SmallTV Pro V3.3.75EN, AP and top touch area | 960×720 | 29930 | `65e9b7c11b5718b097ebe2e2742c1ce1c8c1a6beeb20527094b7571f32f93af2` |
| `docs/hardware/pro-n16/pcb-reverse.webp` | USB-C, display connector, unpopulated RX8025T footprint | 960×720 | 52196 | `2613fcdfb2fef8e75ec2a0f9cf21b33fb5e5fe18c84a72de390c81075da3652a` |
| `docs/hardware/tc14/product-specifications.webp` | Separate TC14 vendor specification, ESP8266EX, 32 Mbit flash, 240×320 | 1024×1024 | 44606 | `bfd0cdeb0eed5d14624b2da108f6eb78348accc672c6b1b9eb7d2c253ebb1924` |

Binary transfer status: **PENDING**. The chat has the actual images, but the GitHub connector cannot consume the uploaded chat-image handles as raw bytes. The owner can unpack the prepared original-byte evidence archive at the repository root, verify its SHA256SUMS and commit the listed files to this PR branch. Do not replace reference photographs with generated images or add links to nonexistent paths. Once binaries are present, render them inline and record the exact commit. TC14 is included as a separate reference only; it is not qualified by this Pro plan.
