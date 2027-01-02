# Waveshare ESP32-S3-Touch-AMOLED-2.16

**Experimental.** The build `usp_mini_amoled216` compiles, and its screens
and rules pass the tests on a computer. It has never run on a real board,
and there is no file to download. Do not install it before the list at the
end of this page is done.

## The device

| Part | Value |
| --- | --- |
| Chip | ESP32-S3R8, 16 MB flash, 8 MB external memory (PSRAM) |
| Screen | AMOLED, 2.16", 480 x 480 points with round corners, CO5300 controller over QSPI |
| Touch | CST9220 |
| Battery | optional, looked after by the AXP2101 power chip |
| Power | USB-C |

The pins are in `src/board_amoled216.h`. They come from the
[maker's page](https://www.waveshare.com/esp32-s3-touch-amoled-2.16.htm) and
its examples.

## What is on the screen

| Screen | How it looks |
| --- | --- |
| Main | Large time, the weather and the power cuts at once, and the battery |
| Flip clock | Hours and minutes in one row on the whole screen, with or without small seconds under them. The cards turn. Settings page, tab **Clock**: look **Flip cards**, and the time format with or without seconds |
| Air alert | The first minute the whole screen has the colour of the threat. Then only the edge has it, and the middle shows the map |
| Power | The time until the next change, and the bands of today and tomorrow |
| Weather | Now, the way of the sun, and three days |
| Alert map | The whole country with the signs of the threats |
| Night | Only a dim clock |

All the other screens (rates, fuel, PC and so on) are the usual ones,
enlarged from 240 x 240 to 420 x 420 points.

## What the finger does

| Movement | What happens |
| --- | --- |
| Swipe to the left or right | The next or the previous screen |
| Tap on the weather or the power of the main screen | That screen opens, when it is switched on |
| Pull down from the upper edge | The curtain |
| Pull up from the lower edge | All the switched-on screens as tiles; tap one. Swipe for more than nine |
| Tap on a dose while the reminder of medicines is on the screen | The dose is ticked as taken, see [MEDICINES.md](MEDICINES.md#with-a-finger) |

The curtain has:

- **The brightness.** It counts until a restart; the settings keep theirs.
- **Night.** Switches the night mode on or off until the night mode of the
  settings changes the next time.
- **Screens.** Holds the screen: they no longer change by themselves. Tap
  again, and they turn as before.
- **Timer.** Starts 10 minutes; a tap on a running timer stops it.
- **Wi-Fi, the data and the battery.** Tap the battery for its window: the
  charge of the last 24 hours, the voltage, how long there has been no
  power, and about how much time is left.

A window closes with a swipe up, with a tap beside it, or by itself after
10 seconds.

**An alert always comes first.** It closes every window at once, and none
opens until it is over. Without an alert its state stays on the line at the
bottom of the windows.

## The battery

The panel works the same way on the battery: it does not sleep, and the
alerts are checked as often as always. The power chip does not measure the
current, so the time left is worked out from how fast the charge falls. It
appears after 10 minutes and a fall of 3 percent. The charge of the last 24
hours is kept only in memory: a restart begins it again.

## Care for the screen

Points of an AMOLED that shine for long get weaker. So the background is
black, the whole picture moves by a few points every minute, an alert
colours the whole screen for one minute only, and the night clock is dim.

An alert is bright for its first five minutes, and again for five minutes
after a new kind of threat or a touch. Then the light goes down slowly to
35 % at most, at night to the light of the night mode, but never below 10 %:
the alert can always be read. Its edge becomes a thin line, and the title has
no coloured field any more.

While the panel cannot find out if there is an alert (no connection), the
light is the usual one of this hour, at least 10 %. The other panels are
brighter then.

Also against wear:

- The flip clock has nearly black cards and soft white numbers.
- The night clock stands at another place every minute.
- When nobody touches the glass and the same screen stays for 30 minutes, the
  light goes down by a third. A touch, another screen or a message brings it
  back. An alert is not affected.
- The line "no alert" gets dim after five minutes without news.
- The sign of the line "no alert" is then only a thin circle. The seconds of the
  main screen are a small mark on a faint line, and the bands of the power cuts
  have a dark middle with coloured edges.
- With the night brightness 0 % the screen is off at night. An alert switches
  it on.

## How it works

- `src/FrameCanvas.cpp` keeps a picture of the whole glass in the external
  memory. Only the rows that changed go to the screen.
- `src/PanelCo5300.h` starts the panel. The usual screens are drawn into a
  small picture, and `src/MiniEnlarge.h` enlarges it.
- `src/MiniGlass.cpp` puts the layers together: the screen, its small
  movement, and the window above.
- `src/MiniSquare.cpp` draws the screens, `src/MiniCurtain.cpp` the windows.
  `src/MiniSquareView.h` and `src/MiniGlassMenuView.h` give them the data
  and the words.
- `src/MiniGlassMenu.h` has the rules of the windows, `src/MiniGesture.h`
  those of the gestures. Neither needs a board, so they are easy to test.
- `src/AmoledInput.cpp` reads the touch and the battery in a small task of
  its own, also while the panel waits for a server.
- `src/MiniOutline.cpp` draws letters in any size from their outlines:
  `python3 tools/make_outline_font.py`. The map of this size:
  `python3 tools/make_alert_map.py --width 452 --out src/MiniSquareMapShapes.h`.

Build flags: `USP_FRAME_CANVAS=1` (the picture in memory) and
`USP_SQUARE_SCREEN=1` (these screens). Other boards do not have the second.

## Build and test

    pio run -e usp_mini_amoled216
    python3 tests/test_square_screens.py --arduinojson /tmp/aj743

The second command draws every case of `tests/screen_cases.cpp` on this
glass, moves a finger (`tests/square_checks.h`), checks that an alert takes
over every screen and window, and compares the pictures with
`tests/square_screens/`.

## Open until a board is here

- The first start, the partition table and the way back to the maker's
  firmware.
- Colours, the direction of the picture and of the touch, the size of the
  round corners.
- The speed of the curtain. It waits while the panel waits for a server:
  up to a few seconds.
- The battery values and the time left.
- 24 hours of work without a restart, also through an alert.
