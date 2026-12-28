# Where the alerts come from

This page says which service the panel asks for air alerts, how often, and
what happens when a service does not answer. The panel is not an official
warning system: always check the official notifications too.

| Place chosen in the settings | Alerts | When that service fails | Kinds of targets |
| --- | --- | --- | --- |
| Kyiv city | Kyiv Digital | no second service | Kyiv Digital |
| Any other region or district | [NEPTUN](https://neptun.in.ua/) | [siren.pp.ua](https://github.com/PaulAnnekov/uasiren) | NEPTUN |

siren.pp.ua passes on the data of the official UkraineAlarm service. It does
not know the districts of Crimea and four districts of Luhansk region
(Alchevsk, Dovzhansk, Luhansk and Rovenky). When one of these is chosen,
there is no second service.

**Why siren.pp.ua only stands in.** One person runs it and pays for its
traffic. The author allows the panel to use it and asks for as little data as
possible ([the answer](https://github.com/PaulAnnekov/uasiren/issues/25)). The
panel needs the whole list, because the short request for one region leaves
out the alerts of its districts, and the one for a district leaves out its
communities. So the panel asks siren.pp.ua only while NEPTUN fails. The list
comes without compression: the ESP8266 has no room to unpack it.

`miniAlertSource` in `/api/status`, and "Alert source" on the settings page,
name the service that is in use now.

## The usual check

- The panel asks once in 10 seconds, so 6 times a minute. siren.pp.ua allows
  50 requests a minute from one Internet address.
- While siren.pp.ua is in use, the panel sends with each request the mark
  (`ETag`) of the list it already has. While nothing has changed in the whole
  country, the service answers "not changed" (code 304) without the list. The
  list is about 10 to 22 KB long, and longer when many districts have an alert.
- At most 65,535 bytes are read from NEPTUN and 98,304 from siren.pp.ua, as
  they come, without keeping them. The time limits are the same as for every
  alert check.

## When the first service fails

- After a failed check the next one goes to siren.pp.ua, about 5 seconds
  later. Failed means: no answer, an error code, a list that is damaged, cut
  off or empty, a list with an unknown place or a damaged date, or a copy that the
  service itself calls older than a minute.
- NEPTUN is tried again after 2 minutes, or sooner when siren.pp.ua fails as
  well. After the answer "too many requests" or "forbidden" a service gets no
  alert check for 2 minutes, also when the region is changed in the settings.
  When both services asked for this pause, no check starts until the first
  of the two pauses is over. The alert then shows as old, not as ended.
- When memory is too short for a check, the panel first tries the same
  service again. After two such checks in a row it tries the other one.

**Silence is never an all-clear.** An alert ends only after at least three
good lists without the place, over at least a minute. Failed checks do not
count, whichever service they went to.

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
