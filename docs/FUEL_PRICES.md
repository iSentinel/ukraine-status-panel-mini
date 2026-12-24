# Fuel prices

The "Fuel" screen of the panel shows what a litre of petrol A-95, diesel
and gas costs at several filling station chains of Ukraine. This page says
where the numbers come from and how to look after the collection.

## How it works

1. The panel is too small to read the web sites of the chains itself, so a
   small program does it: `tools/fuel_prices.py`.
2. GitHub runs that program every four hours
   (`.github/workflows/fuel-prices.yml`). It writes one small file,
   `fuel.json`, together with `fuel-average.json` when available, and
   publishes them on the branch `fuel-data` of this repository (`tools/publish_fuel_prices.py` does the round:
   collector, merge with the file published now, publication).
3. The panel downloads that file about every three hours, from
   `https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/fuel-data/fuel.json`,
   with the same certificate check as the list of new versions.

No server of the project is involved: the collection runs on GitHub, and
the panel reads a file from GitHub. One chain needs a helper at home, see
"A chain that does not answer GitHub" below.

## On the panel

Settings page, tab "Screens": tick "Fuel prices" in the rotation list and
choose up to four rows in the card "Fuel prices": chains, and the row
"Average" (all of Ukraine, see below). The screen has one row per choice
and three columns: A-95, diesel, gas. The bottom line says
when the prices were collected. While the screen is switched off the
panel does not download the file; the chosen chains stay saved.

Prices older than 36 hours are grey and marked as old. They stay on the
screen however old they get, until newer ones come. A chain the file does
not have shows dashes.

The prices are the average of each chain, as its own site shows them. The
price at one filling station can differ.

## Cost of running a generator

The settings page (tab "Rates", card "Fuel prices") also counts what a
generator costs to run. Type how many litres an hour it burns (its manual
says it; at half load it is less), how many hours and which fuel. The page
multiplies them by the price of a litre at every chain the panel has
prices for, and rounds the cost to whole hryvnias, because the
consumption is never more exact than that.

- The prices are the panel's own (`miniFuelPrices` in
  [docs/LOCAL_API.md](LOCAL_API.md)), so the fuel screen must be on for
  the panel to have them. Without prices, consumption or hours the page
  shows no cost, only what is missing.
- A chain older than 36 hours is grey and marked as old, as on the screen.
- The three values stay in the browser that typed them (`localStorage`),
  not on the panel and not in its backup.
- The panel itself does nothing new: no extra requests, no screen, no
  setting. It only adds the prices it already has to its status reply.
- NM-TV-154 builds have neither the fuel screen nor this calculator: its
  program slot has no room left for them (docs/BUILD.md).

## The chains

| Name in the file | Chain | Page that is read |
|---|---|---|
| `wog` | WOG | https://wog.ua/ua/fuels/ |
| `okko` | OKKO | https://www.okko.ua/fuels |
| `klo` | KLO | https://www.klo.ua/ |
| `bvs` | BVS | https://bvsua.com/ |
| `marshal` | Marshal | https://marshal.ua/wp-json/wp/v2/pages?slug=products |
| `autotrans` | Autotrans | https://autotrans.ua/ |

A chain is in this list only when its `robots.txt` allows a program to read
the price page and its published rules do not forbid it (checked on
14.12.2026). Before every reading the program asks `robots.txt` again and
skips a chain that no longer allows it. A site without `robots.txt`
(answer 404 or 410) has no rules and is read. Any other error on
`robots.txt`, such as "no access" (401, 403), "too many requests" (429) or
"the site is down" (5xx), means the price page is not read this time; the
next run asks again. An answer longer than 2 MB (512 KB for `robots.txt`)
is not read at all.

Left out on purpose:

- **SOCAR**: its terms of use forbid any use of the site's content without
  written permission.
- **UPG**: the prices come through an address that its `robots.txt` closes
  to programs.
- **Avias**: the site did not open.
- **Minfin** (a site that collects the prices of all chains): its rules
  forbid reading by programs.

WOG publishes rules for its loyalty application that forbid automatic
programs "for access to the services". They speak about the application,
not about the public price page, so WOG stays in the list. To take a chain
out, delete its line from `CHAINS` in `tools/fuel_prices.py`.

Each site gets two requests per run (its `robots.txt` and the price page):
twelve small requests a day.

## The file

```json
{"v":1,"t":1797260000,"n":{"wog":{"t":1797260000,"a95":8190,"dp":9490,"lpg":5990}}}
```

| Field | Meaning |
|---|---|
| `v` | version of the format, now 1 |
| `t` | when the file was made, Unix time in seconds |
| `n` | the chains, by the names of the table above |
| `n.<chain>.t` | when this chain was read last |
| `a95`, `dp`, `lpg` | price of a litre of petrol A-95, diesel and gas in kopecks: 8190 is 81.90 UAH. A fuel the chain does not sell is absent |

Only the plain fuels are taken: branded petrol and diesel (Mustang, Pulls,
Ventus, EVOX, PRO and the like), A-92, A-98, A-100, methane and AdBlue are
skipped.

A chain that cannot be read keeps its last prices for a day and is then
left out of the file. The kept prices keep their own time `n.<chain>.t`,
the time they were really read. A kept chain whose time is not a whole
number, is in the future or is older than a day is dropped, and the other
chains are written as usual. When no chain at all can be read, `fuel.json`
is not changed (see the next section for the average) and the run fails;
the panel then shows the prices as old (after 36 hours) and keeps them
on the screen. The panel counts the age of
each chain from its own `n.<chain>.t`: a kept chain is grey beside fresh
ones once it is 36 hours old, and a
chain without a usable `t` is not shown. The bottom line of the screen
gives the time the file was made.

## The average of Ukraine (second source)

The row "Average" ("Середня", "Средняя"; on the screen the short names
"Серед.", "Средн." and "Average", so that they fit before the prices)
shows the average price of a litre over all filling stations of Ukraine
for the day. It comes from the
open data of AZS24 (https://azs24.com.ua/vidkryti-dani/), licence
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/): the file
`tsiny-ukraina.csv`, one row per day and fuel with the lowest, the
average and the highest price and the number of station prices counted.

- `tools/fuel_average.py` reads that file once per run (with the same
  `robots.txt` check and the same 2 MB limit as the chains; the file is
  about 45 KB and grows by about 3 KB a week) and takes, for A-95 (`a95`),
  diesel (`dp`) and gas (`gaz`), the average of the newest day.
- A day with fewer than 100 station prices is not used yet: right after
  midnight the new day has only a few. The day before is shown until then.
- Data more than two days old (by the calendar in UTC) is not used: the
  site has then stopped updating the file. A day later than today (UTC)
  is not used either; it cannot be complete yet.
- A row whose price is not a number or is outside 5..200 UAH is skipped
  before the newest day is chosen, so a broken new row never hides a good
  older one.
- The time `t` of the record is the start (00:00 UTC) of the day the
  averages are about, the oldest day when the fuels come from different
  days, and not the time of the collection (that is the `t` of the file).
  So when the site stops updating, the same day read again keeps its old
  time and the row turns grey and then disappears on the panel by the
  usual rules.
- Branded fuels (A-95+, DP+), A-92, A-98 and methane are skipped, as for
  the chains.

An average over all stations is not the price of any chain, so it is
never put into `fuel.json`. It is a file of its own, `fuel-average.json`,
on the same branch `fuel-data`, in the same shape, with one record `ua`
and the source of the numbers in `src`:

```json
{"n":{"ua":{"a95":8165,"dp":9110,"lpg":4290,"t":1797465600}},"src":"AZS24 (azs24.com.ua), CC BY 4.0","t":1797480000,"v":1}
```

The publisher (`tools/publish_fuel_prices.py`) runs both collectors and
publishes both files in one commit. When the average cannot be read it
keeps its last value while its time `t` is less than 72 hours old. `t` is
the start of the day of the data, so that is to the end of the second day
after it: exactly as long as the same day would still be taken from the
site (see "Data more than two days old" above). Then the file is left out
and the panel keeps what it has. The kept average keeps its `t`, so the
panel shows it as old after 36 hours, and every firmware with the row
"Average" accepts it (their own limit is a week). A chain is kept for a
day, because its time is the moment of reading, not the start of a day.

When no chain at all can be read but the average was read now, only the
average is renewed: the commit holds the new `fuel-average.json` and the
published `fuel.json` again, byte for byte (left out when the branch has
no usable one). The run still ends with exit code 1, so the failure of
the chains is seen on the Actions tab. "Read now" means that
`tools/fuel_average.py` succeeded with its own checks (at least 100
station prices, not older than two days, no day in the future); an
average only kept from the published file never causes a publication on
its own. When neither the chains nor the average can be read, nothing is
published.

Every build with the fuel screen offers the row; NM-TV-154 has no fuel
screen at all (docs/BUILD.md).

The collector accepts the AZS24 CSV with or without a UTF-8 byte order mark.
If the published files contain no usable average after the fallback check,
GitHub Actions shows a warning in the log and the run summary. Chain prices
can still be published independently.

The panel downloads `fuel-average.json` only while the row "Average" is
chosen, about every three hours, as a separate request after the file of
the chains (each in its own free moment between the alert checks). The
row has a grey name, so it is not taken for a chain, and the same age
rule: grey after 36 hours. The settings page names
the source and the licence beside the choice.

AZS24 asks for the source to be named: "Джерело: АЗС24 (azs24.com.ua)".
The settings page, `THIRD_PARTY_NOTICES.md`, the README files and the
field `src` of the file do that. Its terms of use allow automatic
downloading through the interfaces made for it (the open data files are
one) within reasonable frequency: here it is one request (plus
`robots.txt`) per run.

## Running it by hand

```
pip install loguru
python3 tools/fuel_average.py --out fuel-average.json
python3 tools/fuel_average.py --out fuel-average.json --csv saved.csv
python3 tools/fuel_prices.py --out fuel.json
python3 tools/fuel_prices.py --out fuel.json --only wog,okko
python3 tools/fuel_prices.py --help
```

`--pages <folder>` reads saved pages (`wog.html`, `okko.html`, ...) in
place of the sites; this is how a changed reader is tried without asking a
site again and again.

The checks are in `tests/test_fuel_prices.py` and
`tests/test_fuel_average.py` (hand-made pieces of pages and of the CSV, no
site is read): `python3 tests/test_fuel_prices.py`,
`python3 tests/test_fuel_average.py`. The reader of the panel is checked
by `tests/test_fuel.cpp`.

The whole round (collector, merge with the file published now,
publication) without pushing:

```
python3 tools/publish_fuel_prices.py --repo iSentinel/ukraine-status-panel-mini --dry-run
```

## When a chain disappears from the screen

The log of the "Fuel prices" job on the Actions tab names the chain ("no
prices found on the page") and says what the site answered: the length of
the page, its title and its first words. The usual reasons:

- **The site changed its page** and the reader no longer finds the prices.
  Save the page, correct the reader of that chain in
  `tools/fuel_prices.py`, add the new layout to the test, and run the job
  by hand ("Fuel prices" -> "Run workflow").
- **The site shows no prices at the moment.** BVS, for example, shows
  prices for the current date only, and for some hours after midnight its
  price block is empty. Nothing to do: the chain keeps its prices from the
  file before for a day.
- **The site does not answer GitHub's servers** (an empty page, 0
  characters). See the next section.

## A chain that does not answer GitHub

WOG answers GitHub's servers with an empty page (seen on 2026-12-15),
while the same request from a home network in Ukraine gets the usual page.
The collector does not try to get around that. Instead the same program
runs on a timer on a computer at home, where the site answers:

```
47 */6 * * * cd /path/to/repository && python3 tools/publish_fuel_prices.py --repo iSentinel/ukraine-status-panel-mini >> ~/fuel-prices.log 2>&1
```

That computer reads all chains and publishes the file. The job on GitHub
goes on every four hours: it reads the chains that answer it and keeps the
prices of the others from the file before, for a day. So WOG stays in the
file as long as the home computer has run within the last day; when it is
off for longer, the WOG row shows dashes until it runs again.

### Keep the home publisher current

Both publishers must use the current version of the script. Older copies
that only write `fuel.json` can replace the whole `fuel-data` branch and
remove `fuel-average.json` even after a successful GitHub run. A lease
protects against simultaneous pushes, not against a later obsolete writer.

Use a dedicated, clean checkout on `main`. Before enabling the timer,
check its revision and run `git pull --ff-only origin main` in that
checkout. Do not force-reset a checkout containing local work. Update the
timer command so that a failed fast-forward stops publication, e.g.:

```text
47 */6 * * * cd /path/to/repository && git pull --ff-only origin main && python3 tools/publish_fuel_prices.py --repo iSentinel/ukraine-status-panel-mini >> ~/fuel-prices.log 2>&1
```

Each new data commit identifies the publisher (GitHub Actions or local)
and its checkout revision in the commit body (unknown when unavailable).
The log names the published commit and the files it contains. No host
name, token or credentials are included. If the average disappears,
compare the latest data commit time and files with the GitHub run and
the home timer log before changing the CSV reader. Verify both publishers
sequentially: after each successful run, the branch must still contain
both files while the average is within its retention window.

The home computer needs git with the right to push to the repository,
Python 3.8+ and loguru. The timer above runs at 47 minutes past, away
from the job on GitHub (17 minutes past).

### When both run at the same moment

GitHub often starts scheduled jobs late, so the two can still meet. The
publisher is made for that:

1. It reads the sites first.
2. Then it fetches the commit that is published at this moment and merges
   its file with the new prices, chain by chain: the newer record of a
   chain wins, an older one never replaces it.
3. It pushes with `--force-with-lease`, naming the commit it replaces.
   When the other computer has published in the meantime, git refuses the
   push. The publisher then fetches the newer commit, merges again (it
   does not read the sites again) and tries once more, three tries in all.
   It never falls back to a plain `--force`.

When the branch cannot be reached at all, nothing is published and the
old file stays. The tests in `tests/test_publish_fuel_prices.py` run two
publishers against a local repository that stands in for GitHub.

The time of the file `t` is the time of the run, or the time of its
newest chain when that is later (a computer whose clock runs a little
ahead), because the panel skips a chain that is newer than its file.

## Adding a chain

1. Check the chain's `robots.txt` and its terms of use: both must allow
   reading the price page by a program.
2. Add a reader function and a line in `CHAINS` (`tools/fuel_prices.py`),
   and a page piece with the expected prices to the test.
3. The panel shows only the chains it knows (`src/MiniFuel.h`): add the
   chain there too, at the end of the list, and to the settings page.

## Notes for the owner of the repository

- GitHub runs scheduled jobs only from the `main` branch, so the first
  file appears after this workflow is merged. The first run can be started
  by hand from the Actions tab.
- The branch `fuel-data` is replaced on every run (one commit, no
  history, the files `fuel.json` and `fuel-average.json`). Do not protect
  it and do not keep anything else there.
- GitHub pauses scheduled jobs in a repository without activity for 60
  days. It sends an e-mail first; the Actions tab has a button that
  switches the job back on.
- A fork that publishes its own files has to change the addresses in
  `src/MiniFuel.h` (`USP_FUEL_URL`, `USP_FUEL_AVERAGE_URL`).

The page readers follow the ones of
[ukraine-fuel-prices](https://github.com/serg-ill/ukraine-fuel-prices)
(MIT licence), see `THIRD_PARTY_NOTICES.md`.

### AZS24 collector diagnostic evidence

Every successfully parsed average CSV is described by a single bounded
`AZS24 evidence:` log line: UTC reference date, SHA-256 of the decoded
text re-encoded as UTF-8, total rows, unsupported fuel rows, malformed
tracked rows and fixed per-fuel counts of eligible, insufficient sample,
stale and future rows. Rejection counts may overlap. The newest valid
row date and maximum station-price count on that day are also recorded.
No CSV text or credentials are written. This makes repeated downloads
and rejected data windows distinguishable without weakening the existing
100-price and two-day rules, changing the published schema or the fallback.

### When the average is not read

The log of the run says what came instead of the expected file:

```
average prices not read: the file has no column date, fuel, avg_uah, prices_count (HTTP status 200, type 'text/plain', 17 bytes received, length announced: '17'; 17 characters, title '', starts with 'Too many requests')
```

- The first part is the reason, the brackets describe the answer: the HTTP
  status, the type, how many bytes came and how many the site announced,
  the title of a web page and at most 200 first visible characters.
- An error status such as 403 or 429 is named by itself: `average prices
  not read: HTTP Error 429: Too Many Requests`.
- `the answer was cut short` means that fewer bytes came than the site
  announced. Such an answer is not used even when its rows look good: the
  newest day may be in the lost part. The same holds for the page of a
  chain, `robots.txt` and the answers of the sports collector.
- `broken answer` means that an answer sent in chunks ended too early or
  that the answer was not valid HTTP.
- `unknown text encoding` means that the site named an encoding the
  program does not know.

When the published prices cannot be kept either, the next line gives the
reason:

```
ua: the previous prices are not kept: they are 72.5 hours old, the limit is 72 hours
```

The age of the average is counted from the start of its day (00:00 UTC),
not from the time it was read. `ua` is the name of the average; the same
line is written for a chain, with its limit of 24 hours.
