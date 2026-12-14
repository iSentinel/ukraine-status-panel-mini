# USP Mini roadmap

Goal of 0.6.0: one firmware with the Ukraine Status Panel features for every
device that smalltv-mod supports. The stable public version stays 0.5.4 until
0.6.0 passes the checks below. The full 0.6.0 development log (RC1 to dev14)
is kept in [docs/history/ROADMAP-0.6.0-log.md](docs/history/ROADMAP-0.6.0-log.md).

## Devices

| Device | Chip | Build | First install | Status |
|---|---|---|---|---|
| SmallTV (first version) | ESP8266 | `usp_mini_release*` | stock web update | same image as Ultra; not tested on hardware |
| SmallTV-Ultra | ESP8266 | `usp_mini_release*` | loader, then web update | in daily use (lab cube); 0.6.0 24-hour run in progress |
| SDPro Smart Weather Clock | ESP8266 | `usp_mini_release*` | loader renamed `SDP_…`, then web update | same image as Ultra; not tested on hardware |
| SmallTV ESP32-C2 | ESP32-C2 | `usp_mini_c2*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV SDC2 board | ESP32-C2 | `usp_mini_sdc2*` | CAW Clock installer or serial | released in 0.5.x; 0.6.0 works for a tester |
| NM-TV-154 | ESP32 | `usp_mini_nmtv*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV Pro | ESP32 | `usp_mini_pro*` | serial header, factory image | builds; not tested on hardware |

Each board has three builds: full, `_noshelly` and `_nopower`. The ESP8266
install steps are in [INSTALL_EN.md](INSTALL_EN.md), the SDC2 steps in
[INSTALL_SDC2_EN.md](INSTALL_SDC2_EN.md), the C2, NM-TV-154 and Pro steps in
[INSTALL_ESP32_EN.md](INSTALL_ESP32_EN.md). Devices without a test on
hardware are released marked "not tested, at your own risk" (README table).
Web updates are on for every board; each update file is still checked for
its board, memory layout and integrity before it is installed.

## Next steps, in order

1. Done: the release set of 0.6.0 is in `firmware/0.6.0/` (built from
   e96a7ee: 15 panel images, loaders, 3 factory files) with the update
   lists in `firmware/`. ESP8266 cube: 7 h 40 min without a restart on the
   0.6.0 code (lowHeap 6520 B, lowBlk 3600 B, contstk 832 B; dev13: 6584,
   3504, 596). SDC2 tester: 11.6 h, every source answered.
2. Run the exact 0.6.0 ESP8266 file on the cube for a few hours.
3. Merge into `dev/0.6.0` and `main`, then tag and release, after the
   owner's approval. Panels are offered 0.6.0 as soon as the lists are on
   `main`.
4. After the release: test on real hardware whenever a C2, NM-TV-154,
   Pro, first SmallTV or SDPro owner can help, and change its status in
   the README tables.

## Rules that stay

- The panel reads its data itself; no extra server is needed.
- Certificate and host name checks stay on for every HTTPS source.
- Alerts come first: no other request may delay an alert check.
- Do not lower the memory limits in `TlsGate.h` and `WifiReserve.h`
  without measurements on the device.
- The panel is not the only alert channel: keep the official alerts on.
