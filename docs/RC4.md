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
