# Events and reminders

The panel can remind of your own events: a visit to the doctor, a birthday,
the day the rubbish is taken away. This page says how to enter them, how to
take them from a calendar and how a program sends them.

It covers EVT-02 and EVT-03 of
[proposals/SPORTS_EVENTS_PROPOSAL.md](proposals/SPORTS_EVENTS_PROPOSAL.md)
and the reminders of SPT-02.

## On the settings page

Tab "Screens", card "Events and reminders": press "Add an event", write
what it is, choose the date, the time, how often it repeats and when the
panel should remind. Then save the settings. Up to 8 events fit, a text has
up to 48 Latin or 24 Cyrillic letters.

- Without a time the event takes the whole day; its reminder counts from
  9 in the morning ("At the start" is 9:00, "1 day before" is 9:00 of the
  day before).
- An event that repeats every month on the 31st is left out in a month
  without that day; one on 29 February comes in leap years only.

The next four events are shown on the screen "Sport and events" when it is
switched on in the rotation list and "My events" is ticked in its card:

```
 Події                       ● ● ● ●
             14:26
 Ср 16.12 18:30 · сьогодні
 Стоматолог, кабінет 12
 Чт 17.12 · завтра
 Вивезення сміття
```

An event stays there for an hour after its start, one of a whole day until
midnight.

## Reminders

A reminder is a message on the whole screen for 30 seconds: the date and
the time in the first line, the text below. It comes also when the screen with the events is
switched off.

- Alerts come first. A reminder never covers an alert; one that is due
  during an alert is shown after it, if the event began no more than five
  minutes ago.
- Each reminder is shown once, also when a list is sent again in another
  order, and an event that is in both lists is reminded of once. A panel
  that was switched on after the moment of a reminder does not show it.
- Reminders of the same minute are shown one after the other, 30 seconds
  each. There is room for all that can come together: 8 events of each
  list, a session of a race weekend and 4 matches. Only the rule of five
  minutes above limits them: of events reminded of at their start, about
  ten fit; with a reminder ten minutes before or earlier, all of them.
- An event that is added late, so that its reminder should have come before
  the last one shown, is not reminded of.
- A reminder waits for the end of a message from Home Assistant that is on
  the screen. The messages that wait for their turn are shown after it.
- There is no sound: the panel has no speaker.
- While the clock of the panel is not set, nothing is reminded of.

**Races and matches.** The card "Sport and events" has the choice "Reminder
before a race or match": 15, 30 or 60 minutes before the qualifying, the
sprint and the race when "F1: next race" is ticked, and before the matches
on the screen when "Football: matches" is ticked. The screen itself must be
on, otherwise the panel does not download the calendar. The panel knows
only the next two planned matches of the chosen competition. For
half an hour after two alert checks in a row were short of memory it has
neither ([SPORTS.md](SPORTS.md)), and does not remind of them; your own
events are not touched.

## From a calendar

`tools/calendar_push.py` reads a calendar in the ICS format (Google
Calendar, Outlook, iCloud, Nextcloud, or a file) on a computer at home and
sends the nearest events to the panel:

```
pip install loguru requests icalendar recurring-ical-events
export USP_PANEL_CALENDAR='https://calendar.google.com/calendar/ical/.../basic.ics'
python3 tools/calendar_push.py --host 192.168.1.50 --remind 30
python3 tools/calendar_push.py --help
```

Run it every 15 to 60 minutes, for example with `cron`. `--dry-run` only
prints the list. Repeated, moved and cancelled events are worked out by the
script. When the panel is in another time zone than the computer, add
`--tz Europe/Kyiv`.

The calendar goes from your computer straight to the panel. It never
passes through GitHub or a server of this project. Anybody who has the
secret link of a calendar can read it, so do not publish it.

The events of the calendar are added to your own ones; both lists have
their own 8 places. The panel keeps the list of the calendar in memory
only: after a restart it waits for the next one. It drops the list when
nobody has renewed it for 24 hours, and at once when two checks for alerts
in a row are short of memory.

## From Home Assistant or your own program

`POST /api/events` replaces the list of the calendar with the text of the
request, up to 8 lines and 512 bytes:

```
curl -X POST http://PANEL/api/events -H "Content-Type: text/plain" \
  --data-binary $'2027-01-05 18:30 n 30 Dentist\n2027-03-08 --:-- y 0 Birthday'
```

| Part of a line | Meaning |
|---|---|
| `2027-01-05` | the day, or the first day of an event that repeats |
| `18:30` | the start by the clock of the panel; `--:--` for a whole day |
| `n` | repeat: `n` never, `d` every day, `w` week, `m` month, `y` year |
| `30` | minutes the reminder comes before, 0 to 10080 (a week); `-` for none |
| `Dentist` | the text, 1 to 48 bytes of UTF-8 |

One space stands between the parts. The answer is `{"ok":true}`, or `400`
when any line is wrong: then the last list stays. `503` means no free
memory just now: the last list stays too, send the new one again later. A
request of one empty line removes the list. With a web password the request
needs the login, like every other address ([LOCAL_API.md](LOCAL_API.md)).

Home Assistant example (`configuration.yaml`): the next events of a
calendar, sent every half an hour.

```yaml
rest_command:
  panel_events:
    url: "http://PANEL/api/events"
    method: post
    content_type: "text/plain"
    payload: "{{ events }}"

automation:
  - alias: "Panel: events"
    triggers:
      - trigger: time_pattern
        minutes: "/30"
    actions:
      - action: calendar.get_events
        target: {entity_id: calendar.home}
        data: {duration: {days: 14}}
        response_variable: found
      - action: rest_command.panel_events
        data:
          events: |-
            {% for e in found['calendar.home'].events[:6] -%}
            {% set whole = e.start | length == 10 -%}
            {{ e.start[:10] }} {{ '--:--' if whole else e.start[11:16] }} n 30 {{ e.summary[:24] }}
            {% endfor %}
```

The example was not tried on a real Home Assistant yet. An event that is
over does no harm in the list: the panel leaves it out.

Your own list, written on the settings page, is the text `miniEvents` of
`/api/config` in the same format.

## Build without events

A build without the sports screen (`-D USP_MINI_SPORTS=0`) has no events
and no reminders either; the page hides the card. Every published build has
them. `-D USP_MINI_EVENTS=0` leaves out only the events.

The checks: `tests/test_events.cpp` (the format, repeats, which reminder is
due), `tests/test_calendar_push.py` (the script, with a stand-in panel),
the `events-*` pictures of `tests/test_screens.py` and
`tests/sports_screen.cjs` (the settings page).
