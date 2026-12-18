# Local API of the panel

The panel answers plain HTTP requests in the home network. With them a
smart home (Home Assistant, Node-RED) or a script can read the panel state
and show something on the screen. Nothing here leaves the home network.

If a web password is set, every request needs it (HTTP Digest, user name
`admin`). With curl add `--digest -u admin:PASSWORD`.

## Read the state

```
curl http://PANEL/api/status
```

Returns JSON. Useful fields:

| Field | Meaning |
|---|---|
| `miniAlert` | alert state of the chosen region |
| `miniAlertsToday`, `miniAlertsTodaySec` | how many alerts started today and how long they lasted in total, in seconds |
| `miniNearestKind`, `miniNearestKm`, `miniNearestSide`, `miniNearestApproaching` | the nearest target NEPTUN tracks at a known point, during an alert of a chosen region: its kind (1 drone, 2 cruise missile, 4 ballistic missile, 8 MiG-31K, 32 guided bomb, 16 other), the distance from the weather place in km (about right, not exact), the side of the horizon it is on (0 north, then clockwise: 1 north-east ... 7 north-west) and `true` when its course leads towards the place. All four are left out while no target is known within 300 km |
| `miniPowerState` | power by the outage schedule, as a number code |
| `miniPowerEmergency` | `true` while emergency outages are on and the schedule does not apply |
| `miniSvitlobot` | `off`, `waiting`, `power on` or `power off` |
| `miniMainsMinutes`, `miniMainsExact` | how long the power has been on or off, in minutes; `miniMainsExact` is `false` when the panel started later than the change, so the real time is longer |
| `miniAirIndex`, `miniAirPm25` | air quality of the weather place, when "Show the air quality" is on: the European air quality index (0 is clean air; 20, 40, 60, 80 and 100 start the next worse step) and the fine dust PM2.5 in µg/m³. Both are left out while the panel has no fresh values |
| `miniAirError` | `disabled` when the air quality is off, empty after a good answer, otherwise a short reason (`no air index`: the answer has no index; `air values all zero`: the service sent zeros, which mean "no data") |
| `miniAirHttp`, `miniAirTls`, `miniAirBytes`, `miniAirMs`, `miniAirHandshakeMs` | the last air quality request: HTTP code, TLS error code, size of the answer in bytes, time taken and time of the secure connection setup, in milliseconds |
| `miniAirTime` | the hour the last air quality answer was about, as the service wrote it (`2026-12-15T13:00`, UTC), also when its values were refused; empty before the first answer |
| `miniFuelError`, `miniFuelHttp` | fuel prices (`docs/FUEL_PRICES.md`): `disabled` while the Fuel screen is off, empty after a good answer, otherwise a short reason; and the HTTP code of the last request. A build without the fuel screen sends neither |
| `miniFuelTime`, `miniFuelChains` | when the prices on the panel were collected (Unix time, seconds) and how many chains the file has. Left out while the panel has no prices |
| `miniFuelPrices` | the prices themselves, for the generator cost on the web page: `{"wog":{"old":false,"a95":8190,"dp":9490,"lpg":5990}}`, whole kopecks per litre. A chain older than a week is left out, `old` is true after 36 hours (by the panel's clock), a fuel without a price is left out. Left out while the panel has no prices |
| `miniSportsError`, `miniSportsHttp` | Formula 1 calendar (`docs/SPORTS.md`): `disabled` while the Formula 1 screen is off, empty after a good answer, otherwise a short reason (`invalid sports data`: the file was refused); and the HTTP code of the last request. A build without the screen sends neither |
| `miniSportsCustom` | Only in a device-check build with its own calendar address or wait (`docs/SPORTS.md`): the text `USP-SPORTS-CUSTOM-BUILD`; with it `miniSportsTries` (calendar requests ended so far, good or not, a request refused by the memory check included; switching the screen off does not reset it) and `miniSportsSinceSec` (seconds since the last one ended; left out before the first, and wraps after about 49 days of uptime) and `miniSportsTrust` (certificates of the next request on the ESP8266: `x1` or `full`). A published build never sends them |
| `miniSportsTime`, `miniSportsWeekends` | when the calendar on the panel was collected (Unix time, seconds) and how many race weekends it has (0 to 2). Left out while the panel has no calendar |
| `miniWeather2City`, `miniWeather2Fresh`, `miniWeather2Error`, `miniWeather2Status`, `miniWeather2ElapsedMs`, `miniWeather2Requests` | the second weather place, sent only when one is set: its name, `true` while its forecast is fresh (younger than 45 minutes), the reason of the last failure (empty after a good answer, `disabled` while its screen is off, `no memory` while the panel has no memory for it), the HTTP code and the time of the last request in milliseconds, and how many requests for it started since the panel started (it does not grow during an alert) |
| `mqtt`, `mqttError`, `mqttConnects`, `mqttSent`, `mqttAgeSec`, `mqttOpenMaxMs` | the MQTT report (`docs/MQTT_HOME_ASSISTANT.md`): `off`, `waiting`, `connecting` or `online`; the last problem (empty when none); accepted connections and messages sent since the panel started; seconds since the last message (`-1`: none yet); the longest a connection attempt took, in milliseconds. A build without MQTT sends none of them |
| `heap`, `lowHeap` | free memory now and the lowest since start |
| `wifiLog` | the last 32 Wi-Fi events, oldest first, kept across restarts (not across a power cut): joins, disconnect reasons, setup mode and its channel, planned restarts; ESP8266 builds only. One short line each, for example `b3 +12s disc 4`. See [WIFI_LOG.md](WIFI_LOG.md) |

## Show a screen now

```
curl -X POST http://PANEL/api/screen -d page=weather
```

`page` is one of `time`, `world`, `weather`, `weather2`, `power`, `voltage`,
`currency`, `crypto`, `svitlobot`, `fuel`, `sports`. The screen is shown for one full turn, then the usual
rotation goes on. A screen that is switched off in the settings is not shown.

## Test the alert screen

```
curl -X POST http://PANEL/api/screen -d test=alert -d sec=10
```

Shows the alert screen with the note "TEST, NOT AN ALERT" for `sec`
seconds (3 to 60, 10 when left out). A real alert replaces the test at once.

## Show a message

```
curl -X POST http://PANEL/api/notify --data-urlencode "text=Пральна машина закінчила" -d sec=15
```

Shows the text on the whole screen for `sec` seconds (3 to 60, 10 when left
out). The text is 1 to 96 bytes (about 48 Cyrillic or 96 Latin letters)
without line breaks; long text is wrapped to at most four lines. An alert
removes the message at once.

Home Assistant example (`configuration.yaml`):

```yaml
rest_command:
  panel_notify:
    url: "http://PANEL/api/notify"
    method: post
    content_type: "application/x-www-form-urlencoded"
    payload: "text={{ text | urlencode }}&sec=15"
```

## Try the web page without a panel

```
python3 tools/mock_panel.py --port 8080
```

Opens the settings page of the panel on the computer with made-up data.
Requests to `/api/screen` and `/api/notify` are only written to the log.
Add `--alert` to see the page during an alert, `--help` for all options.
