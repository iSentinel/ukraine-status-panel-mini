# Energy saving

Settings page, **Brightness** tab, **Energy saving**. Off in a new panel and
after an update.

## When it works

| Choice | The panel saves |
| --- | --- |
| Save at night | in the hours of the night mode (the card above). The night mode must be on |
| Save when the UPS battery is low | from the moment the charge falls below the chosen percent (5 to 90) until it is 5 percent above it |

The panel cannot measure the battery itself. The charge is the first value
of the "Home server" screen with the layout `battery`
([LOCAL_API.md](LOCAL_API.md), "A UPS or a power station"). That screen has
to be switched on. `tools/ups_to_panel.py` or Home Assistant sends the values.

A charge that is not known never starts the saving. When the values stop
coming or are older than their `ttl`, a saving that is on stays on for ten
more minutes, then the panel works as usual. To save longer without news,
send a larger `ttl`.

## What changes

| | At night | Low battery |
| --- | --- | --- |
| Seconds of the clock | not shown | not shown |
| Weather | every 30 minutes, not 15 | every 30 minutes |
| Crypto prices | every 10 minutes, not 5 | every 10 minutes |
| Backlight | the night brightness, as before | not above the chosen percent (0: off) |

Everything else stays: the alert checks and their targets, the alert map,
the outage schedule, the voltage, SvitloBot, MQTT and the web page.

**Alerts come first.** During an alert and its test, and while the state of
the alert is not known (for example without the Internet), the brightness is
the usual one and the clock has its seconds, exactly as without saving.
So a panel whose router is off does not get darker.

## How much it saves

Not measured yet. The backlight is expected to matter most: a lower
brightness is the useful part. Fewer downloads change little, because the
alert checks go on every 10 seconds and keep the Wi-Fi in use.

## Settings and status

| Key in `clock` | Value |
| --- | --- |
| `miniSaveNight` | `true` or `false` |
| `miniSaveBattery` | 0 (off) or 5 to 90, percent |
| `miniSaveLevel` | 0 to 100, percent |

Older firmware ignores these keys. `/api/status` tells the state in
`miniSaving` and `miniSavingCharge`. A build with `-D USP_MINI_SAVING=0` has
none of this.

The rules are in `src/MiniSaving.h`; `tests/test_saving.cpp` checks them.
