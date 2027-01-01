# User-defined rotation on USP Mini

Open Screens, move a row with the up or down button, then use Save
settings. Reset order restores the default sequence in the form. Save
to apply it. The reset does not change which screens are enabled or how
many seconds each stays on screen.

The default sequence is Clock, World clock, Weather, Weather of the second place,
Power, Currency, Crypto,
the optional active alert, Shelly voltage, SvitloBot status, Fuel
prices, Diagnostics, Formula 1, Home server values, PC sensors and the
Alert map.
Use the two rate links to edit their selections in Rates. The separate
Rates save updates the rate configuration and screen bits only. Use
the regular Save settings button for changes to the order.

Disabled screens keep their positions. Screens unavailable on a board
are hidden. The ordinary alert slot appears in the editor only when
alerts and rotation for alerts are enabled and priority is off. At run
time it joins the rotation only while an alert is active. Priority
alerts still take over immediately. If no normal page can be displayed,
the clock is used.

## Own time, pinned screen and events

These wishes are on the same Screens tab. All of them are off in a new
panel, and the rotation then works as before.

- **Own time.** The number beside a screen is its time in seconds, 5 to
  300. An empty field means the common "Seconds per screen". Values of the
  home server screen that bring their own `sec` keep it.
- **Pinned screen.** This screen stays. A touch, "show now" or an event
  shows another screen for one turn, then the pinned one is back. A long
  touch goes back at once. While the pinned screen cannot be shown (it is
  switched off or has no data to show), the usual rotation runs.
- **Events.** A screen is shown for one turn when something happens:
  - 30 and 10 minutes before an outage of the schedule, also a possible
    one: the Power screen;
  - the mains went off or came back: the SvitloBot screen, else the
    Voltage screen, else the Power screen. The panel learns this from the
    Shelly or from the home device that SvitloBot checks, so the panel
    itself must run from a UPS. A change is believed only after the usual
    checks (2 minutes for the Shelly without SvitloBot reports).

  The screen must be switched on in the list. Pin the clock and switch on
  the events to see the clock all day and the Power screen only when it
  matters.

What comes first, from the top:

1. the priority alert screen, then the test alert;
2. a screen message;
3. the priority PC screen (AIDA64), while its readings are fresh;
4. a screen asked for by a touch or on the web page;
5. an event;
6. the pinned screen;
7. the rotation.

With the alert as a screen of the rotation instead of the priority one,
nothing is pinned while the alert is on, so its screen always gets its
turn. Events wait while any alert is on. An event that could not be shown
for five minutes is dropped, only the newest one is kept, and there is at
least a minute between two events or after a screen the owner asked for.

The setting is `clock.miniRotation`:

```json
{"sec": [0, 40, 0, 60], "pin": 0, "events": 3}
```

`sec` holds the own seconds by screen ID (0: the common time; IDs left out
at the end have the common time), `pin` the ID of the pinned screen or -1,
`events` the sum of 1 (outage) and 2 (mains). The object is taken as a
whole or refused. Older firmware ignores it, so going back to an older
version is safe; the wishes are then gone after its next save.

The rules are in `src/MiniRotation.h` and `src/MiniScreenEvents.h`, their
tests in `tests/test_screen_plan.cpp`, `tests/screen_cases.cpp`
(`checkEvents()`) and `tests/screen_plan.cjs`.

## How it is saved

The setting `clock.miniScreenList` is one text with the names of all
screens, first to last:

```json
"miniScreenList": "time:20,world,weather,-weather2,power:60,alert,-fuel"
```

- `-` before a name: the screen is off. It keeps its place.
- `:20` after a name: its own time in seconds, 5 to 300. Without it the
  screen has the common time.
- The names are the ones of "show now" (`POST /api/screen`), and `alert`
  for the alert screen of the rotation. `alert` and `aida64` only have a
  place here: other settings switch them on.
- A screen that is not named is off and goes to the end; `world` goes right
  after `time`, and `weather2` right after `weather`.
- A name the firmware does not know is left out, so settings of a newer
  firmware can be loaded. A screen named twice, a wrong number, an empty
  name or a text without any known screen is refused.
- With every screen off, the clock stays on.
  One own screen is enough, if it is built: `miniScreens` is then 0, and
  firmware 0.7.0 and older shows the clock beside it.

There is room for 32 screens; 18 exist now.

## The older settings

The panel also writes the settings of firmware 0.7.0 and older, so a panel
that goes back to an older version keeps its screens:

| Setting | What it holds |
| --- | --- |
| `clock.miniScreens` | The screens 0 to 15 that are on, one bit for each |
| `clock.miniScreenOrder` | The order of the screens 0 to 15, as numbers |
| `clock.miniRotation.sec` | Own seconds of the screens by number |
| `clock.miniOwn[].on`, `.at` | The two own screens: on, and the place among the 18 |

They can still be changed one at a time without the list; the settings page
does this. When a request or a settings copy has `miniScreenList` too, the
list counts. So whoever edits a settings copy by hand must change the list,
or remove it and change the older settings. Firmware that does not know the
list drops it with its next save; after an update the panel reads the older
settings again.

The optional clock.miniScreenOrder array is a permutation of
[0, 11, 1, 10, 3, 5, 6, 7, 4, 8, 9, 13, 12, 15, 2, 14]. IDs are bit positions, including 7
for the temporary alert slot, 9 for the fuel screen, 10 for the weather
screen of the second place, 11 for the world clock screen, 12 for the
Formula 1 screen, 13 for the diagnostics screen and 15 for the home server
screen. ID 2 is the PC sensors screen (AIDA64) and ID 14 the alert map
(`docs/ALERT_MAP.md`).
The order is independent of clock.miniScreens. Older settings start in
the new default order. An array saved by older firmware, or by a test
build that had only some of the newer screens, is accepted too: it must
hold the first eight screens and may lack any of the newer ones, which
are put in like this (table `kAddedScreens` in `src/MiniScreenOrder.h`):
the fuel screen goes to the end, the second weather screen right after
the weather screen, the world clock screen right after the clock screen,
then the diagnostics, Formula 1, home server, PC sensors and alert map
screens go to the end. A firmware from before one of these screens does
not know its number: it refuses such an order and uses its default one.
A partial edit without the field preserves the current order.
Malformed orders are rejected on Web save and import. The two screens the
owner builds ([OWN_SCREENS.md](OWN_SCREENS.md)) have the numbers 16 and 17,
which older firmware refuses in this list; `clock.miniOwn` keeps their
places. Changing the order restarts at the first enabled
screen. The touch actions Next and First use this same sequence.

## Verification

Host tests exercise every permutation, JSON conversion, malformed
orders, touch, priority and changes to the transient alert. The offline
Chromium test exercises mobile and desktop layouts, reordering across
hidden slots, restoring defaults, rates-only saves and reload. A physical
power-cycle test is still pending. Do not combine observations from
different firmware versions into one soak.
