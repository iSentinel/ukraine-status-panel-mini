# monobank rates from the project's file (Ultra, ESP8266)

On the SmallTV Ultra and the other ESP8266 panels the monobank rates do
not come from the bank itself. They come from one small file that this
project collects several times a day. This page says why, how it works and how to
look after it. The ESP32 boards (SDC2, C2, NM-TV-154, Pro) keep asking the
bank themselves.

## Why a file

- The bank's public list, `https://api.monobank.ua/bank/currency`, always
  holds all currency pairs: about 8.5 KB. It has no way to ask for three
  pairs only (their [documentation](https://monobank.ua/api-docs/monobank/publichni-dani/get--bank--currency)).
- The bank's server sends that list as one piece (one TLS record of about
  8,750 bytes). In a test from a computer on 2026-12-19 it did not make the
  piece smaller when asked for 4,096 bytes
  ([ULTRA_MONOBANK_DIAGNOSTICS.md](ULTRA_MONOBANK_DIAGNOSTICS.md)).
- The ESP8266 must hold a whole piece in memory. It has room for 4 KB next
  to the alert checks, not for 9 KB.
- Version 0.6.1 made room by taking half of the chip's fast memory for
  code. Panels then lost their connection, so 0.6.2 took monobank out
  again (issue 431, [ULTRA_MONOBANK_IRAM.md](ULTRA_MONOBANK_IRAM.md)).

The file is about 350 bytes. The panel reads it with its normal 4 KB
buffer and keeps all of its fast memory.

## How it works

1. `tools/mono_rates.py` asks the bank once and keeps the three pairs the
   panel shows: US dollar, euro and Polish zloty to the hryvnia.
2. GitHub runs it several times a day (`.github/workflows/mono-rates.yml`,
   through `tools/publish_mono_rates.py`) and publishes the file
   `monobank.json` as the only commit of the branch `rates-data` of this
   repository. How often that really happens is told under
   "How old the rates are".
3. The panel downloads it every half hour, from
   `https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/rates-data/monobank.json`,
   with the same certificate check as the fuel prices and the list of new
   versions. The request waits its turn behind the alert checks like every
   other rates request.

No server of the project is involved: the collection runs on GitHub, and
the panel reads a file from GitHub. The bank gets a few requests an hour
at most from the project in place of one from every panel.

## The file

One JSON list on one line. The first item is about the file, the others
are the bank's own items:

```json
[{"src":"monobank","t":1797480000,"v":1},
 {"currencyCodeA":840,"currencyCodeB":980,"date":1797470000,"rateBuy":45.06,"rateSell":45.4442},
 {"currencyCodeA":978,"currencyCodeB":980,"date":1797470000,"rateBuy":48.2,"rateSell":48.8},
 {"currencyCodeA":985,"currencyCodeB":980,"date":1797470000,"rateCross":11.25}]
```

| Field | Meaning |
|---|---|
| `src` | where the numbers come from: always `monobank` |
| `t` | when the bank was asked, Unix seconds |
| `v` | version of this layout: 1 |
| `currencyCodeA`, `currencyCodeB` | the pair, ISO 4217 numbers: 840 USD, 978 EUR, 985 PLN, 980 UAH |
| `date` | the bank's own time of the rate (not used by the panel) |
| `rateBuy`, `rateSell` | the bank buys and sells at these rates, hryvnias |
| `rateCross` | the cross rate, when the bank gives no buy and sell rates (the zloty) |

Limits, checked before the file is written: the bank's answer may be at
most 64 KB, the file at most 512 bytes, one item at most 200 bytes, and a
rate must lie between 0.0001 and 10,000 hryvnias. All three pairs must be
there, each once. Otherwise nothing is written and the old file stays.

## How old the rates are

The panel counts the age of the rates from `t`, the moment the bank was
asked, and not from the moment it downloaded the file. So a file that is
no longer renewed is never shown as a fresh rate:

- up to a day old: shown as usual, with the time of collection in the
  bottom line ("updated 16:15");
- older: the rates stay on the screen, grey and marked as old, like the
  rates of the other sources (owner's choice of 2026-12-23). The rates
  that a panel gets from a bank itself are marked as old after three
  hours;
- a file without `t`, or with a `t` more than five minutes ahead of the
  panel's clock, is not taken. The status page then says
  `rates file has no valid time`.

### Why a day

The file is not made every hour. GitHub starts scheduled jobs when it
has free servers and skips most of the planned starts. Measured in this
repository from 2026-12-18 to 2026-12-30 (11.6 days):

| Job | Planned | Started | Usual pause | Longest pause |
|-----|---------|---------|-------------|---------------|
| Fuel prices | 6 times a day | 3.2 times a day | 7.5 hours | 12.3 hours |
| Sports | 4, later 8 times a day | 2.7 times a day | 8.7 hours | 15.6 hours |
| Both, counted together | | 5.9 times a day | 4.6 hours | 11.9 hours |

The job of the rates itself, planned every hour, did not start once in
its first two hours. So:

- the collection is asked for more often: its own schedule has four
  starts an hour, and each run of the fuel job and of the sports job
  starts it too. Each start that happens renews the file;
- the rates of the file count as old after a day, twice the longest
  pause measured for the jobs together. With a limit of three hours the
  rates would have been marked as old for about 45 % of the time.

So the rates on the screen are usually a few hours older than the
bank's and can be half a day older. The bottom line always tells the
time they were collected.

## Is it allowed

The bank's documentation of the public list says nothing about passing
the data on. On 2026-12-30 the owner asked in the chat of the monobank
API that this documentation links to. The answers there were
that the data is public and may be collected and used freely, and that
one request from the project is better than one from every panel. Who
answered is not known for sure: other members of the chat, and one answer
that seemed to come from staff of the bank. That answer also said that a
way to ask for three pairs only will not be added: the public API is a
side project, so the file is the lasting way and not a stopgap.
The file names the bank as its source, and the panel shows the rates
under the name monobank.

## Looking after it

- The page of the job: Actions, "monobank rates". A red run means the
  bank could not be read; the file stays as it was and the panels show
  old rates when it is a day old. The same collection also runs as the
  job "rates" inside "Fuel prices" and the sports job.
- GitHub pauses scheduled jobs in a repository without activity for 60
  days and sends an e-mail first.
- If the bank stops answering GitHub's servers, run the same program on a
  computer at home once an hour (the crontab line is in
  `python3 tools/publish_mono_rates.py --help`). Both may run: before
  each push the program reads the file published at that moment and
  leaves it alone when it is as new as its own or newer, and the push
  only replaces the commit whose file it compared. So newer rates are
  never replaced by older ones.
- Try the reader without publishing:
  `python3 tools/mono_rates.py --out /tmp/monobank.json`
  or `python3 tools/publish_mono_rates.py --repo owner/name --dry-run`.
- Do not protect the branch `rates-data` and keep nothing else in it.
- A fork that collects its own file names its address with
  `-D USP_MONO_RATES_URL=...` in the build flags.

## Tests

- `tests/test_mono_rates.py`: which pairs are taken, the limits, the
  exact text of the file, publishing to a local repository.
- `tests/test_currency.cpp`: the panel's reader on that exact text, the
  time of collection and the age rules.
- `tests/mono_iram_option.cjs`: the settings page offers monobank on
  every board and says when the rates come from the file.
