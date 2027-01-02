# USP Hub at home

[USP Hub](https://github.com/iSentinel/ukraine-status-panel-hub) is an optional
program on a computer at home. It can load weather, air quality, bank rates and the
outage schedule once and give them to all panels. Every panel build can use it.

**Without the Hub nothing changes.** The setting is empty at first, and a panel
with a Hub goes on by itself when the Hub is off.

## How to turn it on

The page of the Hub does it for all panels: **Setup**, **Connect all panels**.
Or on the page of the panel: tab **WiFi**, card **USP Hub**, the address and port
of the Hub, such as `192.168.1.10:8080`. An empty field turns it off. In the
settings file it is `"hub"`.

## What the panel does with it

1. For weather, air quality, rates and the schedule (also its backup source) it
   asks `http://HUB/load/` and the usual address without `https://`. There is no
   encryption, so the request needs far less memory and time.
2. The answer is read and checked as one from the source itself: size, form, the
   age that stands in it. An answer that does not say its age is refused.
3. Without a good answer the panel asks the source itself at once, as before.
   When the Hub did not work at all, the panel leaves it alone for 5 minutes. HTTP
   503 only means that the Hub has nothing fresh now.

An answer of the Hub says how old it is, counted from the source, not from the
moment the Hub got it (`Age`). The panel refuses one older than 2 minutes for the
schedule, 10 minutes for its backup, the weather and the file with the monobank
rates, and an hour for the other rates and the air quality.

**Alerts, targets, the alert map and new firmware never come this way.** The panel
always asks for them itself. The own alert server
([ALERT_RELAY.md](ALERT_RELAY.md)), which the Hub can be too, is another setting
and only adds alerts.

## Limits

- Connecting takes at most 0.5 s and the answer 1.5 s. This time is taken from
  the request to the source that may follow, so both together take no longer than
  one request did, and the next alert check is not late.
- When an answer of the Hub breaks off in the middle, the next request comes after
  the usual pause.
- Only an IPv4 address with a port is accepted. Fix it in the router.
- No key and no password goes to the Hub: these sources need none. The address of
  the weather holds the place of your home.
- A device in the home network could change the weather or the schedule on the way.

`/api/status` has `miniHubAnswers` and `miniHubPaused` while an address is set.
The code: `src/MiniHub.h` and `fetchFromHub()` in `src/MiniClient.cpp`. Tests:
`tests/test_hub.cpp`, `tests/test_fetch_body.py`, `tests/hub_settings.cjs`.
