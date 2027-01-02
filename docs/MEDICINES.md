# Medicine reminders

The panel can remind you to take your medicines. You write down what to
take, how much and when; the panel shows it on the screen at that time and
keeps your answer.

**The panel only reminds.** It is not a medical device, gives no advice about
doses and has no sound. Do not rely on it alone: it can be without power,
without the right time or out of your sight.

Off until you add the first medicine.

## On the settings page

Tab "Screens", card "Medicines": press "Add a medicine" and fill in

| Field | Meaning |
|---|---|
| Medicine | the name, up to 48 Latin or 24 Cyrillic letters |
| Dose | what to take, for example "1 tablet after a meal", as long as the name; may stay empty |
| Times | one to four times a day |
| Days | the days of the week; with no day ticked the medicine is paused |
| First day, last day | the course; without a last day it has no end |

Then save the settings. Up to 8 medicines fit, 768 bytes in all.

The same name may be there twice, for example with another dose in the
evening or at the weekend, but not twice at the same time of the same day: nobody
could tell which one you answered. The page asks to change one name then.

A medicine counts from the moment you add it or change its name, days or
times. So one added at noon does not remind of the morning.

"Hide names and doses on the panel's screen" is for a panel that guests can
see: the screen then says only that it is time for a medicine.

## The reminder

At the time of a dose the whole screen shows for a minute what to take, up
to four doses at once, and the address of the settings page. It comes again
every 10 minutes, for 4 hours, until you answer on the settings page:

- **Taken** or **Skip**: the answer is saved at once. A wrong one can be
  changed for 24 hours.
- **In 30 min**: the panel is silent about this dose for half an hour. This is
  kept in memory only: after a restart, or when you change the list, the panel
  reminds at once. The plan of this function (issue #541) wanted it stored. It is not, on purpose: a
  reminder that comes too early does no harm, and the flash is written less.

Without an answer the dose is noted as "not confirmed". That does not mean
that it was not taken. The panel never tells you to take a missed dose later:
ask your doctor or read the leaflet.

- **Alerts come first.** A reminder never covers an alert. One that is due
  during an alert, or was cut off by it, comes within 10 seconds after it, if
  the 4 hours are not over.
- While the clock of the panel is not set, nothing is reminded of.
- After a restart the panel reads the answers from its flash, so a dose
  already taken is not reminded of again. The same holds when the clock
  changes to or from summer time.
- A panel that was off at the time of a dose reminds of it after the start,
  within the 4 hours. Doses of more than 24 hours ago are not noted.

### With a finger

The panel with a touch screen (Waveshare ESP32-S3-Touch-AMOLED-2.16, see
[AMOLED216.md](AMOLED216.md)) can be answered on its glass. Every dose of the
reminder has a box:

- **Tap a dose**: it is ticked as taken. Tap it again to take the tick back.
- **In 30 min** and **Skip** are for all the doses on the screen that are not
  ticked. A tap on such a dose takes this answer back, too.
- The answers are saved 5 seconds after the last touch, in the same history as
  those of the settings page. From then on a wrong one is changed there.
- An answer on the settings page is the newer one: a touch on the same dose
  that is not saved yet no longer counts. Neither does any touch from before
  the history was deleted or the list was changed.
- When the flash does not take an answer, its line says "not saved", and the
  panel tries again every 5 seconds.
- More than four doses: "+1" beside the time says how many wait. They come when
  the doses on the screen are answered.
- The reminder stays for a minute after the last touch. An alert covers it at
  once; the ticks made before are saved, and the other doses come again after
  the alert.
- With hidden names the doses are called "Medicine 1", "Medicine 2" in the
  order of their times.

## On the screen "Sport and events"

Tick "My medicines" in the card "Sport and events" and switch that screen on
in the rotation. It shows four doses of today: what is due, what comes next,
then what was not confirmed. A dose that does not fit beside its name is left
out there; the reminder has a line of its own for it. A text that is too long
even for that line ends with "...": the settings page shows the whole text.

## The history

"Show" lists the last 100 answers, "Download CSV" saves them all as a table
and "Delete" removes them. The panel keeps two files of at most 8 KB: with
three doses a day that is two months or more, with the longest texts and 32
doses a day two days. The oldest answers go first.

## Who can see this

The list is a part of the settings, and the answers are files in the panel.
Both are sent only to the settings page and with the settings backup (the
backup has the list, not the answers). With a web password they need the
login. No status page, MQTT report or log names a medicine, and the panel
sends them to no service. "Factory reset" deletes the list and the answers.

A firmware older than this function drops the list when it saves the
settings. Keep a backup before you go back to one.

## For programs

`GET /api/meds?from=N` gives the doses of today and of the last 24 hours, one
in a line, beginning with number N. Ask again with the number of lines you
have until the answer is empty:

```
D 29985600 Vitamin D|1 tablet
```

The letter is the state: `A` to come, `D` due, `L` put off, `N` not confirmed,
`T` taken, `S` skipped. Then the planned time (minutes since 1970 by the
panel's own calendar), and the name and the dose with `|` between them.

`POST /api/meds` with `do=T` (taken), `do=S` (skipped) or `do=L` (later) and the time (`at`)
and the `name` of a dose keeps an answer; `do=clear` deletes all. The list
`miniMeds` is refused as a whole when two medicines share a time and a name.
The answer is `200`, `404`
when there is no such dose, `409` when it cannot be put off, or `503` when it
was not saved: send it again.

`GET /api/meds?file=new&from=N` (and `file=old`) gives the file of the answers
from byte N on. Its lines are `T <planned> <answered> <name>|<dose>|`,
the time of the answer in Unix seconds.

The list itself is the text `miniMeds` of `/api/config`; its format is
described in `src/MiniMeds.h`.

## Build without medicines

`-D USP_MINI_MEDS=0` leaves them out, also from the page. A build without the
events (`-D USP_MINI_EVENTS=0`) has none either.

The checks: `tests/test_meds.cpp` (the list, the states, the file),
the `meds-*` pictures and the reminder in `tests/test_screens.py`,
`tests/meds.cjs` (the settings page). On a real Ultra the time of a dose, the
answers, a practice alert and a restart were checked on 1 January 2027; the
picture on the display and the ESP32 boards were not.
