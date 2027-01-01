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
list is too old. With the threat signs on, the line has two times, because the
levels and the targets come in two lists: "levels 14:25  targets 14:23".

### Two views

Under the screen order, "Views of the alert map" has two check boxes:

- **All of Ukraine:** the map described above.
- **One region, enlarged:** the outline of one region, its name, its level
  and the kinds of threats in it. "Enlarged region" picks it; "Alert
  region" there means the one the panel watches. Looking at another region
  does not change your own alert.

With both on, they take turns: each time the map comes up in the rotation
the other view is shown. A map that stays on, for example a pinned one,
changes its view after its own time from the rotation settings
([SCREEN_ORDER.md](SCREEN_ORDER.md)), or after the "Seconds per screen" when
it has none. After an update the panel shows Ukraine alone, as
before.

On the enlarged region stripes and the words "in districts" mean that the
level is only in some districts. The panel does not know which ones here, so
it draws no borders of districts. "No alert reported" only means that the
list has no record. It is not an all-clear. The outline is simplified, and
small islands are left out.

### Occupied territory

"Occupied territory on the alert map" (settings page, tab "Alerts"; off in a
new panel and after an update) makes the part of Ukraine that Russia has
occupied darker, on both views:

- **It is not an alert.** Every second point is black. The points between them
  keep the colour of the alert, or the green-blue of a region without a
  record. So an occupied region with a red alert is dark red, and one
  without an alert is dark green-blue.
- **It changes no alert.** It is a fixed picture in the firmware. The panel
  asks no server for it, and it looks the same whichever source of alerts
  answers ([ALERT_SOURCES.md](ALERT_SOURCES.md)). It also stays when the
  levels are too old and the map is grey.
- **The small box with "ТОТ" ("ВОТ", "occ.")** in the lower right corner tells
  what the dark part means. In the enlarged region it is there only when a part
  of that region is occupied and the list of the threats leaves room.

The territory is that of one day, written beside the check box. Newer data
comes only with a new firmware. One point of the map of Ukraine is about 5
kilometres, and land that both sides fight for counts as not occupied, so do
not use it to find the front line.

![Occupied territory](../tests/screens/map-occupied-uk.png)
![One region](../tests/screens/oblast-occupied-uk.png)

### Threat signs

"Signs of the threats" (off in a new panel) adds what NEPTUN says about the
targets now:

| Sign | Kind |
| --- | --- |
| Thick arrow down, purple | ballistic missiles |
| Narrow rocket, orange | cruise missiles |
| Bomb, white | guided bombs (КАБ) |
| Letter M, white | MiG-31K |
| Wide triangle, yellow | drones |
| Question mark | another kind, or one that NEPTUN does not know |

The map of Ukraine has room for two signs in a region, the most dangerous
first; a "+" after them means that there are more kinds. The enlarged region
names all of them.

**On the map of Ukraine a sign belongs to the whole region.** Its place there
says nothing about where the target is.

**In the enlarged region the signs stand where NEPTUN has the targets.** The
place is not exact: NEPTUN itself is unsure by 4 to 30 kilometres, one point
of the screen is 1 to 3 kilometres (less for the city of Kyiv), the outline
is simplified, and the list may be up to 5 minutes old. Two targets of
one kind close together share a sign. There is room for 12 signs, the most
dangerous kinds first. A target of which NEPTUN knows only the region is
named on the right, without a sign on the region.

Targets over the sea and missiles that NEPTUN has not placed in any region
yet have no sign. A region without a sign is not promised to be safe.

The signs have an age of their own, shown under the map. The panel asks for
the targets every 2 minutes. When a request fails, the last targets stay until
they are 5 minutes old. Then the signs disappear, the line says "targets
unknown" in yellow, and the levels of the map stay. A map without signs and
with a time beside "targets" means that the last list named no targets.

![Pictures of both views](../tests/screens/map-signs-uk.png)
![One region](../tests/screens/oblast-targets-uk.png)

The 26 areas are 24 regions, the city of Kyiv, and Crimea together with
Sevastopol (the list has one number for these two). The city of Kyiv is
drawn in its true size, so it is very small.

## On the settings page

While the map screen is on, the card "Alerts" of the Status tab shows the map
of Ukraine too, from the same levels and shapes
([LOCAL_API.md](LOCAL_API.md), `/api/view`). It is grey when the levels are
old. The signs of the threats, the enlarged region and the dots of the
occupied territory are only on the panel.

## Where the levels come from

The levels come from a list with the alerts of all regions.

- **The alert check reads such a list:** the map takes all levels from its
  answer, without an extra request. This is so while a region or district is
  checked with NEPTUN ([ALERT_SOURCES.md](ALERT_SOURCES.md)).
- **The alert check is about one place only** (Kyiv, or a region or district
  checked with the short request to siren.pp.ua)**, or alerts are off:** the map asks
  [NEPTUN](https://neptun.in.ua/) for the list itself, once a minute. The list is read as it comes and not kept: at most
  65,535 bytes and 512 records.

With the threat signs on, the panel also needs the list of targets of NEPTUN:

- **During an alert of the watched region** the panel reads that list for its
  own alert, and the map takes the kinds of all regions from the same answer.
- **At any other time** the map asks for it itself, every two minutes, with
  at most 98,304 bytes. It keeps 64 bytes of it.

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

A request for the targets follows the same rules. One that failed or broke
off keeps the last kinds until they are too old.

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
python3 tools/make_oblast_shapes.py
```

The second script makes the outlines of the single regions, the places of
the signs, and where each region is in the picture (4,539 bytes in the
firmware). The picture has the same number of points for a degree everywhere,
so a place on the Earth needs only a multiplication.

## Where the occupied territory comes from

- **Data:** [VIINA 2.0](https://github.com/zhukovyuri/VIINA), the picture
  `Figures/Maps/map_ctr_latest.png` of 2026-12-28 (commit
  `767ac4bb452b1c056deec20127b4f5ec8558193b`). It tells for every town
  and village who controls it, by the majority of several maps (DeepStateMap,
  ISW, UAControlMap, Wikipedia and reports in the news).
- **Authors:** Yuri Zhukov and Natalie Ayers (2023). "VIINA 2.0: Violent
  Incident Information from News Articles on the 2022 Russian Invasion of
  Ukraine." Washington, DC: Georgetown University.
- **Licence:** [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). It
  asks to name the source and to keep a changed version under the same
  licence. So `assets/alert_map/occupied.png` and `src/MiniOccupiedArea.h`
  are under the ODbL 1.0 too.
- **Changed:** made smaller, and the white lines between the regions filled in.

The map of DeepState itself is not used: its
[terms](https://deepstatemap.live/license-en.html) want a permission for the
use of its data.

The table in the firmware takes 740 bytes. Bring it up to date before a
release. Download the picture, then give the day that is written on it:

```
python3 tools/make_occupied_area.py --map map_ctr_latest.png --date 2026-12-28
python3 tools/make_occupied_area.py --help
```

Then change the day in the hint of the settings page, make `src/webui.h` again
and look at the new pictures of the screens (`tests/test_screens.py --update`).
`tests/alert_map_screen.cjs` fails while the two days differ.

## In the code

| File | What is in it |
| --- | --- |
| `src/MiniAlertMap.h` | levels of the areas, the rules about old levels and requests, the build flag |
| `src/MiniAlertMapStore.h` | the last good list, its age, and lists that contradict each other |
| `src/MiniAlertMapShapes.h` | the table of shapes, made by the script |
| `src/MiniAlertMapDraw.cpp` | drawing, row by row, without a picture in memory |
| `src/MiniMapViews.h` | the two views and their turns, the order of the kinds |
| `src/MiniOblastShapes.h` | the outlines of the regions, their place on the Earth and the places of the signs, made by the script |
| `src/MiniOblastOutline.h`, `src/MiniOblastDraw.cpp` | reading and drawing one region, and the signs |
| `src/MiniOccupiedArea.h` | the table of the occupied territory, made by the script |
| `src/MiniOccupied.h`, `src/MiniOccupied.cpp` | reading that table row by row |
| `src/MiniRegionNames.h` | names of the regions in three languages |
| `src/MiniClient.cpp` | `serviceAlertMap()` and `serviceMapKinds()`: the map's own requests |
| `src/MiniNameLookup.h` | ESP32 boards: the wait for the address of a server ends in time |
| `src/MiniBlockReader.h` | takes the answer from the connection in blocks, so that a very long list is read in time |

The flag `USP_MINI_ALERT_MAP=1` builds the screen in ([BUILD.md](BUILD.md)).
A build without it keeps the owner's choice in the settings, so the screen is
back after a change to a build that has it.

Tests: `tests/test_alert_map.cpp` (levels and rules, and that the panel's own
alert is the same with and without the map), `tests/test_map_views.cpp` (the
views, the kinds, the outlines and the names), `tests/test_occupied.cpp` (the occupied territory),
`tests/test_block_reader.cpp`
(a very long list, and answers that break off or come too late),
`tests/test_alert_feeds.cpp`
(the alert checks stay on time next to the map's requests),
`tests/screen_cases.cpp` (pictures) and `tests/alert_map_screen.cjs` (settings
page).
