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
| Broker address | IPv4 address or name of the broker, for example `192.168.1.10` or `homeassistant.local`. An address is quicker than a name |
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

- One connection, MQTT 3.1.1, QoS 0, no subscriptions. The broker's
  answers are read without waiting; a packet longer than 256 bytes closes
  the connection.
- A connection attempt and every message start only when they surely end
  before the next alert check (8 s and 3 s kept free), the same rule as for
  the Shelly and SvitloBot requests. Network waits are 2 s each.
- After a failure the panel waits 5, 10, 20, 40 and then 60 seconds (plus
  up to a quarter) before the next attempt; 5 minutes after a refused user
  name or password.
- A connection needs 12 KB of free memory to open; an open one is closed
  when less than about 7 KB is free (`WifiReserve.h` plus 2 KB).
- The largest message is 512 bytes (one discovery message); it is built in
  memory only while it is sent.
- Status keys: `mqtt`, `mqttError`, `mqttConnects`, `mqttSent`,
  `mqttAgeSec` in `/api/status` ([LOCAL_API.md](LOCAL_API.md)).

## Build without MQTT

`-D USP_MINI_MQTT=0` leaves the MQTT code out: no "mqtt" settings, no
status keys, and the web page hides the tab. A settings file with an
"mqtt" object is still accepted; the object is ignored and not kept.

## Tests

- `tests/test_mqtt_packet.cpp`: the MQTT packets byte by byte, and the
  reader of the broker's answers.
- `tests/test_mqtt_ha.cpp`: addresses, topics, the panel id, discovery and
  state messages, the wait between attempts.
- `tests/mqtt_settings.cjs`: the MQTT tab of the web page.

Not checked by these tests: a real broker and a real Home Assistant.
