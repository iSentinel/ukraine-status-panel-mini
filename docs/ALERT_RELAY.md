# Own alert server

An optional additional source of alerts for the panel: a small program on a
computer at home. It asks several alert services every few seconds and
tells the panel about a change at once, over one connection that stays open.
Off by default. Installation: [tools/alert_relay/README.md](../tools/alert_relay/README.md).

Every panel build has it.

## What the panel does with it

The panel keeps asking its usual sources (in Kyiv Kyiv Digital, and siren.pp.ua when it does not answer; in the
regions siren.pp.ua, and NEPTUN when siren.pp.ua does not answer or does not
know the place) exactly as before, and joins the two answers. A server at home that is slow or switched
off does not delay these checks and does not count as a lost connection:

| Usual source | Own server | The panel shows |
| --- | --- | --- |
| alert | any | alert |
| any | alert | alert; red goes before yellow |
| no alert | no alert | no alert |
| no alert | no answer or "not known" | no alert, as without the server |
| no answer | no alert | no alert |
| no answer | no answer or "not known" | the last alert as "stale", or "state unknown" |

- The server's "no alert" counts only after a whole minute of such answers.
- The server says "no alert" only when every service it asks gave a fresh
  answer (under 30 s old) without an alert. Otherwise it passes on alerts,
  but for the rest says "not known", which counts as "no answer" here.
- When the source that reported an alert falls silent, the other one's
  "no alert" is believed only after 2 more minutes, because it may just be
  slower.
- When the server says nothing for 20 s, the panel closes the connection and
  tries again after 5, 10, 20, 40 and then every 60 s.

The type of threat, the nearest target and the alert map still come from
the usual sources only.

## What it does not promise

- **It is for your own panels**, not a public service. Every service has its
  own rules about passing its data on.
- **It does not save memory on the panel.** The encrypted requests to the
  usual sources stay, so the panel still works when the server is off.
- **The all-clear does not come sooner**, as both sources must agree.
- **Not always at once.** While the panel downloads something, a message of
  the server waits until that ends, which can take several seconds.
- **A service that answers but stopped updating is not noticed.** This is
  why an all-clear needs all sources.
- **Some districts are unknown to the services**: four in Luhansk region and
  those of Crimea. For them the server closes the connection and the panel
  goes on with its usual sources. The whole region can be watched.
- **An alert of a single community that lasts over a day** (usual next to the
  front) does not make its whole district red, but the server never reports
  this district as clear. It then only adds new alerts, and the all-clear
  comes from the usual source, up to 2 minutes later than without the
  server.
- How much sooner an alert comes than from the usual sources, and how the
  panel's memory behaves over a day, has not been measured yet.

On a SmallTV Ultra (29 December 2026, a test server with levels typed by
hand) an alert was on the panel 0.7 s after the server sent it, 1.8 s at
worst in 10 tries, and the all-clear came after 61 to 66 s. With the server
silent, switched off or behind a closed port, all 245 of the panel's own
alert checks ran in time.

The panel is a reminder. Always follow the official alert signals.

## Why plain TCP and not MQTT

MQTT needs a third program, the broker, that can fail. The panel also
treats its MQTT connection as the least important one and closes it first
when memory is short. A connection of its own keeps alerts apart from the
smart home. There is no encryption, as it would need about as much memory as
one more secure request. Instead every message is signed, so a device at
home cannot send a false alert or a false all-clear. It can see which
region is watched and whether there is an alert.

## Messages

All numbers are big-endian. The code: `tools/alert_relay/protocol.py` and
`src/MiniAlertRelay.h`. Both are checked against the same example bytes.

The panel sends one request after connecting, 8 to 55 bytes:

| Bytes | Meaning |
| --- | --- |
| 0-3 | `USPH` |
| 4 | version, 1 |
| 5 | length of the district name, 0 to 47 |
| 6-7 | region number, as in the setting `miniAlertRegion` |
| 8- | district name in UTF-8, lower case; empty for the whole region |

The server answers with frames of 32 bytes, at every change and at least
every 5 s:

| Bytes | Meaning |
| --- | --- |
| 0-3 | `USPA` |
| 4 | version, 1 |
| 5 | 0 no alert, 1 yellow, 2 red, 3 not known: no alert reported, but the all-clear is not confirmed |
| 6-7 | 0 |
| 8-15 | time of sending, milliseconds since 1970 |
| 16-31 | signature: the first 16 bytes of HMAC-SHA256 with the key, over the request and bytes 0-15 |

The panel refuses a frame with a wrong signature, one more than 15 s away
from its own clock, and one that is not newer than the last.

## Limits and settings

- Connecting takes at most 100 ms and starts only when that fits before the
  next alert check and enough memory is free. The connection is closed when
  memory gets short.
- The server takes 16 connections at most and drops one that sends no
  request within 5 s.
- Settings: `alertRelay` with `enabled`, `host` (IPv4 address), `port` and
  `key` (32 letters and digits). The page and the usual settings copy only
  get `keySet`; the full copy holds the key. As with the passwords, an empty
  `key` keeps the stored one and a new key replaces it. `"removeKey": true`
  (a check box on the page) deletes it and switches the server off; when a
  key comes in the same request, that key is stored instead.
- `/api/status`: see [LOCAL_API.md](LOCAL_API.md).
- Build flag: `-D USP_MINI_ALERT_RELAY=1` ([BUILD.md](BUILD.md)).
- Tests: `tests/test_alert_relay.py` (server), `tests/test_alert_relay.cpp`
  (panel) and `tests/relay_settings.cjs` (page).
