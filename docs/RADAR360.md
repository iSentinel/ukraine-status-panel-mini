# Round screens and the GeekMagic Radar 360

**Experimental.** The build `usp_mini_radar360` compiles, and its screens
pass the picture tests on a computer. It has never run on a real device.
Do not install it: how to do that safely is not known yet (see the end of
this page).

## The device

| Part | Value |
| --- | --- |
| Model | GeekMagic Radar 360, RD03; its own firmware calls itself `radar21en` |
| Chip | ESP32-S3R8, 16 MB flash, 8 MB external memory (PSRAM) |
| Screen | round, 2.1", 360 x 360 points, GC9B72 controller over SPI |
| Button | pin 38, not used yet |
| Power | USB-C |

The pins come from people who opened the device
([scottbambrick/esphome-geekmagic-radar-360](https://github.com/scottbambrick/esphome-geekmagic-radar-360)).

## What is on the screen

These screens use the whole round glass:

| Screen | How it looks |
| --- | --- |
| Clock | Large digits. The seconds run along the edge. |
| Clock with hands | Settings page, tab **Clock**, **Look of the clock: With hands**. |
| Air alert | The whole circle has the colour of the threat. |
| Weather | The sun moves along the upper edge from sunrise to sunset. |
| Power | A dial of 24 hours, midnight at the top: green is power, orange is a cut, grey is a possible cut. |

The ring at the edge shows the air alert on every one of them: green is
quiet, yellow is unknown, and the colour of the threat during an alert. The
small dots at the top appear only when something needs a look: Wi-Fi, the
weather, the schedule or the Shelly.

The other screens (rates, fuel, map, PC and so on) are the usual 240 x 240
ones, in the middle of the glass. So are the clock on New Year's Eve, two
towns on one weather screen, and the power screen as a list or a comparison.
Tomorrow's cuts are not on the round dial, and the weather picture there does
not move.

## How it works

- `src/FrameCanvas.cpp` keeps a picture of the whole glass in the external
  memory. A screen is drawn there from its background up, and only the rows
  that changed go to the panel. It takes 2 x 259 200 bytes. Without that
  memory the panel shows the usual screens in the middle and asks for the
  memory again once a minute.
- `src/MiniRound.cpp` draws the round screens. `src/MiniRoundView.h` gives
  them the data and the words.
- `src/MiniLargeFont.h` holds the larger letters:
  `python3 tools/make_fonts.py --large`.
- `src/PanelGc9b72.h` starts the panel.

Build flags: `USP_FRAME_CANVAS=1` (the picture in memory and the large
letters) and `USP_ROUND_SCREEN=1` (the round screens). Other boards have
neither.

## Tests

    python3 tests/test_round_screens.py --arduinojson /tmp/aj743

draws every case of `tests/screen_cases.cpp` on a round glass. It checks
that no text leaves the circle, that an alert takes every screen and leaves
nothing behind, and compares the round screens with `tests/round_screens/`.

## Open until a device is here

- The real partition table. `partitions/usp_radar360_16mb_test.csv` is only
  for the compiler: never write it to a device.
- The first installation over Wi-Fi. The factory firmware is said to accept
  only an image with its own project name.
- A way back to the factory firmware.
- Colours, brightness, the speed of the screen and the external memory.

Until then the web page of this build refuses every firmware file, and there
is no update list for it.
