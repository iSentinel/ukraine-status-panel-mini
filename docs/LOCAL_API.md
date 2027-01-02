# Local API of the panel

The panel answers plain HTTP requests in the home network. With them a
smart home (Home Assistant, Node-RED) or a script can read the panel state
and show something on the screen. Nothing here leaves the home network.

The same requests for programs, in the OpenAPI format:
[openapi.yaml](openapi.yaml). It lists every address with its main fields,
limits and answers; a test compares the addresses, their size limits and
the screen names with the firmware.

If a web password is set, every request needs it (HTTP Digest, user name
`admin`). With curl add `--digest -u admin:PASSWORD`.

## What the panel can do

```
curl http://PANEL/api/info
```

```json
{"api":1,"id":"usp-ultra-4d5e6f","board":"esp8266","variant":"esp8266",
 "version":"0.7.1","build":"1a2b3c4d5e6f","display":{"w":240,"h":240,"shape":"square"},
 "features":["weather","weather2","air","power","fuel"],
 "screens":["time","weather","power","fuel","weather2"],
 "limits":{"message":512,"values":512,"events":512}}
```

One request after connecting is enough: the answer changes only with a
restart. `id` names this very panel and stays when the panel is renamed.
`features` are the functions of this build, `screens` the names that
`/api/screen` takes, `limits` the largest request bodies in bytes (0: this
build cannot do it). Pass over names you do not know. `api` grows only when
a program written for the number before would no longer work.

The names of the features: `python3 tools/build_custom.py --list`.
`weather`, `weather2` and `air` are in every build. Firmware up to 0.7.0
does not have this address.

## When a request is refused

The answer has an HTTP code from 400 on and a JSON text:

```json
{"ok":false,"code":"invalid","error":"unknown page"}
```

`error` is the reason for people, its words may change. `code` is for
programs:

| `code` | HTTP | Meaning |
|---|---|---|
| `invalid` | 400, 403, 404, 409, 415, 501 | something in the request is wrong; the same request will not work. 403: a request from a foreign web page, or a copy with passwords while no web password is set. 404: there is no such address, dose, report or saved file. 409 only from `/api/meds`: the dose is not due and cannot be put off |
| `off` | 409 | the screen it needs is switched off in the settings |
| `repeat` | 409 | the same message came less than 5 minutes ago |
| `full` | 409 | too many messages wait already |
| `large` | 413, 431 | the request is too long |
| `save` | 500, 503 | the panel could not save or delete the data |
| `memory` | 503 | not enough free memory now; try again a little later |
| `time` | 408, 503 | it took too long, or the panel does not know the time yet (`/api/meds`); try again |

Only the missing web password (401) and the firmware upload (`/update`) are
answered with plain text, without `code`. Firmware up to 0.7.0 also sends
plain text with 403 and 404, and with 400 when a request has no text.

## Read the state

```
curl http://PANEL/api/status
```

Returns JSON. Useful fields:

| Field | Meaning |
|---|---|
| `miniAlert` | alert state of the chosen region |
| `miniNews` | `true` after an update until the card "What is new" on the settings page is closed. Its button sends `POST /api/news/seen` |
| `miniSaving`, `miniSavingCharge` | energy saving (`docs/ENERGY_SAVING.md`): why it is on now (`off`, `night` or `battery`) and the charge of the UPS in percent, `-1` while it is not known. A build without it sends neither |
| `miniAlertsToday`, `miniAlertsTodaySec` | how many alerts started today and how long they lasted in total, in seconds |
| `uptime` | seconds since the panel started. It does not start again from 0 after 49.7 days (before 0.6.2 it did), so a smaller value than before always means a restart; `reset` says why the last one happened |
| `miniFails` | how many requests to each source brought no valid answer since the start, without the requests the panel did not send (`miniUnsent`): `{"weather":3,"fuel":1}`. Only sources that failed are listed, `{}` when none did; a count stops at 65535. Names: `weather`, `weather2`, `air`, `power`, `targets`, `map`, `currency`, `crypto`, `fuel`, `sports`, `update`, `shelly`, `svitlobot`, `backup` (the backup source of the outage schedule). Failed alert checks are `miniAlertChecks` minus `miniAlertGoodChecks` |
| `miniPauses` | the sources that do not answer now and the pause before their next request, in minutes: `{"fuel":40}`; `{}` when all of them answer. Only sources whose pause grows ([SELF_RECOVERY.md](SELF_RECOVERY.md)), with the names of `miniFails` |
| `miniUnsent` | how many requests to all these sources together the panel did not send since the start, for example for lack of memory. They say nothing about a source, so `miniFails` does not count them (up to 0.7.0 it did); stops at 65535. Alert checks are not included |
| `miniFailSteps` | at which step HTTPS requests failed since the start, all sources and the alert checks together: `{"tls":3,"refused":1}`. Each failed request is counted once, at the first step that failed: `name` (the address of the server was not found), `connection` (the server did not take the connection), `tls` (the encryption was not set up), `answer` (no answer, or one that broke off, was too old or not valid), `refused` (the server answered with an error, for example 429), `wifi` (the panel had no Wi-Fi when the request ended), `putOff` (the panel itself had no memory or no time of day, so the request was not sent or its answer could not be read; this is not a failure of the network). Steps without failures are not listed, `{}` when there were none; a count stops at 65535. Requests without HTTPS (Shelly, SvitloBot, MQTT, AIDA64) are not counted here, and neither is a whole and valid answer without the data the panel looks for: that one is only in `miniFails` |
| `miniRestart` | why the panel started, for its owner: `power`, `low-power`, `crash`, `frozen`, `button`, `settings`, `backup`, `update`, `factory`, `wifi`, `rescue-end`, `after-crash`, `wifi-stuck` (the router confirmed nothing for about 30 seconds and joining again did not work for 3 minutes, or memory ran out while the panel was off the network; ESP8266 only), or `restart` when it is not known. When the setup mode ends by itself after `crash`, `frozen` or `after-crash`, that reason stays instead of `wifi`. `reset` has the words of the chip |
| `miniAlertSkip` | the last alert check that was not sent for lack of memory, absent when there was none since the start: `at` is the panel's uptime at that moment in seconds, `stage` the memory check that refused it (`pre-trust` before the certificates are loaded, `post-trust` after), `free` and `block` the free memory and its largest piece it saw in bytes, `goodAfterMs` the time until the next good check (absent until there is one, and when the alert region changed or alerts were switched off and on before it) |
| `miniLink` | bad times: Wi-Fi was connected, but alert checks got no answer. Absent when there was none since the start. A bad time ends when no check went unanswered for 5 minutes. `state` now (`healthy`; `suspect` in a bad time; `degraded` when at least two checks went unanswered in it and the Shelly in the home network, which had answered before, failed too), `times` how many since the start and `degraded` how many of them got that far, `joins` how often the SmallTV Ultra asked for a new join because of that and the Wi-Fi library accepted it (whether the panel got its address back is in `wifiLog`): after two unanswered checks in a row, not sooner than 5 minutes after the last join of any kind, and again only when a check was answered since. For a region both alert servers have to stay silent; in the city of Kyiv, which has one server, an outage of that server costs one such join too. `joinsRefused` how often the Wi-Fi library refused, `longestMs` the longest one, and the `last` one: `at` the panel's uptime at its start in seconds, `ms` how long it took until the first answer after the last unanswered check (absent while the last check has no answer), and the unanswered requests in it: `checks` for alerts, `internet` to other servers, `home` to the Shelly. A check that was not sent for lack of memory does not count here. |
| `miniNearestKind`, `miniNearestKm`, `miniNearestSide`, `miniNearestApproaching` | the nearest target NEPTUN tracks at a known point, during an alert of a chosen region: its kind (1 drone, 2 cruise missile, 4 ballistic missile, 8 MiG-31K, 32 guided bomb, 16 other), the distance from the weather place in km (about right, not exact), the side of the horizon it is on (0 north, then clockwise: 1 north-east ... 7 north-west) and `true` when its course leads towards the place. All four are left out while no target is known within 300 km |
| `miniPowerState` | power by the outage schedule, as a number code |
| `miniPowerEmergency` | `true` while emergency outages are on and the schedule does not apply |
| `miniPowerWaiting` | `true` while the operator has not published a schedule for today and none is known from before |
| `miniPowerBackup` | `true` while the schedule comes from the backup source ([POWER_BACKUP.md](POWER_BACKUP.md)) |
| `miniPowerBackupError` | why the last request to the backup source failed; empty after a good one and before the first |
| `miniPowerBackupHttp`, `miniPowerBackupTls`, `miniPowerBackupBodyBytes`, `miniPowerBackupRx`, `miniPowerBackupElapsedMs`, `miniPowerBackupHandshakeMs` | the last request to the backup source: HTTP code (206 is good), TLS error code, bytes read, size of the TLS buffer, time taken and time of the secure connection setup, in milliseconds |
| `miniSvitlobot` | `off`, `waiting`, `power on` or `power off` |
| `miniMainsMinutes`, `miniMainsExact` | how long the power has been on or off, in minutes; `miniMainsExact` is `false` when the panel started later than the change, so the real time is longer |
| `miniAirIndex`, `miniAirPm25` | air quality of the weather place, when "Show the air quality" is on: the European air quality index (0 is clean air; 20, 40, 60, 80 and 100 start the next worse step) and the fine dust PM2.5 in µg/m³. Both are left out while the panel has no fresh values |
| `miniAirError` | `disabled` when the air quality is off, empty after a good answer, otherwise a short reason (`no air index`: the answer has no index; `air values all zero`: the service sent zeros, which mean "no data") |
| `miniAirHttp`, `miniAirTls`, `miniAirBytes`, `miniAirMs`, `miniAirHandshakeMs` | the last air quality request: HTTP code, TLS error code, size of the answer in bytes, time taken and time of the secure connection setup, in milliseconds |
| `miniAirTime` | the hour the last air quality answer was about, as the service wrote it (`2026-12-15T13:00`, UTC), also when its values were refused; empty before the first answer |
| `miniFuelError`, `miniFuelHttp` | fuel prices (`docs/FUEL_PRICES.md`): `disabled` while the Fuel screen is off, empty after a good answer, otherwise a short reason; and the HTTP code of the last request. A build without the fuel screen sends neither |
| `miniFuelAverageReceipt` | Independent average-file evidence, only on builds supporting the average row: see below |
| `miniFuelTime`, `miniFuelChains` | when the prices on the panel were collected (Unix time, seconds) and how many chains the file has. Left out while the panel has no prices |
| `miniFuelPrices` | the prices themselves, for the generator cost on the web page: `{"wog":{"old":false,"a95":8190,"dp":9490,"lpg":5990}}`, whole kopecks per litre. `old` is true after 36 hours (by the panel's clock); a chain older than a week is still sent with `old` true (earlier builds left it out), a fuel without a price is left out. Left out while the panel has no prices |
| `miniSportsError`, `miniSportsHttp` | Formula 1 calendar (`docs/SPORTS.md`): `disabled` while the Formula 1 screen is off, empty after a good answer, otherwise a short reason (`invalid sports data`: the file was refused); and the HTTP code of the last request. A build without the screen sends neither |
| `miniSportsCustom` | Only in a device-check build with its own calendar address or wait (`docs/SPORTS.md`): the text `USP-SPORTS-CUSTOM-BUILD`; with it `miniSportsTries` (calendar requests ended so far, good or not, a request refused by the memory check included; switching the screen off does not reset it) and `miniSportsSinceSec` (seconds since the last one ended; left out before the first, and wraps after about 49 days of uptime) and `miniSportsTrust` (certificates of the next request on the ESP8266: `x1` or `full`). A published build never sends them |
| `miniSportsTime`, `miniSportsWeekends` | when the calendar on the panel was collected (Unix time, seconds) and how many race weekends it has (0 to 2). Left out while the panel has no calendar |
| `miniF1TablesError`, `miniF1TablesHttp`, `miniF1TablesTime` | the same for the file with the last race result and the standings of Formula 1; `disabled` while no view that needs it is chosen |
| `miniFootballError`, `miniFootballHttp`, `miniFootballTime` | the same for the football file |
| `miniMapError`, `miniMapHttp` | the list of all regions for the alert map (`docs/ALERT_MAP.md`): `disabled` while the map screen is off, empty after a good list, otherwise a short reason (`conflicting list`: two lists with the same version did not say the same); and the HTTP code of the map's own last request (0 while the map uses the list of the alert check). A build without the map sends neither |
| `miniMapAgeSec`, `miniMapAlerts` | how old the levels of the map are, in seconds, and in how many of the 26 areas there is an alert. Left out while the panel has no list |
| `miniMapKindsError`, `miniMapKindsAgeSec` | the kinds of targets for the threat signs of the alert map: `disabled` while the signs are off, empty after a good target list, otherwise a short reason; and how old the kinds are, in seconds (left out while there are none young enough to show). A build without the map sends neither |
| `miniWeather2City`, `miniWeather2Fresh`, `miniWeather2Error`, `miniWeather2Status`, `miniWeather2ElapsedMs`, `miniWeather2Requests` | the second weather place, sent only when one is set: its name, `true` while its forecast is fresh (younger than 45 minutes), the reason of the last failure (empty after a good answer, `disabled` while its screen is off, `no memory` while the panel has no memory for it), the HTTP code and the time of the last request in milliseconds, and how many requests for it started since the panel started (it does not grow during an alert) |
| `mqtt`, `mqttError`, `mqttConnects`, `mqttSent`, `mqttAgeSec`, `mqttOpenMaxMs` | the MQTT report (`docs/MQTT_HOME_ASSISTANT.md`): `off`, `waiting`, `connecting` or `online`; the last problem (empty when none); accepted connections and messages sent since the panel started; seconds since the last message (`-1`: none yet); the longest a connection attempt took, in milliseconds. A build without MQTT sends none of them |
| `mqttListen`, `mqttHeard`, `mqttHeardAgeSec`, `mqttHeardError` | the MQTT topic of the Home server screen (`docs/MQTT_HOME_ASSISTANT.md`): `off`, `asking`, `on` or `refused`; messages that came there since the panel started; seconds since the last one (`-1`: none yet); why the last one was not taken (empty when it was). Only in builds with that topic (Ultra and Pro) |
| `mqttCommands`, `mqttCommandsHeard`, `mqttCommandsAgeSec`, `mqttCommandsError` | the same for the MQTT command topic `<topic>/set` (`docs/MQTT_HOME_ASSISTANT.md#commands-from-home-assistant`): `off` while commands are switched off, `same topic as the Home server screen` when that topic is `<topic>/set` (no commands are taken then); why the last command was not carried out. Only in Ultra and Pro builds |
| `miniTimer`, `miniTimerLeft` | the timer (`docs/TIMER.md`): `off`, `work`, `rest` (a break) or `done` (the time is up), and the seconds left of this round or break. A build without the timer sends neither |
| `noticesWaiting`, `noticesLost` | short messages that wait for their turn on the screen, and messages dropped since the start without being shown (`docs/MQTT_HOME_ASSISTANT.md#short-messages-on-the-whole-screen`). Only in builds with the MQTT topic of the Home server screen |
| `heap`, `lowHeap` | free memory now and the lowest since start |
| `wifiKeepAliveSkips` | how many keep-alive messages to the router the panel left out since it started, because the Wi-Fi library had no free buffer for them (`src/KeepAliveGuard.h`); normally 0. ESP8266 builds only |
| `wifiReordered` | how many times the panel put the reports of its radio back in order since it started: the next message had already begun before the end of the last one was handled (`src/TxOrder.h`). Each one could have stopped the panel before. Any number is fine. ESP8266 builds only |
| `wifiLostEnds` | how many times the report about the end of a message was lost since the panel started, so the panel had the message sent again (`src/TxOrder.h`). Any number is fine. ESP8266 builds only |
| `wifiLog` | the last 31 Wi-Fi events, oldest first, kept across restarts (not across a power cut): joins, disconnect reasons, setup mode and its channel, planned restarts; ESP8266 builds only. One short line each, for example `b3 +12s disc 4`. See [WIFI_LOG.md](WIFI_LOG.md) |
| `miniWifiDrops` | ESP32 boards only: losses of the home Wi-Fi since the start. Absent when there was none. `count`, `longestMs`, and the last four in `last`, the oldest first: `at` the uptime in seconds when it began, `ms` how long the panel had no address, `addressMs` the part of it after the router accepted the panel, `reason` and `lastReason` the codes of the first and the last counted disconnect (the list is in [WIFI_LOG.md](WIFI_LOG.md); 0: none was counted, the loss began with the address), `fails` the failures in it (the disconnects of the panel itself between two joins, 8 and 36, do not count), `joins` the new joins that the panel itself started, `moves` how many of them went to another saved network. During a loss no alert check can start |


### Ultra receive diagnostics (#141)

For a validation image only, build with `-DUSP_MINI_PORTAL_DIAG=1`
and the ESP8266 receive limits on. The default is off; ESP32 and normal
release images omit all of these fields. The repository's Ultra portal
diagnostic workflow builds and checks both modes without publishing images.
The extra status fields are
numeric snapshots held in RAM until reset, not logs of request content.

| Field | Meaning |
|---|---|
| `portalDiagHeaderSeq` | increments on a terminal intake with at least 2000 ms observed header time |
| `portalDiagHeaderMs`, `portalDiagHeaderAwayMs` | that intake's observed time and the time discounted by the existing busy-loop rule (ms); subtract to get counted header time |
| `portalDiagMemorySeq` | increments on a recorded memory refusal |
| `portalDiagMemoryReason` | 0 none, 1 intake allocation/admission, 2 body yielded for alert, 3 empty plain copy, 4 JSON NoMemory |
| `portalDiagMemoryBodyBytes` | valid declared request body length, or 0 if unknown |
| `portalDiagMemoryHeap`, `portalDiagMemoryBlock` | free heap and largest block at the refusal, before sending the response and freeing the request |

The same build also reports where the main loop spends its time (#307):

| Field | Meaning |
|---|---|
| `loopPasses` | passes of the main loop since boot |
| `loopWebTaken`, `loopWebAnswered` | connections the web page took from the waiting list, and complete requests it handed on to be answered, since boot. A connection that is refused, sends nothing in time or closes before its request is complete is taken and not answered; a second request on a kept connection is answered and not taken |
| `loopNetMs`, `loopWebMs`, `loopScreensMs`, `loopDownloadsMs`, `loopAida64Ms`, `loopMqttMs` | time spent in each part of the loop since boot (ms) |
| the same six names ending in `MaxMs` | the longest single run of that part since the previous status read (ms); every read starts them again |
| `loopSlowDownload` | which download ran in the longest `loopDownloadsMaxMs`, as a character code: 65 alert, 84 targets, 87 weather, 77 alert map, 76 local network, 80 other, 45 none; starts again with the `MaxMs` values |

Read the status at a fixed interval and take the differences of the sums:
passes per second and the share of each part show what keeps the loop busy.
More than one reader shares the `MaxMs` values.

The same build lists the last connections that ended without a proper
answer (issue #330, `src/ConnectionEnds.h`): `connEndCount` counts them since
boot, `connEnds` has the last four, the newest first, each with these numbers:

| Field | Meaning |
|---|---|
| `port` | the port of the client: tells which of its connections it was; 0 when the connection was already lost when the panel took it |
| `why` | 1 nothing sent within 15 s; 2 it had sent nothing and was set aside, and another silent client or an alert check needed the room (`src/SilentClient.h`); 3 the client was gone before its request was complete; 4 the form of a firmware upload ended before its file started; 5 the connection ended in the middle of the firmware file; 6 refused with an answer (a client that is still sending may not get to see it); 7 the web server could not read the request |
| `link` | the connection at that moment: 0 open (the panel closed it), 1 the client had closed its side, 2 lost (reset, or dropped by the network library) |
| `code` | the status code of the refusal (`why` 6), else 0 |
| `agoMs`, `openMs` | how long ago it ended, and how long after the panel first took it |
| `awayMs`, `download` | the longest time the panel did not look at its web page, counted from just before it took this connection, and the last download in that time (character code as in `loopSlowDownload`) |
| `bytes` | bytes of the firmware file that had arrived |
| `heap`, `block` | free memory and its largest piece |

`tools/probe_upload.py` sends the start of a firmware file many times, which
the panel refuses with 422 and does not install, and matches every broken
upload with its entry by the port:

```
python3 tools/probe_upload.py --host PANEL --image firmware.bin --tries 100
```

Read status before and after a single controlled probe, compare the sequence
numbers, and correlate a changed record with the HTTP result. Ordinary short
status reads do not replace a slow-header record. An intervening qualifying
request can overwrite a record; run one probe at a time. Counters reset at
boot and do not prove an exact event if more than one occurred. The snapshot
does not diagnose already-disconnected requests or whether a provider is
responsible for the feed gap. No header timing, receive threshold, authentication,
OTA, response text or alert policy is changed.

Pair this image with the host reply diagnostics from #151. Compare the
standard and diagnostic builds from the same commit on the Ultra, with an
authenticated valid save and read-back, invalid 8192-byte payload and separate
8193-byte 413 check. Record flash/RAM, alert counters, heap/block before,
immediately after and after idle; do not declare the issue resolved from
host tests alone. This diagnostic build is not a release candidate.

### Own alert server

Only while the own alert server ([ALERT_RELAY.md](ALERT_RELAY.md)) is
switched on in the settings:

| Field | Meaning |
|---|---|
| `miniRelayOnline` | the connection to the server is open; with a wrong key it is also open for a moment at each new try, until the first message is refused |
| `miniRelayMessages` | good messages since it was switched on |
| `miniRelayError` | why the server is not used: `setup`, `connect`, `closed`, `silent`, `key`, `clock`, `no data` or `memory`; empty while all is well |

### USP Hub

Only while the address of a Hub ([HUB.md](HUB.md)) is set:

| Field | Meaning |
|---|---|
| `miniHubAnswers` | good answers of the Hub since the start |
| `miniHubPaused` | the Hub did not work, so the panel asks the sources itself for 5 minutes |

### Average fuel file

The boolean `miniFuelAverage` advertises support, not a successful
download. `miniFuelHttp` and `miniFuelError` are the legacy combined
diagnostics. For issue #130, use the additive object
`miniFuelAverageReceipt` (only when both fuel and average are compiled):

```json
{"selected":true,"tried":true,"lastOk":true,"http":200,"fileTime":1797720426,"dataTime":1797638400,"age":"fresh"}
```

- `selected`: the average row is currently chosen and downloadable.
- `tried`, `lastOk`, `http`: whether attempted, whether the last
  download **and parse** succeeded, and the last HTTP/transport code.
  HTTP 200 alone does not prove valid prices.
- `fileTime`: publication timestamp of the last accepted average file;
  `dataTime`: timestamp of the underlying average record. Both are
  Unix seconds, or 0 when none. They are independent of chain prices.
- `age`: `disabled`, `missing`, `unknown` (clock not synced),
  `fresh` or `stale` (at least 36 h). Earlier builds gave `expired` for a record of at least
  7 days; it now stays `stale`, because old prices are
  kept on the screen. A reader that looks for `expired` should use
  `dataTime` to judge the age itself.
  A failed refresh can leave previously accepted data in memory.

No average prices are inserted into `miniFuelPrices`, and no extra
request or configuration change is performed by this status receipt.

## Read the numbers behind the pictures

```
curl http://PANEL/api/view
```

The settings page draws its map, schedule and weather from this short reply
(about 300 to 900 bytes). It has only what the panel already keeps in memory:
the request never starts a download. Asking every 30 seconds is enough.

| Field | Meaning |
|---|---|
| `minute` | the minute of the day in Kyiv, 0 to 1439; `-1` while the panel does not know the time |
| `map`, `mapFresh`, `mapAgeSec` | alert levels of the 26 areas of the alert map, one digit for each in the order of `src/MiniAlertMap.h` (`mapArea()`). The digit is the level of the whole area (0 none, 1 yellow, 2 red) plus 3 times the higher level of only some of its districts. `mapFresh` is `false` when the levels are older than 3 minutes. Only while the alert map screen is on, and only in the builds that have it. For information only |
| `group`, `today`, `tomorrow` | the outage group and its schedule: a list of `[start, end, kind]` in minutes of the day; kind 1 no outage planned, 2 outage, 3 possible outage. A gap means that nothing is known about that time. A day is left out while the panel has no schedule made for that date. `miniPowerState` and `miniPowerEmergency` of `/api/status` say whether the schedule is old or not in force |
| `fact`, `factByPing` | what was measured today, one digit for each five minutes from midnight to the last measurement: 0 not measured, 1 no reply, 2 no power, 3 power. `factByPing` is `true` when a device at home that answers a ping stands for the power, as in the "Plan and IP estimate" layout; otherwise a Shelly measured the voltage. Absent without measurements of today |
| `weather` | `place`, `fresh`, `temp`, `feels`, `humidity` in percent, `wind` in m/s (absent when the service gave none), `code` (the WMO weather code) and `days`: a list of `[date, highest, lowest]`. Absent until the first forecast |

`GET /api/map` returns the shapes of the areas as bytes, the table `kMapRuns`
of `src/MiniAlertMapShapes.h` (2658 bytes). They change only with the
firmware, so the browser may keep them.

## Show a screen now

```
curl -X POST http://PANEL/api/screen -d page=weather
```

`page` is one of `time`, `world`, `weather`, `weather2`, `power`, `voltage`,
`currency`, `crypto`, `svitlobot`, `fuel`, `sports`, `diag`, `widgets`,
`map`, `aida64`, `own1`, `own2` (only the screens the build has). The screen is shown for one full turn, then the usual
rotation goes on. A screen that is switched off in the settings is not shown.

## Start a timer

```
curl -X POST http://PANEL/api/screen -d timer=10
curl -X POST http://PANEL/api/screen -d timer=25 -d rounds=4 -d rest=5
curl -X POST http://PANEL/api/screen -d timer=0
```

The first line starts a timer for 10 minutes, the second four rounds of 25
minutes with breaks of 5 minutes, the third stops the timer. `timer` is 0
to 180 minutes, `rounds` 1 to 8 (1 when left out), `rest` 1 to 60 minutes
(5 when left out). Anything else gets the answer `400` and changes nothing.
What the screen shows: [TIMER.md](TIMER.md).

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
without line breaks; long text is wrapped to at most four lines. An alert,
and the test alert, remove the message at once.

Such a message is shown at once and replaces the one on the screen. A
message can instead wait for its turn: add at least one of these fields.

| Field | Meaning |
|---|---|
| `priority` | `low`, `normal` or `high`: the most important one is shown first |
| `ttl` | how many seconds the message may wait, 10 to 3600; 300 when left out |
| `id` | a name of up to 16 bytes: a new message replaces a waiting one with the same name |

```
curl -X POST http://PANEL/api/notify --data-urlencode "text=Протікання у ванній" \
  -d priority=high -d ttl=3600 -d id=leak
```

Such a message also waits while an alert is on. The panel answers 409 when
too many messages wait already or when it is a repeat: the same as the last
waiting message that was shown, less than five minutes ago. It answers 503
without free memory and 400 for a wrong field, each time with the reason in
`error`. A build without messages over MQTT (`-D USP_MINI_MQTT_WIDGETS=0`)
ignores the three fields and shows the message at once.

The same message can also come over MQTT, on the topic for the Home server
screen. All the rules of the waiting messages are in
[MQTT_HOME_ASSISTANT.md](MQTT_HOME_ASSISTANT.md#short-messages-on-the-whole-screen).

Home Assistant example (`configuration.yaml`):

```yaml
rest_command:
  panel_notify:
    url: "http://PANEL/api/notify"
    method: post
    content_type: "application/x-www-form-urlencoded"
    payload: "text={{ text | urlencode }}&sec=15"
```

## Send events and reminders

`POST /api/events` takes the next events of a calendar, one in a line. The
panel shows them on the screen "Sport and events" and reminds of them. The
format, a script for calendars and a Home Assistant example:
[EVENTS.md](EVENTS.md).

## Medicines

`GET /api/meds` lists the doses of today with their answers, `POST /api/meds`
keeps an answer: [MEDICINES.md](MEDICINES.md#for-programs).

## Show values from a home server

The screen "Home server values" shows a title and up to four values that
a smart home or a script sends, for example the charge of a UPS or the
temperature in the house. Switch it on first: Screens -> Screen rotation
-> "Home server values". While it is off the panel answers 409 and keeps
no memory for the values: switching it off drops the values it had, and
switching it on again shows nothing until new values come.

```
curl -X POST http://PANEL/api/widgets -H "Content-Type: application/json" \
  -d '{"title":"UPS","ttl":120,"items":[
        {"name":"Battery","v":92,"u":"%"},
        {"name":"Runtime","v":102,"u":"min"},
        {"name":"Load","v":null,"u":"%"}]}'
```

| Field | Meaning |
|---|---|
| `title` | the screen title, 1 to 32 bytes (about 16 Cyrillic or 32 Latin letters) |
| `ttl` | how many seconds the values stay fresh, 10 to 3600; 300 when left out |
| `items` | a list of 1 to 4 values, shown from the top |
| `name` | the name of a value, 1 to 24 bytes |
| `v` | a number (shown with at most two digits after the point, less than one billion), a text of 1 to 16 bytes (`"on"`, `"open"`), or `null` when the value is not known: it is shown as a dash, never as 0. Every item needs `v`: an item without it is refused, so a misspelt field is not taken for "not known" |
| `u` | the unit after the value, up to 12 bytes; may be left out |
| `schema` | may be left out; when given it must be 1 |

Optional fields for the look of the screen (all may be left out; a text
without them is shown as before):

| Field | Meaning |
|---|---|
| `layout` | `rows` (the usual list of 1 to 4 values), `single` (the first value large in the middle), `status` (the first value large with the `status` text under it), `battery` (a UPS or a power station, see below) or `cards` (two to four large values, see below). Another name is shown as `rows`, so a text made for a newer panel still shows. A large value is never cut: a wide one is drawn in smaller letters, and its unit may move to its own line under it |
| `status` | the text under the value of the `status` and `battery` layouts, up to 32 bytes (`"On battery"`); its colour is the colour of the value |
| `keep` | seconds the values stay on the screen after `ttl` ran out, 0 to 3600; 0 when left out. Such old values are grey, with the line "Old: 7 min" (in the screen language) over them |
| `sec` | seconds this screen is shown in each turn of the rotation, 5 to 300; left out, as long as the other screens |
| `d` (item) | digits after the point, 0 to 2: `21.456` with `"d":1` is `21.5`, `92` with `"d":1` is `92.0`. Left out: at most two, without trailing zeros |
| `lo`, `hi` (item) | numbers; a number value below `lo` or above `hi` is shown in yellow with `!` before it. Either may be left out; `lo` may not be above `hi`. A text or `null` value has no colour |
| `st` (item) | `ok` (green), `warn` (yellow, with `!`) or `bad` (red, with `!`); wins over `lo` and `hi` |

On a screen coloured by an alert the values keep the usual colour (the
`!` stays). Example, a UPS on battery:

```
{"title":"UPS","ttl":120,"keep":600,"layout":"status","status":"On battery",
 "items":[{"name":"Charge","v":38,"u":"%","lo":50}]}
```

### Cards with large values

The layout `cards` gives every value a card of its own, with large digits,
like the PC sensors screen:

```
{"title":"Proxmox","ttl":180,"layout":"cards",
 "items":[{"name":"CPU","v":42,"u":"%","hi":90},
          {"name":"Memory","v":64,"u":"%","hi":90},
          {"name":"CPU temp","v":53,"u":"°C","hi":80},
          {"name":"NVMe","v":61,"u":"°C","hi":75}]}
```

- The cards go from left to right, two in a line. A third value gets a card
  as wide as the screen; a single value is shown as `single`.
- A value from 0 to 100 with the unit `%` has a bar under it: green, or in
  the colour of `lo`, `hi` or `st`. The bar is empty for `null`.
- A long value is drawn in smaller letters, never cut; its unit then goes
  to the corner of the card. A name longer than about 10 letters is cut.
- Old values (`keep`) are shown as the grey `rows`. A panel without this
  layout shows the same text as `rows`.

A solar inverter (Deye and others that Home Assistant already reads): the
battery, the sun, the house and the grid. Put your own sensor names in the
`payload` ([where it goes](MQTT_HOME_ASSISTANT.md#values-on-the-home-server-screen)).
The names here are made up: every integration has its own. The grid needs a
sensor that says `on` or `off`. A sensor without an answer is a dash.

```yaml
{"title":"Inverter","ttl":180,"layout":"cards","items":[
 {"name":"Battery","v":{{ states('sensor.inverter_battery') | float(none) | tojson }},"u":"%","d":0,"lo":30},
 {"name":"Sun","v":{{ states('sensor.inverter_pv_power') | float(none) | tojson }},"u":"W","d":0},
 {"name":"House","v":{{ states('sensor.inverter_load_power') | float(none) | tojson }},"u":"W","d":0},
 {"name":"Grid","v":{{ {'on':'on','off':'off'}.get(states('binary_sensor.inverter_grid')) | tojson }},
  "st":{{ {'on':'ok','off':'bad'}.get(states('binary_sensor.inverter_grid')) | tojson }}}]}
```

### A UPS or a power station

The layout `battery` draws the first value as a battery filled up to the
charge, with the percent beside it. Under it come the `status` text and up
to three more values, one row each: what goes in, what goes out, the time
left.

```
{"title":"EcoFlow","ttl":180,"keep":600,"layout":"battery","status":"On mains",
 "items":[{"name":"Charge","v":92,"u":"%","lo":30},
          {"name":"Input","v":410,"u":"W"},
          {"name":"Output","v":145,"u":"W"},
          {"name":"Time left","v":"6:20","u":"h"}]}
```

- The first value must be the charge: 0 to 100 with the unit `%` (or no
  unit). With anything else the values are shown as `rows`. `null` means
  the charge is not known: an empty battery and a dash.
- The battery is green; below `lo` it is yellow, and `st` sets the colour
  as for any value.
- The panel does not ask the UPS itself and does not work out the time
  left: it shows what was sent. An older panel shows the same text as
  `rows`.

Home Assistant, for any battery that it already knows (EcoFlow, Bluetti,
Deye, Victron, a UPS over NUT): put your own sensor names into this
`payload` of the `rest_command` below, or of `mqtt.publish`. The sensor
`binary_sensor.station_mains` must say itself whether the mains is there
(`on` or `off`). Do not work it out from the input power: a full battery
can take 0 W with the mains on.

```yaml
{"title":"EcoFlow","ttl":180,"keep":600,"layout":"battery",
 "status":{{ {'on':'On mains','off':'On battery'}.get(states('binary_sensor.station_mains'), 'State unknown') | tojson }},
 "items":[
 {"name":"Charge","v":{{ states('sensor.station_battery') | float(none) | tojson }},"u":"%","lo":30},
 {"name":"Input","v":{{ states('sensor.station_input') | float(none) | tojson }},"u":"W"},
 {"name":"Output","v":{{ states('sensor.station_output') | float(none) | tojson }},"u":"W"},
 {"name":"Time left","v":{{ states('sensor.station_time_left') | float(none) | tojson }},"u":"min"}]}
```

While Home Assistant has no answer from the station, its sensors are
`unavailable` or `unknown`. The panel then gets this text and shows an
empty battery, dashes and "State unknown", never zeros or "On battery":

```
{"title":"EcoFlow","ttl":180,"keep":600,"layout":"battery","status":"State unknown",
 "items":[{"name":"Charge","v":null,"u":"%","lo":30},{"name":"Input","v":null,"u":"W"},
          {"name":"Output","v":null,"u":"W"},{"name":"Time left","v":null,"u":"min"}]}
```

A UPS connected to a computer with [NUT](https://networkupstools.org/),
without Home Assistant: `tools/ups_to_panel.py` reads it and sends the
values. Run it every minute (cron); `--help` explains the options.

```
python3 tools/ups_to_panel.py --ups ups@localhost --panel http://PANEL
```

The load of a Proxmox server and the state of a GitHub repository come to
this screen in the same way, with `tools/server_to_panel.py`: see
[SERVER_SCREENS.md](SERVER_SCREENS.md).

### Rules and answers

Other fields are left alone. The same text can also come over MQTT, on
the topic set on the MQTT tab (`docs/MQTT_HOME_ASSISTANT.md`, Ultra and
Pro). Texts may
not have line breaks or other control characters. The whole request is at
most 512 bytes: a longer one is refused before the panel reads it (see
"Receive limits" below).

The screen joins the rotation when the first values come and leaves it
`ttl` seconds after the last ones came, so old numbers are never shown as
if they were current. Send the values again before `ttl` runs out to keep
the screen. A text with any mistake is refused as a whole and the values
on the screen stay as they were. Answers:

| Code | When |
|---|---|
| 200 | `{"ok":true}`: the values are on the panel |
| 400 | `{"ok":false,"code":"invalid","error":"..."}`: the reason names the wrong field, for example `ttl: whole seconds, 10 to 3600` |
| 409 | the "Home server values" screen is switched off |
| 413 | the text is longer than 512 bytes |
| 503 | the panel has no memory for the values just now; try again |
| 503 | `paused: alert checks need the memory`: an alert check was short of memory, so the panel dropped the values and takes none for five minutes |

Alerts come first. On the Ultra the memory is tight: when an alert check
cannot be sent for lack of memory, the panel drops the values of this
screen at once, the screen leaves the rotation, and new values are refused
with 503 for five minutes after the last such check. Keep sending: the
values are taken again when the pause is over. While the values are held,
the fuel prices may not be updated on the Ultra (seen on the device: the
values take about 350 bytes of the memory a secure request needs).

Read what the panel has:

```
curl http://PANEL/api/widgets
```

```json
{"fresh":true,"ageSec":12,"ttl":120,"title":"UPS",
 "items":[{"name":"Battery","v":"92","u":"%"},{"name":"Load","v":null,"u":"%"}]}
```

While there are no values the answer is only `{"fresh":false}`: before
the first values came and after `ttl` (and `keep`) ran out, because old
values are dropped. Old values still on the screen because of `keep` come
with `"fresh":false,"old":true`. An item with a colour has `st` (`ok`,
`warn` or `bad`), also when the colour came from `lo` or `hi`. The values are sent as the panel shows them, as texts. They
are kept in memory only: after a restart the screen waits for new values.

Home Assistant example (`configuration.yaml`), sent every minute by an
automation:

```yaml
rest_command:
  panel_widgets:
    url: "http://PANEL/api/widgets"
    method: post
    content_type: "application/json"
    payload: >-
      {"title":"UPS","ttl":180,"items":[
       {"name":"Battery","v":{{ states('sensor.ups_battery') | float(none) | tojson }},"u":"%"}]}
```

`float(none) | tojson` sends `null` while the sensor has no number, so the
panel shows a dash instead of 0.

Every published build has this screen. Any
build made with `-D USP_MINI_WIDGETS=0` has no
such screen (docs/BUILD.md).

## Receive limits

**Where they apply.** Only to plain request bodies (not multipart forms),
in every build. This is partial protection; the rest is tracked in issue
#95.

Every address takes a request body of at most a set size. A longer one is
refused before the panel reads it, so that a large request cannot take
the memory the panel needs for its alerts:

| Address | Largest body |
|---|---|
| `/api/config`, `/api/import` | 8192 bytes |
| `/api/notify`, `/api/widgets`, `/api/events` | 512 bytes |
| `/api/meds` | 256 bytes |
| `/api/screen` | 128 bytes |
| `/api/reboot`, `/api/factory`, `/api/crash/clear`, `/api/news/seen` | 64 bytes |
| any other address | no body |

The answers to a refused request (JSON `{"ok":false,"code":"...","error":"request body refused"}`,
then the panel closes the connection):

- `413` the body is longer than the limit of the address;
- `400` the Content-Length is below zero;
- `501` the body is sent in pieces (`Transfer-Encoding`), which the panel
  does not read;
- `503` the body is within the limit, but the panel does not have the free
  memory to take it right now. Try again a little later. Before reading,
  the panel asks for one free block of the body's size plus 512 bytes and
  twice its size plus 4 KB in all. Free memory can still be cut into
  pieces too small for the body; then the read stops as soon as the memory
  runs out (on the Ultra) and the answer is the same `503`. Before, the
  panel waited 5 s for nothing in that case, showing alerts late;
- `408` (Ultra and the other ESP8266 boards) the whole body took longer
  than 3 s to arrive, whether its bytes kept coming slowly or stopped
  halfway. The 3 s are the time of the body alone, not of the whole
  answer, and time in which the panel itself was busy is not counted.
  The firmware upload is not affected: it is read in a different way.

On the Ultra and the other ESP8266 boards the panel does not wait for a
request any more. It takes in what has arrived, goes on with its other
work (alert checks included) and comes back for the rest; the web page
code runs when the whole request is in memory (`src/RequestIntake.h`).
Before, the panel waited for a slow client: for as long as the client
liked at first, then for up to 3 s per request (issue #95). The firmware
upload is still read while the panel waits, piece by piece.

Alerts come first: when an alert check is due while a body of more than
1 KB is still arriving, the panel answers that request with `503` and
frees its memory for the check. Send the request again. On a home
network a body arrives within a few milliseconds, so this is rare; a
client that sends a large body slowly gets it at every alert check.

The Ultra and the other ESP8266 boards answer one connection at a time and
let one more wait. The next one gets no answer until the place is free; a
browser tries again by itself after about a second. Before, five could
wait, and four unfinished requests took so much memory that no alert check
could start (issue #307). When there is too little memory for an alert
check that is due, the panel closes the unfinished request and the waiting
connection. They get no answer; send the request again.

The limit is the one of the address, and it is checked from the headers
alone: a request that announces a longer body gets `413` at once, the
panel takes no memory for that body and does not wait for it.

The limit is checked before the password: with a web password set, a
request that is too large gets `413`, not `401`. That way a client without
the password cannot make the panel read a large body either.

After the refusal the panel spends at most 500 ms dropping what the
client has already sent, then closes the connection. That is the time of
the drop alone: sending the request and the headers before it takes as
long as the client and the network need.

Sending has a limit too. The page, the settings, the status and the Wi-Fi
scan are each given up when the client takes nothing for a few seconds, or
when the whole answer, headers included, takes longer than 20 s on the
Ultra and the other ESP8266 boards, and 12 s on the ESP32 boards
(`src/AnswerLimit.h`). The connection is then closed part way. Before, only
the pause between two pieces was limited, so a client that took a little
now and then held the panel, alert checks included, for minutes.

These are the limits after which no new piece is started. A write that has
already begun can add its own wait when the panel has no memory for the
network: up to 5 s on the ESP8266 and up to 10 s on the ESP32. So one answer
holds the panel for at most about 25 s (ESP8266) or 22 s (ESP32), and
normally much less. This is no guarantee for the time of an alert check:
several answers, or a download of the panel itself, can follow each other.
Not limited as a whole are the full copy of the settings with passwords and
short replies such as "saved" or an error.

**Request line and headers (Ultra and the other ESP8266 boards).** The
web server of the ESP8266 core reads the request line, the headers and
the text lines of a form without any length limit. The panel reads them
itself under these rules (`src/RequestRules.h`, issue #95):

- `431` a line longer than 1024 bytes, more than 64 header lines, or a
  request line and headers of more than 4096 bytes together;
- `408` the headers took longer than 2 s from the first byte of the
  request (time in which the panel itself was busy is not counted);
- `400` the Content-Length appears twice, or is not plain digits
  (`5abc`, `-1`, an empty value). This holds for every request, a `GET`
  included;
- `415` a multipart form (`multipart/form-data`) sent to any address
  other than the firmware upload;
- a `GET`, `HEAD` or `OPTIONS` request must not announce a body, because
  the panel reads none after it and the bytes would be taken as the next
  request: `413` for a Content-Length above 0, `501` for a
  `Transfer-Encoding` header. `Content-Length: 0` is fine.

**Request line and headers (SDC2, C2, NM-TV and Pro, ESP32).** The web
server of the ESP32 core has limits of its own. The panel sets them as
strict as the rules above (`[esp32_request_limits]` in `platformio.ini`):

- `414` a request line longer than 1024 bytes;
- `431` a header line of the request longer than 1024 bytes;
- `408` one line took longer than 2 s, or the request line and the
  headers together took longer than 2 s;
- a multipart form: at most 8 text fields, each line of a field at most
  1024 bytes, each header line of a form part at most 1024 bytes. A
  form that breaks one of these limits (a ninth field, a longer line, a
  line slower than 2 s) is dropped: the panel closes the connection
  without an answer. A text field of many lines has no total limit yet
  (issue #95). A file in a form is dropped, except at the firmware
  upload.

These boards do not count the header lines and do not check the
Content-Length for doubles or letters: the ESP32 core does not let the
panel see those. The many header lines still have to arrive within the
same 2 s, and the panel keeps only the few headers it uses.

The firmware upload (`/update`) is not limited this way: the panel reads
it in small pieces and checks the image itself.

To check the limits on your own panel:

```
python3 tools/probe_body_limits.py --host PANEL
```

With a web password add `--user NAME`: the password is read from the
variable `USP_PANEL_PASSWORD` or asked for, and the probe also checks
that the settings and a small firmware upload (1 KB of text, never a real
image) without the login get `401`. At the end it checks that the panel
still runs the same build. `--settle SECONDS` waits the
same time before the memory readings before and after the checks, and
`--expect-build COMMIT` stops when the panel runs another image,
`--repeat N` sends the cases near the limits N times and
`--track-alerts` reads the alert delay after every case
(`python3 tools/probe_body_limits.py --help`).

## Event history

```
curl "http://PANEL/api/history?file=new&from=0" -o part.bin
curl -X POST http://PANEL/api/history/clear -d ""
```

The first request reads the history of events ([EVENT_HISTORY.md](EVENT_HISTORY.md)):
`file` is `old` or `new`, `from` the number of the first record, counted
from 0. The answer has at most 2048 bytes (256 records of 8 bytes). A
shorter answer is the last part of the file. The second request deletes
the history, or answers with code 500 when the memory did not let it go.
The status has `miniHistoryFails`, the number of failed writes since the
start, only when there were any.

| Byte of a record | Meaning |
| --- | --- |
| 0 to 3 | Unix time in seconds, low byte first |
| 4 | 1: the panel started, 2: the state changed, 3: still the same, 4: the history stops here (restart or switched off), 5: the Wi-Fi was lost, 6: the panel has an address again |
| 5, bits 0 and 1 | mains power, 0: not known, 1: on, 2: off |
| 5, bits 2 and 3 | alert, 0: not known, 1: clear, 2: active |
| 5, bits 4 and 5 | what sees the mains, 0: nothing, 1: Shelly, 2: ping, 3: the panel itself |
| 6, for a start | 16 and the number of the cause, in the order of `kRestartNames` in `src/RestartWhy.h` (16: restart, 17: power, 18: low-power and so on). Up to version 0.6.2: 0: restart, 1: power came on, 2: restart after a fault |
| 6, for "still the same" | how many losses of the Wi-Fi since the last such record have no records of their own, at most 255 |
| 6, for a lost Wi-Fi | reason code of the Wi-Fi library |
| 7 | CRC-8 of bytes 0 to 6 (polynomial 0x07, start value 0xFF) |

Every record but a start has the whole state, also one of a kind that you
do not know. A state holds until the next record, but at most 3900 seconds.
Between a record and a start after it nothing is known.

## Try the web page without a panel

```
python3 tools/mock_panel.py --port 8080
```

Opens the settings page of the panel on the computer with made-up data.
Requests to `/api/screen` and `/api/notify` are only written to the log.
Add `--alert` to see the page during an alert, `--help` for all options.
With `--screen` the panel's screen is drawn too, and these requests change
it: see [SCREEN_SIMULATOR.md](SCREEN_SIMULATOR.md).

## Diagnostic firmware

Only the diagnostic firmware ([DIAG_FIRMWARE.md](DIAG_FIRMWARE.md)) answers
these. Its status has `"miniDiag": true`.

```
curl http://PANEL/api/diag
curl http://PANEL/api/diag/report
curl -X POST http://PANEL/api/diag/forget -d ""
```

The first tells the number of the panel and the state of its reports:
`waiting` (a report is not sent yet), `forget` (the data is to be deleted),
`status` (HTTP code of the last request, negative without an answer) and
`takenAgo` (seconds since the server took a report, -1: none since the
start). The second gives the last report in full, code 404 when there is
none. The third asks the server to delete all reports of this panel.

## Rules for a new function

For those who write the firmware. A new function uses **one name**
everywhere, the short one of `tools/feature_list.py`
(`python3 tools/build_custom.py --list`). `tides` stands for it here:

| Where | How |
|---|---|
| list of functions | a line in `tools/feature_list.py` and a box in `.github/workflows/custom.yml`; `/api/info` and the constructor of builds take it from there |
| settings | one object, `"tides":{"on":true}`, next to `clock` and `mqtt` |
| `/api/status` | one object, `"tides":{...}`, see below |
| address, only when it needs one | `/api/tides`: GET reads, POST changes; what does not fit there goes below it, like `/api/history/clear` |
| MQTT state | one key `tides` with its main value; further values as `tides_age` and so on |
| screen | `tides` in `/api/screen` and in the list of screens |

The object in the status:

```json
"tides":{"error":"","ageSec":120,"http":200,"level":14}
```

- `error` is always there. `disabled`: switched off in the settings. Empty:
  all is well. Anything else: a short reason in English, with the words the
  other functions use (`HTTP status`, `memory`, `no data`).
- `ageSec` is the age of the shown data in seconds. A value that is not
  known is left out, never sent as 0 or -1.
- `http` is the code of the last answer, for a function with a source.
- Its own values follow. The name carries the unit when it is not clear:
  `Sec`, `Ms`, `Km`. Times are Unix time in seconds.
- A build without the function sends no object.

In the code a function is one row of a table. Fuel prices are the example:
`src/MiniFuelFunction.cpp` (the parts of the row) and
`src/MiniFuelFeed.cpp` (the prices and the requests).

- `kPanelFunctions` in `src/MiniFunctions.cpp`: what to do with new
  settings, when its source is due, how to ask it, how to draw its screen,
  what to write into the status. `src/MiniFunctions.h` tells what each part
  has to do.
- A saved choice that is one whole number (up to 255) of an older form is a
  row of `kFunctionNumbers` in `src/Settings.cpp`: name, first value, check
  and the words of a refusal. `/api/config` and saved copies follow it.
- A file of a function does not change `MiniClient.cpp`, `MiniMode.cpp` or
  `WebPortal.cpp`. It uses `askDataFile()` for a download, the texts and
  colours of `src/MiniScreenKit.h` for its screen and `member()` for the
  status.
- The alert check is not in the table. A function gets a turn only in the
  free time between two checks, one request at a time.
- Still to be written in their own lists: the page number, its bit and name
  (`src/MiniRotation.h`), the build flag (`tools/feature_list.py`), the card
  on the settings page (`src/webui.html`).

For every address:

- it is a row of `kRoutes` in `src/WebPortal.cpp` with its method and the
  largest size of its request, and it is described in `openapi.yaml`;
- every refusal goes through `refuse()` with a `code` from
  [the table above](#when-a-request-is-refused);
- a request never waits for another server: it takes the data and answers,
  the work is done later. The alert check always goes first.

Older functions have names like `miniFuelError` and `miniFuelHttp`, and
settings like `clock.miniFuel`. They stay as they are: programs and saved
copies use them, and sending everything twice would cost memory. New fields
of an older function keep its older form. A field is removed or gets another
meaning only together with a new `api` number.
