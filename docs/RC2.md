# USP Mini 0.6.0-rc2 · Application compatibility

## What changed

Each application carries one NUL-terminated ASCII target record. The same value is
reported by GET /api/status in imageTarget. The format identifies the application
role, board, flash layout and build options. For example, @USP1:app:sdc2:dual180:N!
means an SDC2 application for two 0x180000-byte slots with the schedule and no Shelly.
The other option codes are S (schedule plus Shelly) and P (neither feature).
The panel permits changing those options on the same board.

| Directory | Physical target | Layout ID | Web route in RC2 |
| --- | --- | --- | --- |
| esp8266 | SmallTV Ultra ESP-12F | 4m1m | Guarded |
| sdc2 | JUZIPi SD PRO SDC2 | dual180 | Guarded |
| c2 | C2 CH340C | dual180 | Disabled |
| pro | SmallTV Pro 8 MiB | dual220 | Disabled |
| nmtv | NM-TV-154 4 MiB | dual180 | Disabled |

## Before installation

Confirm the PCB, flash size and partition map independently. Keep a backup of
settings and a working recovery path. RC2 has no hardware sign-off. Match the
file in CHECK.html after extracting this archive. Loader and factory images are
separate lab artifacts and must never be uploaded as an application.
The Ultra loader identifies itself as 0.6.0 and is byte-identical to the RC1
loader. It does not implement the panel application upload guard.

The new on-device check takes effect once RC2 runs. A panel running 0.5.4 or
RC1 has its previous firmware upload behavior. Do the offline check first.
The new handler may write to staging storage during the transfer. It waits for
the final authenticated request callback before asking the SDK to activate the
image. A disconnected, incomplete or multi-file upload must not commit it.

Ultra checks the 4 MiB chip size, eboot size and CRC. The ESP32 path checks
running and alternate slot offsets and sizes, chip, descriptor and exact image
extent. Only the first mapped data segment can supply the tag on ESP32. The
SDK remains responsible for image integrity when selecting the new boot slot.
This tag prevents accidental swaps. It provides no digital signature or
proof that a physical device matches the firmware currently running on it.

## Rollback

Ultra and SDC2 additionally accept the three exact published 0.5.4 application
digests for their own board. An untagged RC1, a locally rebuilt 0.5.4, other
old versions and arbitrary untagged images are refused. Returning to 0.5.4
also removes the new on-device check. Hardware rollback remains untested.

## Qualification on a test device

Check the display, Wi-Fi, time, persisted settings, both rates screens and
offline expiry. Test recovery separately. On a trusted LAN, with cryptocurrency
rates enabled and no simultaneous OTA, run the optional observer from the
extracted kit. The host requires Python and requests. Replace PANEL_IP and
the variant with the actual ones. Add --user admin to prompt for a password.

    python3 tools/soak_rc.py --host PANEL_IP --variant sdc2-noshelly --output samples.jsonl
    python3 tools/soak_rc.py --review samples.jsonl --variant sdc2-noshelly

The observer uses GET /api/status every five minutes and writes a new file.
It stops on transport, response or identity errors. Review mode uses no network.
A complete run covers at least 24 hours, with no sample gap above 330 seconds,
no uptime jump above the 30-second tolerance and at least two distinct successful
ticker refreshes. A PASS covers only these observations. It cannot prove screen
quality, firmware authenticity or continuous data availability. Inspect heap,
largest block and stack headroom separately. Do not run during a firmware update.
