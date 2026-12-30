# Alert map screen

The "Alert map" screen shows all of Ukraine, with every region in the
colour of its air alert. This page says what the picture means, where it
comes from and how to change it.

**The map is for information only.** The panel's own alert, with its full
screen, does not use the map and is never changed by it. A region without a
colour only means that the list had no record for it. The list does not
promise that the region is safe.

Every build has the screen. It ran on a real Ultra (ESP8266); on SDC2,
C2, NM-TV-154 and Pro it is checked by build and host tests
only.

## On the panel

Settings page, tab "Screens": tick "Alert map" in the rotation list. It is
off in a new panel. Pictures of the screen: `tests/screens/map-*.png`.

| On the map | Meaning |
| --- | --- |
| Red region | red level in the whole region |
| Yellow region | yellow level in the whole region |
| Red or yellow stripes | this level is only in some districts of the region |
| Dark green-blue region | no record in the list |
| White line | the region this panel watches |
| `8/26` in the corner | areas with an alert, in the whole area or in a part of it, out of 26 |
| Whole map grey | there is no list yet, it is older than 3 minutes, or two lists contradicted each other |

The line under the map says when the list came. It turns yellow when the
list is too old.

The 26 areas are 24 regions, the city of Kyiv, and Crimea together with
Sevastopol (the list has one number for these two). The city of Kyiv is
drawn in its true size, so it is very small.

## Where the levels come from

The levels come from a list with the alerts of all regions.

- **The alert check reads such a list:** the map takes all levels from its
  answer, without an extra request. This is so while a region or district is
  checked with NEPTUN ([ALERT_SOURCES.md](ALERT_SOURCES.md)).
- **The alert check is about one place only** (Kyiv, or a region or district
  checked with the short request to siren.pp.ua)**, or alerts are off:** the map asks
  [NEPTUN](https://neptun.in.ua/) for the list itself, once a minute. The list is read as it comes and not kept: at most
  65,535 bytes and 512 records.

The map's own request gives way to everything about the owner's alert:

- it starts only when its whole time limit (3 seconds to connect, 4 for the
  answer, half a second to close) ends before the next alert check, and when
  there is enough free memory;
- it waits while the second half of an outage schedule update is due;
- after the answer "too many requests" or "forbidden" it waits 10 minutes;
- when NEPTUN gave such an answer to an alert check, the map waits for the end
  of that pause (2 minutes) too;
- a request that failed only leaves the map as it was, until it turns grey.

A list that is cut off, too long or not in the expected form is not used at
all. Every list of NEPTUN has a version number. Two lists with the same version that
do not say the same cannot be trusted, so the map turns grey until the next
version comes. This does not touch the panel's own alert.

Nothing is asked for while the screen is switched off. `/api/status` tells
how the map is doing: `miniMapError`, `miniMapHttp`, `miniMapAgeSec` and
`miniMapAlerts` ([LOCAL_API.md](LOCAL_API.md)).

## Where the shapes come from

- **Data:** [COD-AB Ukraine](https://data.humdata.org/dataset/cod-ab-ukr)
  version v05, layer ADM1 (regions).
- **Authors:** SSPE Kartographia and OCHA Ukraine, through the Humanitarian
  Data Exchange (HDX).
- **Licence:** [CC BY 3.0 IGO](https://creativecommons.org/licenses/by/3.0/igo/).
  The page of the data set names it "Creative Commons Attribution for
  Intergovernmental Organisations (CC BY-IGO)" (the owner looked at the page
  on 2026-12-24).
  It asks to name the source and to say what was changed. The settings page
  and [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) do that.
- **Changed:** the shapes were drawn as points and made smaller, and
  Sevastopol was joined with Crimea.
- **SHA-256 of the layer used:**
  `56e7449b8d2e21824c03e2f5a06fc202514b35d632fd8b8193c6269e40371284`

`assets/alert_map/regions.png` keeps the shapes, one colour of its palette
per area. The firmware has a small table made from it (2,658 bytes for
232 x 154 points). To make the table again after a change:

```
pip install Pillow loguru
python3 tools/make_alert_map.py
python3 tools/make_alert_map.py --help
```

## In the code

| File | What is in it |
| --- | --- |
| `src/MiniAlertMap.h` | levels of the areas, the rules about old levels and requests, the build flag |
| `src/MiniAlertMapStore.h` | the last good list, its age, and lists that contradict each other |
| `src/MiniAlertMapShapes.h` | the table of shapes, made by the script |
| `src/MiniAlertMapDraw.cpp` | drawing, row by row, without a picture in memory |
| `src/MiniClient.cpp` | `serviceAlertMap()`: the map's own request |
| `src/MiniNameLookup.h` | ESP32 boards: the wait for the address of a server ends in time |
| `src/MiniBlockReader.h` | takes the answer from the connection in blocks, so that a very long list is read in time |

The flag `USP_MINI_ALERT_MAP=1` builds the screen in ([BUILD.md](BUILD.md)).
A build without it keeps the owner's choice in the settings, so the screen is
back after a change to a build that has it.

Tests: `tests/test_alert_map.cpp` (levels and rules, and that the panel's own
alert is the same with and without the map), `tests/test_block_reader.cpp`
(a very long list, and answers that break off or come too late),
`tests/test_alert_feeds.cpp`
(the alert checks stay on time next to the map's requests),
`tests/screen_cases.cpp` (pictures) and `tests/alert_map_screen.cjs` (settings
page).
