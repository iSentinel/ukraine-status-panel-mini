# USP Mini Hardware Lab — diagnostic firmware and browser qualification tool

> **Status: idea, not planned.** Kept for reference after the owner review of the 2026-12-15 audit. Nothing here is a commitment or confirmed support. Work starts only as a separate, agreed task. See the [proposals index](README.md).

Original status at review time, replaced by the banner above: requested by the owner as a separate development stream; no firmware or browser implementation shipped by this document. Initial target is incoming SmallTV Pro GM32-N16 / V05-23; see [hardware qualification](HARDWARE_PRO_N16_QUALIFICATION.md). Reuse across existing ESP8266, ESP32-C2 and classic ESP32 models; TC14 and other unknown boards stay identification-only until their pins/layout are verified.

## Current baseline

The project already ships flasher/index.html using ESP Web Tools 10.5.2 and tools/make_flasher_site.py, publishing chip-family manifests for C2, NM-TV-154 and Pro via GitHub Pages. The existing generator checks release SHA256SUMS and writes a factory image from offset zero; the page warns that it does not back up flash. Chip-family checks alone cannot distinguish board revisions. Do not extend those public install buttons to guessed N16 images.

Hardware Lab is a separate advanced diagnostic page, proposed flasher/lab/, linked from the existing installer without changing normal install behavior. Evaluate pinned, locally bundled esptool-js and its exact API support on each chip for read/identify/write; use esptool CLI fallback when a browser operation or chip is unsupported. Web Serial requires a supported desktop browser (Chrome/Edge), secure context (HTTPS or localhost), user-selected serial port and correct OS driver. No cloud upload of backups or serial logs. No automatic flash/erase on connection.

## LAB-01 — read-only identification (first deliverable, before arrival)

Connection state machine: disconnected -> port chosen -> ROM sync -> identified -> disconnected. Handle cancel, busy port, manual boot mode, failed sync, timeout, unplug, and release locks on error. Adapter DTR/RTS reset only when verified; manual GPIO0/reset instructions only for documented pins. Use one exclusive port session; serial monitor and bootloader must not contend.

Identify chip family, model/revision where available, physical JEDEC flash ID/capacity, security state when supported. Distinguish detected flash from firmware header setting; do not infer board, PSRAM, GPIO or LCD controller from chip family. Report UNKNOWN/UNSUPPORTED rather than guessing. Provide manual board identity with evidence and physical connection guide. For Pro N16 use verified 3.3 V logic UART and a single suitable power supply; USB-C data capability is not established, do not assume it exposes a COM port. C2 CH340C direct USB data is documented; other boards need verified connection route.

## LAB-02 — backup and offline analysis

Read full detected physical flash twice with a bounded size cap (initial 4/8/16 MiB), timeouts and progress, compare length and SHA-256 in browser via Web Crypto, then offer two local files or one verified image plus receipt. Do not claim backup verification from an unchecked download click: let user reselect saved backup, recompute digest and confirm it matches current device receipt. A backup is not proof of recoverability; inspect ROM recovery access and security state. No cloud transmission, telemetry or password extraction. Warn that raw flash contains private credentials. Do not bypass secure boot, encryption or read protection; stop when a safe recovery path cannot be established. Keep raw backups separate from sanitized reports.

Parse known partition formats offline, validate table bounds/alignment, non-overlap and actual flash size, check image metadata, partition/bootloader compatibility and SHA-256. ESP8266 uses its own layout rules; don't interpret as ESP32 CSV. Unknown/encrypted layout is UNKNOWN and blocks writes. Browser errors must leave existing firmware unmodified. CLI fallback documented with two read-flash operations and hash comparison.

## LAB-03 — independent diagnostic firmware

Proposed project tree diagnostic/ with own PlatformIO config, reusable bounded core, board-specific profiles, host fixtures. First implement classic ESP32 headless UART diagnostic with no LCD/GPIO probing, followed by confirmed Pro display and touch profile. Then ESP8266 and C2; TC14 display only after identification. Candidate targets usp_diag_esp32, usp_diag_esp32c2, usp_diag_esp8266, usp_diag_pro, usp_diag_pro_n16, usp_diag_tc14 (names provisional). No integration into stable update manifests; diagnostic image distinctly identified and not an air-alert replacement.

Stages:
- CPU/SDK/reset reason, revision, frequency, core count; detected flash size and configured size separately; free/min heap, maximum free block, stack, PSRAM if initialized/supported; report runtime partition layout read-only.
- UART-driven LCD color bars, labeled corners, orientation and dimensions, inversion/RGB-BGR, backlight levels, all require verified board profile. Visual confirmation is operator PASS, not automatic pass based on successful draw call.
- Touch raw baseline, bounded sampling, threshold calibration, short/long event counts (only confirmed pins). No blind GPIO output sweep, no eFuse writes or arbitrary I2C bus probing. Optional RTC probe only on verified wiring, RX8025T is unpopulated in reference photos.
- Wi-Fi connection and reconnect on explicit user-provided temporary test network, RSSI, packet timing; no secret logging/persistence. BLE/Classic feature detection and opt-in bounded radio test only on compatible SoC; no continuous scanning or interference with existing deployment. TLS verified test endpoint, bounded requests, record DNS/TCP/TLS/body and peak heap; no certificate bypass.
- Bounded CPU/memory stress and watchdog observations, no default destructive flash endurance test. All tests have timeouts and cancellation, restore safe outputs. UART report available even if LCD fails. Optional LCD interactive screens show results, not mandatory to finish.

Machine-readable JSONL serial events and final versioned JSON summary. Distinguish PASS, FAIL, SKIP, UNKNOWN, NEEDS_OPERATOR; include test id, elapsed ms, measured value/unit, reason, board profile, binary hash, tool/firmware version, boot/session identifier and reset reason. No Wi-Fi passwords, access tokens, raw dump or MAC by default. Export report locally; owner explicitly shares sanitized report. Independent diagnostic firmware does not deliver production alerts.

## LAB-04 — write/restore workflow (only after LAB-01/02 qualify)

Proposed state sequence identified -> backup verified -> recovery reviewed -> image verified -> explicit operator approval -> write -> verify -> boot test. Bind approval to current connection/device identity, measured capacity, selected exact board/layout and image digest; disconnect/reconnect, image change or reset of session invalidates approval. Reject wrong chip, board/layout mismatch, unsupported security state, missing or changed backup, incorrect SHA, offset/length outside physical flash, unknown boot mode, unsupported operation. Do not bypass board-specific checks using a generic ESP32 manifest.

Prefer an app-only diagnostic install into a confirmed suitable partition only when boot/OTA mechanics and recovery are proven; otherwise use explicitly documented serial installation with correct bootloader/partition metadata. Never assume ordinary app OTA changes partition layout. Factory/repartition/whole-flash restore are destructive operations and require separate explicit confirmation, verified saved dump and matching physical capacity/device; no automatic fallback, erase-all, write or retry. Preserve power stability. Read-back verification/checksum using supported tool; state clearly if unavailable and block unqualified promotion. Restore stock via verified serial recovery; never write another device's private backup. A successful flash is not a successful hardware test.

## LAB-05 — browser UI

1. Connect / disconnect, chip identity and manual board selection.
2. Read-only scan, partition viewer and serial log.
3. Create backup twice, compare and save, reselect verified local backup.
4. Diagnostic install (locked until prerequisites), optional test-image SHA details.
5. Serial monitor with bounded log buffer and local JSON report download.
6. Install exact approved USP Mini image or restore verified stock, separate confirmations.

Use UA/RU/EN, explicit read-only vs writes, accessible keyboard controls, visible progress/errors, no network calls containing device data. Keep dependencies pinned and preferably self-hosted; no third-party analytics on lab page. Serve separate lab assets; do not replace existing installer. Public page can expose read-only features first; write actions and experimental manifests remain private/test-only until qualified.

## LAB-06 — regression and qualification

Host tests for serial mock timeouts/unplug/locks, identity and stale session, unknown chip/flash, oversized reads, duplicate backup mismatch, partition parser malicious/truncated/overlap/bounds, image digest and policy rejection, cancellation before/after write, operator result states, report redaction, UI supported/unsupported browsers, safe default with unavailable features. Test 4/8/16 MiB backup on actual supported ROM/stub; compare with CLI and verify saved files. Test real Pro N16 only after arrival and identity, then C2/SDC2/Ultra/NM-TV/Pro as available. Exact artifact SHA, build logs and resource deltas; verify restore on owned lab hardware before enabling public write. Existing release gates, alert priority, memory reserves and stable manifests untouched. No claiming new board support based solely on compile checks.

## Proposed PR order and deliverables

| ID | Deliverable | Dependency |
|---|---|---|
| LAB-01 | Separate browser read-only connect and identification, CLI fallback, mocked tests | None; start before hardware |
| LAB-02 | Local double backup, digest/receipt and offline layout viewer | LAB-01 |
| LAB-03 | Separate headless diagnostic BIN + JSONL contract, then board-specific display/touch tests | Known chip; actual GPIO evidence for board tests |
| LAB-04 | Gated browser diagnostic flash and recovery flow | LAB-01/02, exact image, verified lab recovery |
| LAB-05 | UA/RU/EN browser interface, serial monitor and report | Incrementally with prior stages |
| LAB-06 | Real-device acceptance matrix and documented recovery | Device arrival; exact artifact |

Keep work in small PRs referencing these IDs. LAB-01/02 and headless prototype can be developed in parallel with firmware 0.6.x stabilization without growing the production BIN. No fixed release date or qualification claim. The incoming N16 must be confirmed before its profile is activated.
