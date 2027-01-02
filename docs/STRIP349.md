# Waveshare / SpotPear ESP32-S3-Touch-LCD-3.49

**Experimental.** The builds `usp_mini_strip349` and `usp_mini_strip349v1`
compile, and the screens pass the tests on a computer. They have never run on
a real board, and there is no file to download. Do not install them before
the list at the end of this page is done.

## The device

| Part | Value |
| --- | --- |
| Chip | ESP32-S3R8, 16 MB flash, 8 MB external memory (PSRAM) |
| Screen | long LCD, 3.49", 640 x 172 points lying on its side, AXS15231B controller over QSPI |
| Touch and battery | not used yet |
| Power | USB-C or the battery |

The pins are in `src/board_strip349.h`. They come from the
[maker's page](https://docs.waveshare.com/ESP32-S3-Touch-LCD-3.49) and from
the open firmware [xiaozhi-esp32](https://github.com/78/xiaozhi-esp32).

### Two versions of the board

| What is known | Build |
| --- | --- |
| `Rev1.1` on the board or `V2` on the case (sold since June 2026) | `usp_mini_strip349` |
| surely the first version | `usp_mini_strip349v1` |
| no mark, or it cannot be read | none yet: find out the version first |

A missing mark does not prove the first version, above all on a board from a
reseller. Compare the board with the drawings of both versions on the
[maker's page](https://docs.waveshare.com/ESP32-S3-Touch-LCD-3.49/Resources-And-Documents)
or ask the seller before writing anything to it.

The reset and the backlight of the screen are on other pins. With the wrong
build the screen stays dark.

## What is on the screen

| Screen | How it looks |
| --- | --- |
| Clock | Large time and the date, the weather and the state of the alert |
| Air alert | The whole glass has the colour of the threat |
| Weather | Now, the details, and the next days |
| Power | The time until the next change, the bands of today and tomorrow |

The line at the lower edge has the colour of the alert state. While an alert
is on, all the edges have it.

All the other screens (rates, fuel, map, PC and so on) are the usual
240 x 240 ones, made smaller, at the left edge. The time, the weather and the
state of the alert stand beside them. Small texts are harder to read there.

The rotation of the settings page can only turn the picture upside down
(180 degrees). The flip cards are not on this glass.

## How it works

- `src/FrameCanvas.cpp` keeps a picture of the whole glass in the external
  memory (2 x 220 160 bytes).
- `src/PanelAxs15231b.h` starts the panel and its power. The controller takes
  only whole pictures of an upright screen, so each picture is turned on its
  way (`src/StripTurn.h`) and sent when something in it changed.
- `src/PanelSmall.h` holds the usual screens, `src/MiniShrink.h` makes them
  smaller.
- `src/MiniStrip.cpp` draws the screens, `src/MiniStripView.h` gives them the
  data and the words.

Build flags: `USP_FRAME_CANVAS=1` (the picture in memory),
`USP_STRIP_SCREEN=1` (these screens), `USP_STRIP349_V1=1` (the first version
of the board).

## Build and test

    pio run -e usp_mini_strip349
    python3 tests/test_strip_screens.py --arduinojson /tmp/aj743

The second command draws every case of `tests/screen_cases.cpp` on this
glass, checks that an alert takes over every screen, and compares the
pictures with `tests/strip_screens/`.

## Open until a board is here

- A photo of the board and its marks, to know the version.
- A copy of the factory memory, taken over USB before the first Wi-Fi
  connection and before the first installation, and the way back to it. The
  copy stays private.
- The first start, the partition table, the colours, and which way up the
  picture stands.
- How long it takes to send a picture, and whether a change is seen as a
  moving edge.
- That the board stays on when it runs on the battery.
- That a phone reads the smaller setup QR code (a program on a computer does).
- 24 hours of work without a restart, also through an alert.

Until then the web page of this build refuses every firmware file, and there
is no update list for it.
