# Proposals (ideas, not planned)

These documents came with the audit of 15.12.2026
([architecture and reliability audit](../REVIEW_ARCHITECTURE_UX_ROADMAP_20261215.md)).
The owner reviewed them and kept them as ideas. On 2026-12-17 the owner
put them in an order of work (ROADMAP.md, "Postponed work, in order of
priority"); the SmallTV Pro GM32-N16 firmware comes first. None of them is
built or tested yet. A board or feature listed here is **not** supported.

Work on any item starts only as a separate, agreed task with its own pull
request. That pull request must show the flash and RAM change, must not
delay alert checks, and must say what was tested on a real device.

The agreed order of work is in [ROADMAP.md](../../ROADMAP.md), sections
"0.6.1", "0.6.2" and "Postponed work, in order of priority".

## Index

| Document | IDs | Depends on | Ready to start when |
|---|---|---|---|
| [Personal dashboard and currency selection](PERSONAL_DASHBOARD_PROPOSAL.md) | CUR-01/02, SCN-01–05 | Weather cache, screen order, CUR-01 | CUR-01 is merged (PR #38); the second weather place (PR #39) shows how much RAM and flash a second fetch costs |
| [MQTT and Home Assistant](MQTT_HOME_ASSISTANT_PROPOSAL.md) | F09, MQTT-01–07 | A02 source health, A15 size report | 0.6.1 is released and measured; free heap on ESP8266 leaves room above `WifiReserve.h` with the MQTT client running |
| [SmallTV Pro GM32-N16 qualification](HARDWARE_PRO_N16_QUALIFICATION.md) | HW-PRO-N16-01–05 | The board itself | The board has arrived. Reading the chip and flash size and making two matching stock backups are the first qualification steps, not conditions for starting; only experimental flashing waits for them |
| [Hardware Lab](HARDWARE_LAB_PROPOSAL.md) | LAB-01–06 | Browser installer, N16 intake | Read-only identification works on a known board without any write to flash |
| [Modular product evolution](MODULAR_PRODUCT_EVOLUTION.md) | OPT-01–07, F11–F24 | A14, A15, F09, SCN | The size report per build (A15, OPT-01) exists, so each step can show its cost |
| [Sports and events](SPORTS_EVENTS_PROPOSAL.md) | EVT-01–03, SPT-01–05 | 0.6.1 stability, resource measurements, provider review | EVT-01, SPT-01, the SPT-02 countdown, SPT-03 and SPT-04 done (../SPORTS.md); the rest deferred P3 |
| [Code sketches](sketches/IMPLEMENTATION_GUIDE.md) | for SCN, CUR, MQTT | The documents above | Used only as a starting point inside a real, tested pull request |

## Already covered elsewhere

- CUR-01 (no empty PLN row with PrivatBank): PR #38.
- Part of SCN-02/03 (weather for a second place): PR #39.
- Part of A13 (place search): PR #36.
