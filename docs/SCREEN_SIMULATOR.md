# Screen simulator: the panel's screen without a panel

The simulator shows the panel's screen in a browser, next to the settings
page. The screen is drawn by the screen code of the firmware
(`src/MiniMode.cpp`, `src/Gfx.cpp` and the fonts), built for the computer.
The time, the alerts and the data of the services are made up. Nothing is
sent to a panel or to the internet.

## Start

You need Python 3.8+, `g++`, loguru and the one-file ArduinoJson 7.4.3:

```
pip install loguru
mkdir -p /tmp/arduinojson
curl -sSfL -o /tmp/arduinojson/ArduinoJson.h https://github.com/bblanchon/ArduinoJson/releases/download/v7.4.3/ArduinoJson-v7.4.3.h
python3 tools/mock_panel.py --screen --arduinojson /tmp/arduinojson
```

Then open <http://localhost:8080/sim>. The build takes about ten seconds.
`--arduinojson` is not needed when the firmware was built with PlatformIO
in this folder, or when the `ARDUINOJSON` environment variable names the
folder.

## What you can do

- **Scene**: start from any case of the picture test
  (`tests/screen_cases.cpp`): a screen with its settings and data.
- **Settings page** (on the right): saved settings change the screen, and
  so do "Show now" and the test alert.
- **Time**: pause, run 10 or 60 times faster, or set a date, for example
  31 December 23:59.
- **Air alert**: begin and end an alert, with the kinds of targets. The
  yellow level exists only for regions, not for Kyiv.
- **Connection**: switch off the Wi-Fi or the answers of the services.
- **Message**: show a text, as `/api/notify` does.
- **Save the picture**: a PNG of 240 x 240 points. A click on the screen
  makes it larger.

A new scene brings its own settings. Settings are lost when the script
stops.

## Without a browser

```
python3 tools/screen_sim.py --scenes
python3 tools/screen_sim.py --arduinojson /tmp/arduinojson --out alert.png "scene clock-uk" "alert active 4" "run 1000"
```

Time moves only with `run <ms>`, so the same commands always give the same
picture. All commands are listed at the top of
`tests/host_screen/live_panel.cpp`. While `mock_panel.py --screen` runs,
it takes them too:

```
curl -d "alert active 1" http://localhost:8080/sim/command
curl -o screen.png http://localhost:8080/sim/screen.png
```

## How it is built

There is one copy of everything: the simulator runs the screen program of
`tests/test_screens.py` in its live mode, with the same stand-in display
and made-up services (`tests/host_screen/`). A new case is at once a new
scene. `tests/test_screen_sim.py` checks that every scene starts as its
reference picture.

## What it does not show

A picture here is not a check on a panel:

- the limits in [tests/screens/README.md](../tests/screens/README.md)
  apply: colours of the glass, brightness, rotation and the speed of
  drawing are not shown, and round shapes may differ by single points;
- memory, the network, TLS and the timing of alert checks are not
  simulated: an alert here comes at once;
- only the features of the Ultra build are on, and only a screen of
  240 x 240 points, the size of every supported board;
- the start-up, Wi-Fi setup and fault screens are only in the picture
  test;
- most values in the "Status" tab stay made up.
