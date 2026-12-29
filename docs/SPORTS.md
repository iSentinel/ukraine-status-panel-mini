# Sport screen

The "Sport" screen of the panel shows Formula 1 and football: the next race
weekend, the result of the last race, the standings of drivers and teams,
football matches and a league table. This page says what each view shows,
where the data comes from and how to look after the collection.

It covers EVT-01, SPT-01 to SPT-04 (without the idle hide of SPT-02) of
[proposals/SPORTS_EVENTS_PROPOSAL.md](proposals/SPORTS_EVENTS_PROPOSAL.md).

## On the panel

Settings page, tab "Screens": tick "Sport and events" in the rotation list,
then choose in the card of that name what it shows and which football competition.
The screen is off in a new panel; at first it shows the next race only, as
before.

| View | What it shows |
|---|---|
| F1: next race | the next race weekend with a countdown (below) |
| F1: last result | the first five of the last race: time of the winner, then how far behind |
| F1: drivers, F1: teams | the first five of the standings and their points; until the first race of a year, those of the year before |
| Football: matches | four matches: two of the last match days with the result, two of the next ones |
| Football: table | the first five teams and their points |
| My events | your own events and those of a calendar ([EVENTS.md](EVENTS.md)) |

Each time the screen comes, it shows the next chosen view. When it is the
only screen or is pinned, the view changes after every turn: the own time
of this screen, or "Seconds per screen" when it has none. While a view is
not chosen, the panel does not download its file.

A reminder before a race or a match can be switched on in the same card
([EVENTS.md](EVENTS.md#reminders)).

Football competitions: Champions League (at first), Ukrainian clubs in the
European cups (matches only, they have no common table), Europa League,
Conference League, Premier League of England, Bundesliga. When many matches
are played on one day, those of Ukrainian clubs come first, then those of
the teams higher in the table. The table of a cup counts its league phase
only. There is no Ukrainian Premier League: no free source that allows
such use has its matches and results.

Results are not live: they come some hours after the match or the race. A
match that has begun and has no result yet is grey, because the panel does
not know if it is still played. The table is counted from the results by
points, goal difference and goals scored, without points taken away by a
league.

### The next race

```
 Формула 1                     ● ● ●
             14:05
          Australian GP
        через 2 дн 5 год
 Пт 04:30  Тренування 1
 Пт 08:00  Тренування 2
 Сб 04:30  Тренування 3
 Сб 08:00  Кваліфікація
 Нд 07:00  Гонка
     розклад від 10.03 14:37
```

- The line under the name counts down to the next session with the panel's
  own clock: "через 2 дн 5 год" (more than a day), "через 5 год 12 хв",
  "через 12 хв". Part of a minute counts as a whole minute.
- Sessions that have started are grey; the next one is in the accent
  colour. A sprint weekend shows sprint qualifying and sprint in place of
  the second and third practice.
- The screen only says when a session is planned to start. It never says
  that a session is running or finished: the calendar has no live data.
  Once the race has started, the line says "сесій більше немає" (no
  sessions left), and three hours after the race start the next weekend
  is shown.
- Between seasons, when no race is planned yet, the screen says
  "гонок поки немає" (no races planned).
- While the clock of the panel is not set yet, no countdown is shown.
- The bottom line says when the calendar was collected. A calendar older
  than two days is marked as old (yellow) and stays on the screen: a race
  may have been moved or cancelled in the meantime, so check the date of
  the calendar in that line.

The screen can also be shown at once from the web page (the ▶ button in
the rotation list) or with `POST /api/screen` and `page=sports`
([LOCAL_API.md](LOCAL_API.md)). `/api/status` tells how the last download
went: `miniSportsError` ("" after a good answer, "disabled" while no view
needs the calendar), `miniSportsHttp`, and after a good answer
`miniSportsTime` (when the file was made) and `miniSportsWeekends` (0 to
2). The tables of Formula 1 and the football file have the same:
`miniF1TablesError`, `miniF1TablesHttp`, `miniF1TablesTime` and
`miniFootballError`, `miniFootballHttp`, `miniFootballTime`.

## How it works

1. The panel is too small to read a whole season calendar, so a small
   program does it: `tools/sports_events.py`.
2. GitHub runs that program every three hours
   (`.github/workflows/sports-events.yml`). It asks the
   [Jolpica F1](https://github.com/jolpica/jolpica-f1) service for the
   races of this year and of the next one (two requests a run), keeps the
   next two race weekends that are not over yet and writes one small file,
   `sports.json`. Before writing, it checks the weekends by the same rules
   the panel uses (no more than 400 days from now, sessions in order, the
   second weekend after the first race, no repeated round even if written
   as "1" and "01"). If a rule fails, it stops with an error and the old
   file stays as it was. A second program, `tools/sports_tables.py`, makes
   the other files: `f1-tables.json` (Jolpica F1, up to four requests) and
   `football-ucl.json`, `-uel`, `-uecl`, `-pl`, `-bl1` and `-ua`
   ([OpenLigaDB](https://www.openligadb.de/), eight requests). The job
   publishes them all as the only commit of the branch `sports-data` of
   this repository. A file that cannot be made stays as it was; the others
   are renewed and the job ends as failed, so the failure is seen.
   When the published files cannot be read, the job stops and changes
   nothing.
3. The panel downloads that file about every six hours, from
   `https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/sports-data/sports.json`,
   with the same certificate check as the list of new versions and the
   fuel prices. On the ESP8266 it loads only the root that the server
   uses today (ISRG Root X1), as the weather does: that leaves about
   1.8 KB more memory for the secure connection, which the Ultra needs
   after some hours of work. If the server ever sends a chain that root
   cannot check, the next request (only that one) loads the full list.
   After a failed download it tries again in 10 minutes, then after longer
   and longer pauses, up to an hour (at once in an hour after "no access"
   or "too many requests", 403 or 429); the calendar it has stays on the
   screen.

The other files are asked in the same way, one at a time: the tables of
Formula 1 every six hours, football every three. When several files
are due, the one that waits longest comes first, so a file that always
fails does not hold up the others. Panels with an older
firmware ask only for `sports.json`, which has not changed.

No server of the project is involved. The panel asks for the file only in
a free moment, after the alerts and the weather, like the other low
priority data; it never delays an alert.

## The file

```json
{"v":1,"t":1804680000,"src":"Jolpica F1 (jolpi.ca), CC BY-NC-SA 4.0","f1":[{"r":1,"n":"Australian GP","s":[["fp1",1804815000],["fp2",1804827600],["fp3",1804901400],["q",1804914000],["race",1804996800]]}]}
```

| Field | Meaning |
|---|---|
| `v` | version of the format, now 1 |
| `t` | when the file was made, Unix time in seconds |
| `src` | source and licence of the data (the panel does not read it) |
| `f1` | up to two race weekends, the nearest first; an empty list between seasons |
| `f1[].r` | round of the season, 1 to 40 |
| `f1[].n` | name of the weekend, 1 to 24 plain Latin letters, digits and signs ("Grand Prix" is written "GP", "São Paulo" as "Sao Paulo") |
| `f1[].s` | up to five sessions, `[name, start]`, in the order they start; the start is Unix time in seconds (UTC) |

Session names: `fp1`, `fp2`, `fp3` (practice 1 to 3), `sq` (sprint
qualifying), `spr` (sprint), `q` (qualifying), `race`. The race is always
the last session. A session whose start time is not known yet is left
out.

The panel takes the file whole or not at all. It refuses a file of another
version, a file made later than tomorrow by its clock, more than two
weekends, weekends out of order, and a weekend with a name it cannot show,
a round outside 1..40, no session or more than five, an unknown session,
the same session twice, sessions out of order, a last session that is not
the race, or a start more than 400 days away from the file's own time.
The file is about 300 bytes; the panel reads at most 2048 bytes. After a
refused file the calendar it had stays.

## The files of tables and matches

```json
{"v":1,"t":1800000000,"src":"Jolpica F1 (jolpi.ca), CC BY-NC-SA 4.0","race":{"n":"Sao Paulo GP","rows":[["Norris","1:26:07.469"],["Perez","+1 lap"]]},"drivers":{"n":"2026","rows":[["Norris","423.5"]]},"teams":{"n":"2026","rows":[["Haas","833"]]}}
{"v":1,"t":1800000000,"src":"OpenLigaDB (openligadb.de), ODbL 1.0","table":{"n":"2026/27","rows":[["Arsenal","4"]]},"m":[[1799834400,"Shakhtar","Chelsea",0,0],[1800363600,"Arsenal","Milan"]]}
```

| Field | Meaning |
|---|---|
| `v`, `t`, `src` | as in `sports.json` |
| `n` | title of a table, 1 to 24 plain Latin letters, digits and signs |
| `rows` | up to five rows, `[name, value]`, both text: a name of up to 16 letters, a value of up to 12 |
| `m` | up to four matches in the order they start: `[start, home, away]`, and once a match is over also the goals of both, 0 to 99; a team has up to 12 letters |

A file is taken whole or not at all, like the calendar, and is far below
the limit of 2048 bytes. The panel keeps its content in memory only while
one of its views is chosen (about 530 bytes for Formula 1, 330 for
football).

Alerts come first: when two alert checks in a row could not start for lack
of memory, the panel drops the content of all three files at once and
downloads them again half an hour later. One such check alone, for example
while the web page is opened in several tabs, changes nothing. Until then these views have no data, and
`/api/status` says `paused: alert checks need the memory` in their error
fields. A download that itself found too little memory changes nothing on
the screen and is tried again in 10 minutes.

## Running it by hand

```
pip install loguru
python3 tools/sports_events.py --out sports.json
python3 tools/sports_events.py --out sports.json --pages saved/ --now 1804680000
python3 tools/sports_events.py --help
python3 tools/sports_tables.py --out publish/
python3 tools/sports_tables.py --out publish/ --only f1 ucl
python3 tools/sports_tables.py --help
```

`--pages <folder>` reads saved answers of the service (`2027.json`,
`2028.json`, ...) in place of the service; `--now` sets the time the
program takes as now.

Nothing is written, and the program ends with exit code 1, when:

- a season cannot be read, or its list is cut (fewer races than the
  service's own count);
- a race of the list is not what the program knows: not an object, a
  field missing or not text, a round outside 1..40 or twice in a season,
  another season, a day it cannot read, a session that is not an object;
- one of the next two races that are not over has no usable schedule, for
  example its start time is not known yet. The program does not skip such
  a race, because the panel would then show a later race as the next one.
  The log names the race. The old file stays; when the service adds the
  time, the next run publishes again.

An empty season list is good: the season is not planned yet.

The checks:

- `python3 tests/test_sports_events.py`: the collector, on hand-made
  season lists (no service is asked).
- `tests/test_sports.cpp`: the panel's reader, the choice of the weekend,
  the next session and the countdown text (run by `tools/run_host_tests.py`).
  It also reads `tests/sports_sample.json`, a file the collector writes in
  its own test, so the two sides always agree on the format.
- `python3 tests/test_sports_tables.py` and `tests/test_sports_tables.cpp`:
  the same two sides for the tables and matches, with the samples
  `tests/samples/f1-tables.json` and `tests/samples/football-ucl.json`
  (written again with `--update`).
- `tests/sports_screen.cjs`: the row and the cards of the settings
  page (run by `tools/run_web_tests.py`).

## When the screen says "немає даних" (no data)

The panel has no calendar yet.

- Look at `miniSportsError` and `miniSportsHttp` in `/api/status`. A 404
  means the branch `sports-data` does not exist yet: the job has not run
  since it was added. Run it by hand on the Actions tab ("Sports calendar"
  -> "Run workflow").
- The log of the "Sports calendar" job names the season it could not read.
  The service is run by volunteers and may be down for a while; the next
  run tries again. GitHub pauses scheduled jobs of a repository without
  activity for 60 days; switch the job back on on the Actions tab.

## Rules of the service

- Every file names its source and licence in its own field `src`.
- The service asks every program to send its own name: the collector
  sends `usp-mini-sports/1.0` and the address of this repository.
- Its limits are 4 requests a second and 500 an hour; the two collectors
  make up to six requests every three hours.
- Its terms of use allow free non-commercial use. Its data is shared under
  the licence
  [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/):
  the file `sports.json` holds data of Jolpica F1, is shared under the
  same licence and may not be sold. Source: Jolpica F1,
  https://github.com/jolpica/jolpica-f1.
- OpenLigaDB is run by volunteers and needs no key. Its data is under the
  [Open Database License](https://www.openligadb.de/lizenz) (ODbL): the
  football files are shared under the same licence and name their source.
  The collector asks it eight times every three hours.
- The terms of Jolpica F1 were read on 17.12.2026, those of OpenLigaDB on
  24.12.2026. They can change; read them again
  before widening the use (more requests, more data, another kind of use).

## Build without the screen

Every published build has the screen.

A build with `-D USP_MINI_SPORTS=0` has no sports screen: it never asks
for the file and the web page hides the row. A fork that collects its own
files names their address with `-D USP_SPORTS_URL=...` (the calendar) and
`-D USP_SPORTS_BASE=...` (the folder of the other files, with "/" at the
end; see `src/MiniSports.h`). For a check on a device, `-D USP_SPORTS_POLL_MIN=...`
sets another wait between downloads than 360 minutes (from 5 to 1440
minutes); a published build never sets it, `tests/test_sports_boards.py`
checks that no build in `platformio.ini` does. `tools/build_release_set.py` also
stops when `PLATFORMIO_BUILD_FLAGS` or `PLATFORMIO_BUILD_SRC_FLAGS` sets
any of them, and refuses an image built with them (a test image left
in `.pio/build`): such an image holds the text `USP-SPORTS-CUSTOM-BUILD`
(`/api/status` shows it as `miniSportsCustom`), and an image with the
screen must hold the exact published address. Build a test image in its
own folder (`PLATFORMIO_BUILD_DIR`) and record it apart from release
files. See also [BUILD.md](BUILD.md).

## Screen order

The screen is number 12 (bit 4096 of `miniScreens`, name `sports`). A
saved screen order of an older firmware (eleven entries) gets it at the
end; see [SCREEN_ORDER.md](SCREEN_ORDER.md).
