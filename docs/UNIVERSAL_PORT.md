# Universal RC4 integration

See [RC4](history/RC4.md) and [release roadmap](../ROADMAP.md). Previous checkpoints follow.

Current integration: [Universal rates 0.6.0-rc3](history/RATES_RC.md) on v0.5.4.

## RC3 · 2026-12-13

- Added [streaming crypto prices and TLS timing](history/RC3.md) with offline replay.
- Keep the three experimental board routes disabled pending physical qualification.
- Next, collect separate cold and subsequent handshake observations on Ultra and
  SDC2, establish display and recovery evidence on the three other models, and
  review 24-hour logs. Do not replace the stable manifest with a candidate.

## RC2 compatibility · 2026-12-13

- Added v1 application target records, status reporting and an on-device commit
  check with six board-specific 0.5.4 rollback digests. See [RC2](history/RC2.md).
- Run python3 tests/qualify_portal.py --images RC2_IMAGES --rc1 RC1_IMAGES
  on a Linux host with libcrypto.so.3. This compiles the real callbacks and
  mocks HTTP, Flash and SDK results. No hardware is touched.
- Run python3 tests/qualify_rc1.py ARCHIVE for either RC archive.
- Pending hardware tests on every target. Keep the experimental boards serial-only
  and latest.json unchanged until qualification. Check physical layout and
  restoration, then test the rates screens and record the 24-hour observations.

## RC1 qualification progress · 2026-12-13

- Built all 15 profiles. Verified 12 factory layouts and 12 ESP32 ELF digests.
- Added the [offline catalog and client checks](HOST_VERIFICATION.md).
- Run python3 tests/qualify_rc1.py ARCHIVE to check every target combination.
- Next, embed versioned board, slot layout and role identifiers in each app.
  Validate them on the panel before activation. Test same-chip conflicts,
  missing fields, malformed streams and recovery. Keep new board OTA disabled.
- Physical qualification and the production manifest are pending.

Historical Stage 2 checkpoint follows.


# Universal board port — Stage 2

Base: 6aa561929071c06efb711ba48564159312a02e0ffb7aedfbae26d8ea5a2edc22 (main, after clock and currency PRs).
Hardware reference: smalltv-mod v3.18.0, e546abcc8a520a0e59e7fbe0eb4d7b643d269f7d, WTFPL.

## Status

- C2, NM-TV and Pro profiles and nine PlatformIO environments integrated.
- Legacy ESP8266/SDC2 environments remain unchanged. No production release manifest changes.
- New board Web OTA rejects uploads without invoking the firmware upload callback.
- Touch GPIO is declared on classic ESP32 boards; no touch handler yet.
- Host regression: 14 suites PASS; 22 profile/layout cases and five ESP32 image test methods.
- Offline verifier checks chip, app descriptor, segments, checksum, appended SHA and 8192-byte slot reserve. It cannot establish exact board identity or authorization.
- C2 main build started, status in ../c2-build.log (relative to the source root). Factory images and hardware not qualified.

## Next gates

1. Complete C2 build and check ELF ISA, app and factory image, partition layout and SHA. Preserve build log. Do not publish as a stable release.
2. Build Pro and NM-TV sequentially (isolated SDK caches or separate MCU batches), check image size and Xtensa ISA. Preserve all artifacts under the development workspace.
3. Add board-bound app metadata with a stable, versioned format. Verify identity inside a validated image, not file name, chip ID alone or a browser-supplied field. Require exact board, layout and image role before activating OTA. Keep new boards serial-only until implementation and negative tests pass.
4. Confirm actual PCB, flash ID, boot security settings, recovery UART, and a full verified stock backup before any hardware flash. No eFuse changes. Verify Wi-Fi, display, touch, settings migration, alert freshness, currency, and resource limits on each board. Official alert channels remain independent.
5. Extend manifest with exact variant IDs and per-board limits. Ensure the larger manifest fits or is streamed on legacy boards. Add factory assets only as separate serial-install images. Qualify all 15 variants before universal release.

No source changes from this development workspace are published to GitHub until write access and review are available.
