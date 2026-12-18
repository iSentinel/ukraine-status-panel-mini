# MQTT and Home Assistant

The panel can report its own state to an MQTT broker in the home network,
for example the Mosquitto add-on of Home Assistant. Home Assistant then
shows the panel as a device with a few sensors. The report is **off** until
you turn it on, and the panel works the same without it.

This is the first step of the [proposal](proposals/MQTT_HOME_ASSISTANT_PROPOSAL.md):
the panel only **sends**. It takes no commands over MQTT and shows no data
from Home Assistant yet (screens with Home Assistant values are a later
step).

## Turning it on

Web page -> **MQTT** tab:

| Field | Meaning |
|---|---|
| Send the panel state to the broker | the main switch |
| Broker address | IPv4 address of the broker, for example `192.168.1.10`. A name such as `homeassistant.local` is not taken: looking a name up can wait longer than an alert check allows. Reserve a fixed address for the broker in the router |
| Port | `1883` unless your broker uses another one |
| User name, Password | the broker account for the panel. The password is stored on the panel and is never shown again; an empty field keeps the stored one |
| Topic | where the panel publishes. Empty means the automatic topic `usp-mini/<model>-<last 6 characters of the Wi-Fi MAC>`, for example `usp-mini/ultra-d85812` |
| Add the panel to Home Assistant by itself | sends Home Assistant "MQTT discovery" messages (on by default) |

The Status tab then shows a line **MQTT**: `waiting`, `connecting` or
`online`, and the reason when the broker cannot be reached.

The connection is plain TCP, **not encrypted**: use only a broker in your
home network, and give the panel a broker user of its own.

## What the panel publishes

| Topic | Message | Retained |
|---|---|---|
| `<topic>/availability` | `online` after connecting; `offline` when the report is switched off, and by the broker itself (last will) when the panel vanishes | yes |
| `<topic>/state` | JSON, once a minute (below) | no |
| `homeassistant/sensor/<panel id>/<key>/config` | discovery message of one sensor, after every connection | yes |

The panel id is `usp_<model>_<12 characters of the Wi-Fi MAC>`, for example
`usp_ultra_ec64c9d85812`. It does not change when the panel is renamed.

State message:

```json
{"alert":"clear","rssi":-52,"heap":29000,"uptime":86400,"alert_late_ms":120,"fw":"0.6.1"}
```

| Key | Sensor in Home Assistant | Meaning |
|---|---|---|
| `alert` | Air raid alert | `clear`, `active`, `stale-active` (an alert whose source stopped answering), `unknown`, or `off` when alerts are switched off on the panel |
| `rssi` | Wi-Fi signal | dBm |
| `heap` | Free memory | bytes |
| `uptime` | Uptime | seconds since the panel started |
| `alert_late_ms` | Longest alert check delay | the longest an alert check started late since the panel started, in milliseconds |
| `fw` | (device card) | firmware version |

The alert sensor repeats what the panel shows. It is **not** an official
warning channel: do not build safety automations on it alone.

With discovery switched off, the panel removes its discovery messages at
the next connection, and Home Assistant removes the sensors. Switching the
whole report off leaves the device in Home Assistant as "unavailable":
switch discovery off first and save, or delete the device in Home
Assistant.

## Mosquitto access list example

One broker user per panel, allowed to write only its own topics:

```text
user usp_livingroom
topic write usp-mini/ultra-d85812/#
topic write homeassistant/sensor/usp_ultra_ec64c9d85812/+/config
```

## Limits and how alerts stay first

The steps are in `src/MiniMqttSession.h`; the network side is in
`src/MiniMqtt.cpp`.

- One connection, MQTT 3.1.1, QoS 0, no subscriptions.
- **Only opening the connection can wait**, at most 2 s: a TCP connect to
  an IPv4 address, no name lookup. It starts only with 3 s left before the
  next alert check (the rule of the Shelly and SvitloBot requests). The
  longest attempt since start is in `/api/status` as `mqttOpenMaxMs`.
- **Sending never waits.** Every message is one packet in one piece. On
  the ESP8266 it is written only when the TCP send buffer has room for all
  of it; on the ESP32 it is a send that must not wait. A packet that is not
  taken is offered again on a later pass; a broker that takes nothing for
  10 s is given up. Online, one loop pass sends at most one packet, and
  only with 0.5 s left before the next alert check.
- **Reading never waits**: at most 64 bytes that have already arrived per
  pass. A packet longer than 256 bytes closes the connection.
- Closing is immediate. A pass that closes the connection never opens a
  new one.
- The broker must answer CONNECT within 5 s and a ping within 10 s.
- After a failure the panel waits 5, 10, 20, 40 and then 60 seconds (plus
  up to a quarter) before the next attempt; 5 minutes after a refused user
  name or password.
- A connection needs 12 KB of free memory to open; an open one is closed
  when less than about 7 KB is free (`WifiReserve.h` plus 2 KB).
- **Alert checks get the memory first.** An open connection holds some
  memory, and on the Ultra that can be just what an alert check over TLS
  is missing (measured: 26.2-26.9 KB free with MQTT open, 27.1 KB
  without, against about 27 KB needed). When an alert check was not sent for
  lack of memory, the panel closes the MQTT connection at once and opens
  none while that lasts. `mqttError` then says
  `paused: alert checks need the memory`. The next try comes after 5
  minutes, then 10, 20, 40 and 60 minutes if it happens again; after 30
  minutes online the count starts over. So a panel with too little memory
  for both loses at most one alert check per try, and Home Assistant
  shows the panel as `offline` in between.
- The largest message is 512 bytes (one discovery message); it is built in
  memory only while it is sent.
- On a settings change the panel says `offline` on the old topic,
  disconnects, and connects again with the new settings on a later pass.
- Status keys: `mqtt`, `mqttError`, `mqttConnects`, `mqttSent`,
  `mqttAgeSec`, `mqttOpenMaxMs` in `/api/status`
  ([LOCAL_API.md](LOCAL_API.md)).

## Which builds have MQTT

| Board | full | NoShelly | NoPower |
|---|---|---|---|
| SmallTV Ultra and other ESP8266 | yes | yes | yes |
| Pro | yes | yes | yes |
| NM-TV, C2, SDC2 (no build with Shelly) | | no | yes |
| NM-TV NoPower with the touch button | | | no |

The NM-TV, C2 and SDC2 boards have a 1.5 MB program slot. With the outage
schedule in the build, MQTT (about 10 KB) does not leave the 8 KB reserve
there, so it is left out (the flag `-D USP_MINI_MQTT=0` in `platformio.ini`). A build without MQTT shows no
MQTT tab.

A build without MQTT does not store the MQTT settings: there is no room
for that code either (owner's choice of 18.12.2026). When a panel is
updated from a build with MQTT to a build without it, the MQTT settings
and the broker password are dropped at the next save. After an update
back to a build with MQTT, enter them again on the MQTT tab or restore a
backup "with secrets" made by the build with MQTT.
A save from the page that brings an `mqtt` object is refused (400). A
restored backup may bring one (it can come from a build with MQTT); the
rest of the backup is applied and the `mqtt` object is left out.

## Build without MQTT

`-D USP_MINI_MQTT=0` leaves the MQTT code out: no "mqtt" settings, no
status keys, and the web page hides the tab. A settings file with an
"mqtt" object is still accepted; the object is ignored and not kept.

## Tests

- `tests/test_mqtt_packet.cpp`: the MQTT packets byte by byte, and the
  reader of the broker's answers.
- `tests/test_mqtt_ha.cpp`: addresses, topics, the panel id, discovery and
  state messages, problem texts, the wait between attempts.
- `tests/test_mqtt_session.cpp`: the steps against a made-up broker that
  accepts, refuses, stays silent, stops reading, sends rubbish, answers in
  pieces or drops the line; nothing opened or sent while it does not fit
  before the alert check; settings change and switching off; removal of
  discovery messages; the wrap of the millisecond clock.
- `tests/test_mqtt_settings.cpp`: the settings JSON: the password only in
  the full copy, restore with and without secrets, refused objects.
- `tests/mqtt_settings.cjs`: the MQTT tab of the web page.

Not checked by these tests: the TCP calls of the two chips in
`src/MiniMqtt.cpp`, a real broker and a real Home Assistant.
