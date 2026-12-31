# Where the alerts come from

This page says which service the panel asks for air alerts, how often, and
what happens when a service does not answer. The panel is not an official
warning system: always check the official notifications too.

| Place chosen in the settings | Alerts | When that service fails | Kinds of targets |
| --- | --- | --- | --- |
| Kyiv city | Kyiv Digital | [siren.pp.ua](https://github.com/PaulAnnekov/uasiren) | Kyiv Digital; ballistic missiles also from [alerts.in.ua](https://alerts.in.ua/) |
| Any other region or district | siren.pp.ua | [NEPTUN](https://neptun.in.ua/) | NEPTUN |
| Districts that siren.pp.ua does not know | NEPTUN | no second service | NEPTUN |

siren.pp.ua passes on the data of the official UkraineAlarm service. It does
not know the districts of Crimea and four districts of Luhansk region
(Alchevsk, Dovzhansk, Luhansk and Rovenky).

**The short request.** One person runs siren.pp.ua and pays for its traffic.
The author made a request for these panels that gives only the alerts of one
region or district, with those of the districts and communities in it, and
allows it as the main source, once in 10 seconds and without compression
([the answer](https://github.com/PaulAnnekov/uasiren/issues/25)):

```
https://siren.pp.ua/uasiren/v1/regions/19/alerts?scope=all
```

For a district the answer also has the alert of its whole region. The
answers seen on 29 December 2026 were 2 to 3,164 bytes long.

The cities of Zaporizhzhia, Mykolaiv and Kharkiv stand next to the regions in
the official list. The short answer has their alerts in the answers of their
region and district.

`miniAlertSource` in `/api/status`, and "Alert source" on the settings page,
name the service that is in use now.

## Ballistic missiles in Kyiv

Kyiv Digital often names only "missile" while the Air Force warns of
ballistic missiles. So during an alert in Kyiv the panel also reads the public
report of alerts.in.ua (`https://api.alerts.in.ua/v3/alerts/active.md`, no key
is needed). It uses one thing from it: a line about ballistic missiles that
names the city of Kyiv, in section 4, "Threat activity". The alert screen then
turns purple and names ballistic missiles besides the causes of Kyiv Digital.

- **The report never starts, ends or delays an alert.** Only Kyiv Digital, or
  siren.pp.ua in its place, does that. A request starts only when it fits before the next alert check.
- The panel asks about once in 30 seconds, a minute after a failed request and
  two minutes after the answer "too many requests" or "forbidden", also when a
  new alert starts meanwhile. It stops
  asking as soon as ballistic missiles are named, by either service. Without
  an alert in Kyiv it never asks.
- It names the time of the report it already has (`If-Modified-Since`); an
  unchanged report comes back as an empty answer 304. It stops reading after
  section 4.
- On the ESP8266 the panel asks this server for its RSA certificate. The server
  has two, and the chip needs more than 5.3 seconds to connect with the other
  one (P-384), while an alert check runs every 10 seconds.
- A line counts when it is at most 10 minutes older than the alert. Kyiv
  Digital gives the date and time when the alert began, the report gives its
  own. A line without a date is of the day of the report; a line of an earlier
  day has a date.
- Only a line of the known form counts: the time, "ballistic missiles" (also
  "in flight" or with the number tracked), "over", and the city of Kyiv as one
  of the places. Any other line is left out.
- **The mark stays until the alert ends.** A line that disappears from the
  report is not an all-clear: old lines are left out after some time. When the
  panel missed the all-clear, for example without a network, it knows the next
  alert by the number of alerts that Kyiv Digital counts (`total_alerts`).
  In the answers saved on 28 and 29 December 2026 it grew by one with each
  alert, at its start, and not at the all-clear. What it does when a cause is
  added during an alert has not been seen yet.
- When the report does not come, is cut off or has another form, the screen
  keeps the colour given by Kyiv Digital. `miniAlertBallisticError` in
  `/api/status` says why.

Known limits:

- A red screen does not mean that there are no ballistic missiles. In the
  alert of 28 December 2026, 19:40, only an unofficial channel wrote about
  them, without naming Kyiv, and the panel would have stayed red.
- The report is a text for people. Its form may change without notice.
- alerts.in.ua allows its API 8 to 10 requests a minute from one Internet
  address, 12 at most. All panels at one address share this. One panel makes
  about two requests a minute, only during an alert.

**The terms of alerts.in.ua**, read on 28 December 2026. The service calls the
report open and safe to read without a key
([llms.txt](https://alerts.in.ua/llms.txt)). The
[rules of its API](https://devs.alerts.in.ua/) ask public services to go
through a server of their own and make an exception for physical devices that
cannot do that. They forbid use in critical infrastructure. No separate
rules for the report were found, and the authors were not asked.

## The usual check

- The panel asks once in 10 seconds, so 6 times a minute. siren.pp.ua allows
  50 requests a minute from one Internet address.
- While siren.pp.ua is in use, the panel sends with each request the mark
  (`ETag`) of the answer it already has. While nothing has changed, the
  service answers "not changed" (code 304) without the list.
- An empty answer of siren.pp.ua means that the place has no alert.
- With the alert map on, the panel asks NEPTUN once a minute for the levels of
  all regions, because the short answer does not have them
  ([ALERT_MAP.md](ALERT_MAP.md)).
- At most 65,535 bytes of an answer are read, as they come, without keeping
  them. The time limits are the same as for every alert check.

## When the first service fails

- After a failed check the next one goes to the second service, about 5
  seconds later. Failed means: no answer, an error code, a list that is damaged
  or cut off, a list with an unknown place or a damaged date, an answer of
  siren.pp.ua that names another place, or a copy that the service itself
  calls older than a minute.
- The first service is tried again after 2 minutes, or sooner when the second
  one fails as well. After the answer "too many requests" or "forbidden" a
  service gets no alert check for 2 minutes, also when the region is changed in
  the settings. When both services asked for this pause, no check starts until the first
  of the two pauses is over. The alert then shows as old, not as ended.
- For Kyiv siren.pp.ua is asked twice, 5 seconds apart, before the panel goes
  back to Kyiv Digital: in the checks of 25 to 30 December 2026 it was often
  silent for about 16 seconds, mostly in the first minute of an hour.
- When memory is too short for a check, the panel first tries the same
  service again. After two such checks in a row it tries the other one.

**Silence is never an all-clear.** An alert ends only after at least three
good lists without the place, over at least a minute. Failed checks do not
count, whichever service they went to.

## Kyiv while Kyiv Digital is silent

Kyiv Digital says "alert" or "no alert" in so many words, so each of its
answers counts at once. siren.pp.ua only leaves a place out of its list, so in
its place the panel is more careful:

- An alert in its list is shown at once. When Kyiv Digital had already named
  the causes of this alert, they stay on the screen.
- An all-clear that is not older than 30 seconds goes on with the first good
  list without Kyiv.
- An alert, or a state that is not known, becomes "all clear" only by the rule
  above: at least three good lists without Kyiv, over at least a minute.
  When 30 seconds pass without a good list, the count starts again.
- The first good answer of Kyiv Digital counts again as before.

Known limits: siren.pp.ua does not name the causes. An alert that begins while
Kyiv Digital is silent is therefore red without a cause, and the panel does
not ask alerts.in.ua about it until Kyiv Digital answers. Between 25 and 30
December 2026 siren.pp.ua had all 44 alerts of Kyiv, most of them about 10
seconds after the start. NEPTUN is not used for Kyiv: its all-clear came about
a minute and a half later.

Known limit: a service that goes on sending an old list as a new one cannot
be told apart from a quiet one.

## Which alerts count

Only air alerts ("AIR"). Alerts of artillery fire, street fighting and other
kinds in the list are left out, as in the list of NEPTUN.

- **A district** counts for that district and for its region.
- **A whole region** counts for all its districts.
- **The cities** Zaporizhzhia, Mykolaiv and Kharkiv are listed on their own.
  They count as a part of their districts.
- **A community** counts for its district during the first 24 hours of its
  alert. Some communities near the front have had an alert for months, and
  with them the alert of the whole district would never end. When such a day
  ends while the list stays the same, the panel reads the whole list again.

`tests/test_siren_alerts.cpp` compares lists of both services recorded on
25 December 2026: every region and every district had the same level in both.

## When the districts change

The numbers of the districts are in `src/MiniSirenPlaces.h`. After a change
of the districts of Ukraine, make the table again:

```
python3 tools/make_siren_places.py
```
