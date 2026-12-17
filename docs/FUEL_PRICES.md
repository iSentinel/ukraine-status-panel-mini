# Fuel prices

The "Fuel" screen of the panel shows what a litre of petrol A-95, diesel
and gas costs at several filling station chains of Ukraine. This page says
where the numbers come from and how to look after the collection.

## How it works

1. The panel is too small to read the web sites of the chains itself, so a
   small program does it: `tools/fuel_prices.py`.
2. GitHub runs that program every four hours
   (`.github/workflows/fuel-prices.yml`). It writes one small file,
   `fuel.json`, and publishes it as the only file of the branch `fuel-data`
   of this repository (`tools/publish_fuel_prices.py` does the round:
   collector, merge with the file published now, publication).
3. The panel downloads that file about every three hours, from
   `https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/fuel-data/fuel.json`,
   with the same certificate check as the list of new versions.

No server of the project is involved: the collection runs on GitHub, and
the panel reads a file from GitHub. One chain needs a helper at home, see
"A chain that does not answer GitHub" below.

## On the panel

Settings page, tab "Screens": tick "Fuel prices" in the rotation list and
choose up to four chains in the card "Fuel prices". The screen has one
row per chain and three columns: A-95, diesel, gas. The bottom line says
when the prices were collected. While the screen is switched off the
panel does not download the file; the chosen chains stay saved.

Prices older than 36 hours are grey and marked as old; after a week they
are hidden. A chain the file does not have shows dashes.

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
- A chain older than 36 hours is grey and marked as old; after a week it
  is left out, as on the screen.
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
chains are written as usual. When no chain at all can be read, nothing is
published and the old file stays; the panel then shows the prices as old
(after 36 hours) and hides them after a week. The panel counts the age of
each chain from its own `n.<chain>.t`: a kept chain is grey beside fresh
ones once it is 36 hours old, its row shows dashes after a week, and a
chain without a usable `t` is not shown. The bottom line of the screen
gives the time the file was made.

## Running it by hand

```
pip install loguru
python3 tools/fuel_prices.py --out fuel.json
python3 tools/fuel_prices.py --out fuel.json --only wog,okko
python3 tools/fuel_prices.py --help
```

`--pages <folder>` reads saved pages (`wog.html`, `okko.html`, ...) in
place of the sites; this is how a changed reader is tried without asking a
site again and again.

The checks are in `tests/test_fuel_prices.py` (hand-made pieces of pages,
no site is read): `python3 tests/test_fuel_prices.py`.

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
  history). Do not protect it and do not keep anything else there.
- GitHub pauses scheduled jobs in a repository without activity for 60
  days. It sends an e-mail first; the Actions tab has a button that
  switches the job back on.
- A fork that publishes its own file has to change the address in
  `src/MiniFuel.h`.

The page readers follow the ones of
[ukraine-fuel-prices](https://github.com/serg-ill/ukraine-fuel-prices)
(MIT licence), see `THIRD_PARTY_NOTICES.md`.
