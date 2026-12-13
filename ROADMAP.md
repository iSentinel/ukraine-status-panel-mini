# USP Mini roadmap

Goal of 0.6.0: one firmware with the Ukraine Status Panel features for every
device that smalltv-mod supports. The stable public version stays 0.5.4 until
0.6.0 passes the checks below. The full 0.6.0 development log (RC1 to dev14)
is kept in [docs/history/ROADMAP-0.6.0-log.md](docs/history/ROADMAP-0.6.0-log.md).

## Devices

| Device | Chip | Build | First install | Status |
|---|---|---|---|---|
| SmallTV (first version) | ESP8266 | `usp_mini_release*` | stock web update | same image as Ultra; not tested on hardware |
| SmallTV-Ultra | ESP8266 | `usp_mini_release*` | loader, then web update | in daily use (lab cube) |
| SDPro Smart Weather Clock | ESP8266 | `usp_mini_release*` | loader renamed `SDP_…`, then web update | same image as Ultra; not tested on hardware |
| SmallTV ESP32-C2 | ESP32-C2 | `usp_mini_c2*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV SDC2 board | ESP32-C2 | `usp_mini_sdc2*` | CAW Clock installer or serial | released in 0.5.x |
| NM-TV-154 | ESP32 | `usp_mini_nmtv*` | USB cable (esptool), factory image | builds; not tested on hardware |
| SmallTV Pro | ESP32 | `usp_mini_pro*` | serial header, factory image | builds; not tested on hardware |

Each board has three builds: full, `_noshelly` and `_nopower`. The ESP8266
install steps are in [INSTALL_EN.md](INSTALL_EN.md), the SDC2 steps in
[INSTALL_SDC2_EN.md](INSTALL_SDC2_EN.md).

## Next steps, in order

1. Memory: measure the new HTTPS code on the ESP8266 cube (lowest free
   heap, largest free block, free stack) against dev13: lowHeap 6584 B,
   lowBlk 3504 B, contstk 596 B.
2. Build all 15 standard images from one commit and check them with
   `tools/verify_usp_mini_image.py`, `tools/verify_esp32_app.py` and
   `tools/verify_factory_layout.py`.
3. Test on real hardware, one device of each kind: install, Wi-Fi, screen,
   alerts, weather, rates, schedule, a 24-hour run with
   `tools/panel_soak.py --kind day`, and recovery over serial.
4. Write install guides for C2, NM-TV-154 and Pro (EN, RU, UA).
5. Allow web updates on the ESP32 boards only after step 3 passed on them.
6. Release: tag, release files, `firmware/latest.json`, after the owner's
   approval.

## Rules that stay

- The panel reads its data itself; no extra server is needed.
- Certificate and host name checks stay on for every HTTPS source.
- Alerts come first: no other request may delay an alert check.
- Do not lower the memory limits in `TlsGate.h` and `WifiReserve.h`
  without measurements on the device.
- The panel is not the only alert channel: keep the official alerts on.
