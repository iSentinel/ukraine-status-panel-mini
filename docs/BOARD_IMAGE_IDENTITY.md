# ESP32 Board Image Identity V1 — development gate

This is a compatibility identifier, not a signature, hardware attestation or authorization to install firmware. The development build still rejects Web OTA on C2, NM-TV and Pro. SDC2 legacy OTA behavior is unchanged.

## Fixed wire format

The ESP-IDF app descriptor starts at byte 32 of a plain ESP32 app image and is 256 bytes long. The current SDK linker script places .rodata_custom_desc immediately after .rodata_desc. Our 64-byte record is expected at file offset 288, in the first program segment. No searching the file for a magic string. Confirm the actual offset for every compiled chip/variant.

| Offset within record | Field |
| --- | --- |
| 0 | 8-byte magic USPMETA1 |
| 8 | schema = 1 |
| 9 | image role = 1 (app) |
| 10 | reserved uint16 = 0 |
| 12 | flash capacity uint32 LE |
| 16 | app slot capacity uint32 LE |
| 20 | board ASCII, 12 bytes, NUL terminated and zero padded |
| 32 | variant ASCII, 24 bytes, NUL terminated and zero padded |
| 56 | eight zero bytes |

Board identity is derived from the compile-time board profile, never from a user-editable setting. Exact variant may be checked independently. The offline tool validates normal image structure and appended SHA before identity. A legacy image remains structurally inspectable without --require-identity; that does not authorize an update. No signature is asserted by this format.

## Next gates

- Confirm record survives SDK linker garbage collection and is located at file offset 288 in actual C2 and classic ESP32 images.
- Run strict verifier against each actual app, wrong same-chip profiles, and factory images.
- Implement an on-device preflight that checks the fixed record before writing an update, then verifies a bounded complete staged image, exact byte count and authenticated integrity before selecting a boot partition. Do not call Update.end(true) and verify afterwards.
- Reject wrong board, invalid layout, wrong role, truncated/multiple/oversized multipart bodies and stale transactions. On all errors leave active boot selection unchanged.
- Confirm active partition and local critical services after restart. Test rollback and recovery with physical boards and backups.
- Establish source authenticity separately (trusted signed manifest/images). SHA-256 and metadata alone are not authentication.
- Keep legacy ESP8266 eboot workflow separate; do not claim the ESP32 design applies unchanged.

## Acceptance

Host validation and ABI tests are complete, target image validation and on-device activation remain pending. Test fixtures deliberately contain valid structural checksums even for wrong board metadata.

The bounded C++ prefix helper in BoardImagePreflight.h performs admission on
352 bytes, rejects truncated, malformed and wrong-profile prefixes, and is
covered by 4293 host checks. It is not wired to the upload callback and does
not verify the complete app. The development OTA block remains intact.
