# Ultra and SDC2 resource measurements

Host controls for [#468](https://github.com/iSentinel/ukraine-status-panel-mini/issues/468#issuecomment-8181617485) and [#86](https://github.com/iSentinel/ukraine-status-panel-mini/issues/86) at 5501a514. Run the display trial separately from [the network tests](LINK_TESTS_20261229.md). Neither experiment changes the renderer or generated font data.

## Run from the repository root

The font tool imports the repository generator and needs Pillow and loguru.

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Werror -Isrc tools/measure_clock_updates.cpp -o /tmp/usp-clock
/tmp/usp-clock
python3 tools/measure_font_codes.py
```

## Work per minute of visible seconds

The model paints the entire seconds suffix at 00 and compares repainting all three cells every second with updating changed digits through 59. It uses the 48-pixel buffer and checks cell pixels, jumps, a repeated second and a forced repaint with a new colour.

| Font | Windows | Writes | RGB565 bytes |
|---|---:|---:|---:|
| 38 px | 180 → 67 | 4,080 → 1,924 | 233,160 → 100,398 |
| 24 px | 180 → 67 | 1,380 → 599 | 95,040 → 40,752 |

The reduction of about 57% covers only the seconds payload. A device trial needs full invalidation on layout, colour, time validity and screen changes. Compare the maximum and p95 loop gap, time to first web byte, alert lateness, free stack and image bytes. Hold the row size fixed initially.

## Font data

The tool reproduced the original six pools and compared runs for 571 glyphs after repacking. Giving 14 common symbols a single nibble and the other 32 two nibbles uses 26,175 bytes plus 276 bytes of tables, down from 28,713. The potential saving is 2,262 data bytes before decoder code and alignment. Only consider shipping this after measuring end-to-end image size and rendering cost on each CPU.

## Existing test images

Downloaded [the six 0.6.2-dev3 images](https://github.com/iSentinel/ukraine-status-panel-mini/pull/472) and checked their manifests and embedded identifiers. Remaining bytes use the application ceilings in tools/check_image_size.py.

| Target | Without Shelly | With Shelly | Without schedule |
|---|---:|---:|---:|
| Ultra | 68,320 | 58,640 | 101,344 |
| SDC2 | 64,368 | 53,632 | 98,992 |

A separate host comparison of gzip_webui.source and compress reproduced the full page at 295,494 raw and 87,398 compressed bytes. Removing one feature group at a time changed the compressed page by 599 bytes for Shelly, 7,360 for the power schedule, 5,097 for AIDA64, 2,766 for MQTT, 2,586 for fuel and 347 for the map. These differences overlap and cover the web asset alone. Keep the features during the network investigation so that A/B tests remain comparable.
