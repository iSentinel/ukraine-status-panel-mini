# Own screens

You can build up to two screens of your own from ready-made rows, without
writing any code. They take turns with the other screens.

## How to build one

On the settings page open **Screens** and find the card **Own screens**:

1. Choose screen 1 or 2 and give it a name. The name is the title on the
   panel; it may stay empty.
2. Press **Add a row**. Choose what the row shows, its size and its colour.
   Type a text to stand before the value, for example "Outside".
3. Add more rows, up to six. The arrows change their order, the cross
   removes a row. The picture under the rows shows about how the panel will
   look; its values are examples.
4. Switch the screen on in the list at the top of the tab, put it where you
   want it with the arrows, and press **Save settings**.

A row can show:

| Row | Shows |
| --- | --- |
| Clock | hours and minutes; alone in a row and large, it fills the width |
| Date | the week day and the date, in the format of the Clock tab |
| Temperature outside | the temperature of the weather place (Weather tab) |
| Text | your text |
| Days to a date | how many days are left, "today", or how many days ago it was |
| Home server, value 1 to 4 | a value sent to the panel by a home server ([LOCAL_API.md](LOCAL_API.md)); without a text of yours it has its own name |
| Wi-Fi signal | the signal in dBm, yellow when it is weak (below -80); "none" without a connection |
| Age of the alert, weather or Shelly data | how long ago the last good answer came: "just now" below a minute, then for example "5 min" |

An age tells at a glance whether the panel still gets its data:

- "not yet": no good answer since the panel started;
- "off": the source is switched off, or no screen of the rotation uses it.
  These rows ask no server: the weather comes only when the weather screen or
  a row "Temperature outside" is on, the Shelly data only when something else
  uses the meter;
- yellow: the last request failed, or the data is too old to use.

A value the panel does not know, or an old one, is grey; an unknown one is
a dash.

To see only your screen, choose it as the **Pinned screen**.

## Limits

- The bottom of the screen is always kept for the alert line. During an
  alert everything works as on the other screens: the priority alert screen
  covers yours, or yours takes the colour or the frame of the alert.
- The rows must fit between the title and the alert line. The page says so
  when they do not, and does not save such a screen.
- One screen takes 128 bytes of text in all, one row 48 (a Cyrillic letter
  takes two). The sign `|` cannot be used.
- A row that is too wide gets smaller letters. At the end its text is cut,
  never the value.
- The rows are drawn again once a minute, and at once when new values or
  other weather come.

## In the settings file

```json
"miniOwn": [
  {"on": true, "at": 1, "layout": "Home|c30|d11|w20Outside|n1420270101New Year"},
  {"on": false, "at": 17, "layout": ""}
]
```

There are always two of them. `at` is the place in the list of all 18
screens, from 0. When the copy also has `miniScreenList`, that list says
which screens are on and where they stand
([SCREEN_ORDER.md](SCREEN_ORDER.md)). `layout` is the name and the rows, separated by `|`. A row
is a letter for what it shows, a digit for the size (1 to 3), a digit for
the colour (0 usual, 1 blue, 2 grey, 3 green, 4 yellow, 5 red) and the text.
The letters are `t` text, `c` clock, `d` date, `w` temperature, `1` to `4` a
home server value, `n` days to a date with the date as YYYYMMDD after
the colour, `r` the Wi-Fi signal, and `A`, `W`, `S` the age of the alert,
weather and Shelly data. The list is taken as a whole or refused.

Older firmware ignores `miniOwn`, so going back is safe; your screens are
gone after its next save. Keep a copy of the settings (**Export**) first.

The rows `r`, `A`, `W` and `S` came after 0.7.0. Firmware 0.7.0 and older that
has own screens does not know them and refuses the whole list: both own
screens are empty there, also one without such a row. All other settings
stay. The saved list is kept until the first save in that firmware: after an
update before it both screens are back. An import of such a file there is
refused with "Invalid own screens".

The rules are in `src/MiniOwnScreen.h`, their tests in
`tests/test_own_screen.cpp`, the pictures `own-*` in `tests/screens` and
`tests/own_screens.cjs` (the settings page).
