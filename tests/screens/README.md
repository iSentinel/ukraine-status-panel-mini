# Reference pictures of the screens

`tests/test_screens.py` draws every case of `tests/screen_cases.cpp` with
the real screen code of the firmware and compares the picture point by
point with `<case>.png` here. Each picture is 240 x 240 points, the size of
the panel.

```
python3 tests/test_screens.py --arduinojson <folder with ArduinoJson.h 7.4.3>
python3 tests/test_screens.py --arduinojson <folder> clock-uk setup-qr   # some cases only
python3 tests/test_screens.py --help
```

## What a case is

A case is a screen with its settings and its data. All cases happen on
Wednesday 16.12.2026 at 14:25 in Kyiv (one case at 01:30, in the
curfew). The data of the services is made up in
`tests/host_screen/fake_world.cpp` (weather of Kyiv and of a second place,
bank and NBU rates, coin and fuel prices, the outage plan of group 1.1,
the voltage of a Shelly meter); a case changes only what it is about.

Each panel screen is drawn as on the panel: at 14:25:00 and again at
14:26:01, when only the changed parts are drawn. The second picture is
compared. Then the whole screen is drawn again at the same moment, and it
must give the same picture: otherwise a part drawn again left something
old on the screen or missed a change.

A case also fails when it draws outside the screen. A run of all cases
lets an air alert begin and end over each panel screen: the alert must take
the whole screen at once and leave nothing behind. It also shows the alert
as a frame only, over each of them, and changes the values: the frame at the
edge of the screen must stay whole.

Updates that come every second or two must not blink: no point may show for
a moment a colour that is neither its old nor its new one. The run checks
this for the alert timer, the seconds of the clocks, the timer, the voltage
and the PC readings (`checkSmoothUpdates()`). New text has to cover the old
one, with only the place beside it cleared (`smoothRow()` in
`src/MiniSmoothText.h`).

The start-up, Wi-Fi setup and fault screens (`src/Gfx.cpp`) are drawn
once each. They show a fixed version (0.9.0), so a new release does not
change the pictures.

## When a test fails

The log names the case, how many points differ and where. The pictures
are kept in a folder that the log names:

- `<case>.png`: the screen as drawn now;
- `<case>.diff.png`: the reference, darker, with the different points in
  magenta;
- `<case>.repaint.png`: the screen drawn again whole, when that differs.

When the change is wanted, run with `--update`, look at the new pictures
here and commit them with the change. GitHub shows the old and the new
picture side by side in the pull request. `--update` also deletes the
pictures of cases that no longer exist.

## Adding a case

A new screen, layout or setting that changes a screen gets its case in
`tests/screen_cases.cpp` (a name, the settings and the data) and its
picture here, in the same pull request. Look at the new picture before
committing it: the test only knows that a picture stays the same, not
that it is right.

To look at a case with running time, open it in the simulator
([docs/SCREEN_SIMULATOR.md](../../docs/SCREEN_SIMULATOR.md)).

## What the pictures do not show

The pictures come from a stand-in of the panel's graphics library
(`tests/host_screen/Arduino_GFX_Library.h`), not from the panel:

- points, rectangles, straight lines, the classic font and the smooth
  fonts are drawn as on the panel;
- circles, rounded corners, slanted lines and triangles are drawn by
  simpler rules, so single points at their edges may differ from the
  panel;
- the colour order, the inversion and the rotation of the panel are not
  in the pictures (the colour gains of the Display tab are);
- the brightness, the speed of drawing and anything the panel's glass
  does are not tested.

So a change of the screens is still checked on a panel before a release.
