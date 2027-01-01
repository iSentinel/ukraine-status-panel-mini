# Moving weather picture

The picture on the weather screens can move.

| Weather | What moves |
| --- | --- |
| Clear | the long and the short rays of the sun take turns |
| Cloudy | the cloud drifts to the left and back |
| Fog | the two lines slide |
| Drizzle, rain | the drops fall, in rain longer and faster |
| Snow | flakes fall out of a cloud (the still picture is one large snowflake) |
| Thunderstorm | the lightning flashes, at most three times in a second |

## Switch it on

Open the settings page, tab **Weather**, card **Weather screen**, tick
**Moving weather picture**, then save. A new panel and a panel after an update
have the still picture.

It works on the screen of each city and on the screen with two cities. The
small picture in the date line of the clock does not move.

## When it stands still

- during an alert and the test alert, also when only the frame of the screen
  has the colour of the alert;
- while the panel saves energy ([ENERGY_SAVING.md](ENERGY_SAVING.md));
- while the weather is old or unknown;
- for a moment before each alert check, so the check is never late because of
  the picture.

## For developers

The setting is `clock.miniWeatherMotion`, `true` or `false`. An older firmware
ignores it. It asks for nothing from the network.

`src/MiniWeatherMotion.h` works out the picture of 40 x 40 points row by row,
`MiniMode::drawWeatherMotion()` sends the rows to the screen. There is no
picture in memory: one row takes 80 bytes of the stack. A step lasts 120 ms,
after 48 steps the movement starts again. Nothing waits for a step: a busy
panel leaves some out. Tests: `tests/test_weather_motion.cpp` (the movement),
`checkWeatherMotion()` in `tests/screen_cases.cpp` (where and when it moves)
and the `weather-moving` cases there (pictures).
