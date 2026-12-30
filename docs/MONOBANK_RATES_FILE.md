# monobank rates from the project's file (Ultra, ESP8266)

On the SmallTV Ultra and the other ESP8266 panels the monobank rates do
not come from the bank itself. They come from one small file that this
project collects every hour. This page says why, how it works and how to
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
2. GitHub runs it every hour (`.github/workflows/mono-rates.yml`, through
   `tools/publish_mono_rates.py`) and publishes the file `monobank.json`
   as the only commit of the branch `rates-data` of this repository.
3. The panel downloads it every half hour, from
   `https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/rates-data/monobank.json`,
   with the same certificate check as the fuel prices and the list of new
   versions. The request waits its turn behind the alert checks like every
   other rates request.

No server of the project is involved: the collection runs on GitHub, and
the panel reads a file from GitHub. The bank gets one request an hour
from the project in place of one from every panel.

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

- up to three hours old: shown as usual, with the time of collection in
  the bottom line;
- older: the rates stay on the screen, grey and marked as old, like the
  rates of the other sources (owner's choice of 2026-12-23);
- a file without `t`, or with a `t` more than five minutes ahead of the
  panel's clock, is not taken. The status page then says
  `rates file has no valid time`.

A normal file is up to an hour old when the panel reads it. GitHub may
start the hourly job late, at busy times by up to an hour, and the panel
keeps the rates half an hour until its next request. So the rates on the
screen are usually up to an hour and a half old and at most two and a
half, which is still under the three hours.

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
  old rates after three hours.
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
