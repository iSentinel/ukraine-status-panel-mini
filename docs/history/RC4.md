# USP Mini 0.6.0-rc4 integration

This development branch combines release preparation 65009a9 and rates 9ded63f.
The public 0.5.4 update channel is unchanged. No hardware is qualified here.

- Keep separate currency and crypto screens, bounded Kraken parsing and TLS
  timing. Use the RC3 observation procedure with the RC4 observer and a new log.
- Use the exact ESP32 partition policy before Update.begin on SDC2. Check both
  flash sizes, all five partitions and the running, boot and next slots. A
  nonstandard layout can prevent further Web OTA. Verify recovery first.
- Keep C2 CH340C, Pro and NM-TV serial-only. Touch builds remain experimental.
- For RC4 ESP32 packages require both the embedded descriptor and target tag.
  The default CLI verifies the trusted digest list. Explicit identity inspection
  can examine unpublished artifacts and does not authorize installation.
- The Web uploader retains RC3 target and rollback handling. It does not provide
  firmware signing. The separate staging adapter never activates a partition.

Host checks passed for 38 tests. The extracted callbacks were also exercised
against RC3 and 0.5.4 fixtures and rejected malformed flash, boot and NVS states.
Repeat with new binaries before packaging. Check resource limits and perform
physical recovery and 24-hour qualification before publication.

## Cross-checking the archived matrix

The offline review uses the full build commit ID and a matrix directory with
one folder per variant plus a separate loader folder. SHA256SUMS in each
folder covers the original files, including SOURCE.txt, ENV.txt and VERIFY.json.

    python3 tools/audit_rc_bundle.py --root "$MATRIX" --source "$COMMIT" \
        --log "$BUILD_LOG" --version 0.6.0-rc4 --out rc-evidence.json

The audit compares all 15 application identities, sizes, slot margins and
digests from two paths and checks all 12 factory images. Its 19 proposed
assets are 15 applications and four no-Shelly factory images. The full
qualification ZIP additionally includes eight other factory images and a
loader. The loader embeds a base version only, so check its exact source
receipt and SHA-256 separately. Recovery on hardware remains pending.

## RC4 observer revision 2

Use tools/soak_rc.py from the revised QA kit with the crypto page enabled.
The original RC4 firmware and initial ZIP are unchanged. The revised observer
records the firmware lowHeap and lowBlk separately from HTTP sample minima.
These counters can include activity before collection and can be cleared by
a crash reset. Do not reset them during a test. The ESP8266 margin subtracts
the project's 5120-byte Wi-Fi reserve. It is a diagnostic comparison, not an
instantaneous TLS heap measurement. A missing ESP8266 heap minimum, negative
margin, or more than 900 seconds without a distinct observed successful ticker
refresh makes a run incomplete. This includes both ends of the log. The TLS
skip delta is omitted when the counter decreases or has fewer than two samples.
Power, weather, alert data and screen behavior still require separate checks.

## Web upload timing

Use the bundled uploader's 180-second timeout for the entire POST socket
operation. A (7, 180) connect/read timeout can impose a seven-second write
limit in Requests. On a loopback receiver with constrained socket buffers
and a deliberate 8.5-second read stall, the short setting raised a connection
error at 7.01 seconds and only 57,344 of 846,016 multipart bytes arrived.
The 180-second setting completed in 8.62 seconds. Without backpressure,
both settings succeeded. This reproduces a possible cause of the first
interruption. No device-side trace was available to establish causation.
Check running version, uptime and configuration after a lost response.
Never infer failure from a lost response alone or resend automatically.
