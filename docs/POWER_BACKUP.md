# Backup source of the outage schedule

The panel takes the outage schedule from
[SvitloPulse](https://svitlopulse.andrewboyko.name/api/). When SvitloPulse
does not answer, does not know the group, marks its data as old or has no
schedule for today, the panel asks [outage-data-ua](https://github.com/uapowerguardkit/outage-data-ua),
an independent project that collects the schedules from the pages of the
operators and keeps them as files on GitHub. There is nothing to set up.

## What you see

- The title of the Power screen is "Запасний план · 10.1"
  ("Backup plan · 10.1") while the schedule comes from the backup source.
- Under the clock of that screen is the time when this schedule last changed,
  in Kyiv time: "ЗМІНЕНО 13:41" ("CHANGED 13:41"), or the date, "ЗМІНЕНО
  24.12", when that was on another day. A schedule published the evening
  before and not changed since is a usual thing, so an old time alone is not
  an error.
- The status list of the web page has a line "Power source".
- As soon as SvitloPulse gives a schedule for today, that one comes back. A
  good answer without one does not count as "power all day": the panel asks
  the backup source, and when it has no schedule for today either, the title
  stays "ПЛАН НЕПОВНИЙ" ("PLAN INCOMPLETE").
- "ЧЕКАЄМО ГРАФІК" ("NO PLAN YET"): the operator has not published a schedule
  for today. This is not a fault of the panel or of a source; the schedule
  comes by itself about 15 to 25 minutes after the backup source has it.

The schedule is a plan of the operator, not the state of the mains.

## Which operators have a backup

Checked on 24 December 2026 (Chernivtsi: 30 December), the regions of these
operators: Cherkasy, Chernihiv, Chernivtsi, Dnipro (DTEK only), Ivano-Frankivsk, Kharkiv,
Khmelnytskyi, Kirovohrad, Kyiv city, Kyiv region, Lviv, Mykolaiv, Odesa,
Poltava, Rivne, Sumy, Ternopil, Volyn, Zakarpattia, Zaporizhzhia, Zhytomyr.

That evening nine of them had a current plan in both sources. For eight,
every hour of all 150 groups was the same (all 60 groups of Kyiv among
them). In Poltava 10 of 12 groups differed by half an hour here and there;
the backup had as many groups without power at each time as the operator
had announced.

In Chernivtsi a group is one number, "1" to "12": enter it so in the Power
tab. SvitloPulse had no groups of that region on 30 December, so its schedule
comes from the backup source only. Without a backup:

- CEK in Dnipro (`cek-dnipro`): the file has only the groups of DTEK, with
  other hours;
- Vinnytsia: its file is new since 30 December 2026 and has not been compared
  with the operator's page yet;
- Kherson and DTEK Donetsk: no file.

## Rivne region and the town of Varash

SvitloPulse has had no groups of `rivneoblenergo` since 23 December 2026. The
backup source reads the [operator's page](https://www.roe.vsei.ua/disconnections)
and had the hours on 21 and 22 December, when the operator published them.
From 26 to 31 December the operator wrote "Очікується" ("awaited") for every
group, so there was nothing to show.

The town of Varash has a schedule of its own, approved by its executive
committee (the operator's page says so). The schedule of `rivneoblenergo` is
not right for the town. The panel has no source for the town's own one.

## How it works

| Step | Request | What for |
|---|---|---|
| 1 | last 4 KB of the region's file | was the last update good; does the operator's message say that the schedule is not in force |
| 2 | first 36 KB | when the file last changed; today's schedule, and tomorrow's in every region but Kyiv |
| 3 | 40 KB from byte 32,768 | tomorrow's schedule in Kyiv, only when step 2 did not reach it |

- Step 1 comes two seconds after a request to SvitloPulse that failed or
  brought no schedule for today. The steps
  are separate requests, so alert checks run between them. Each one starts
  only when it fits before the next alert check, like any request for the
  schedule.
- The file may change between the steps. Each answer carries a mark of its
  version ("ETag"), and a part of another version is not used: the panel
  begins again with step 1, once, and after a second change it waits for its
  next turn. So the emergency mark and the schedule are always from the same
  version of the file.
- The panel also checks that the server sent the very part it asked for
  ("Content-Range"). Any other answer is refused.
- SvitloPulse is still asked, every 5 minutes at first and every 10 minutes
  when it stays silent ([SELF_RECOVERY.md](SELF_RECOVERY.md)). The backup
  source is asked after such a request, every 15 to 25 minutes. While
  SvitloPulse answers but has no schedule for today, both are asked about
  every 15 minutes.
- The answer is read byte by byte; nothing of it is kept but the schedule
  of one group.
- A file without today's date is never used. A missing day, group or hour
  means "unknown". When the source has read the operator's page today and the
  file has no such day at all, the schedule is awaited. This is a good answer,
  not a failure.
- After 45 minutes without a new answer the schedule is marked as old.

`/api/status` has the details: `miniPowerBackup` and the fields that begin
with it ([LOCAL_API.md](LOCAL_API.md)).

## Known limits

- The file does not say when it was last checked, only when it last
  changed. If the collector stops during the day, or cannot read the new
  schedule of a region, the panel cannot see it and shows the last schedule
  it has for that day, until midnight. The change time on the screen helps
  to notice this. The state of the regions is on the collector's
  [status page](https://github.com/uapowerguardkit/outage-data-ua/blob/main/STATUS.md).
- That the schedule is not in force is recognised by the words of the
  message: "екстрені", "аварійних відключень" (Poltava) and "може не діяти"
  ("may be not in force", also when only an accident was reported). The title
  is then "АВАРІЙНІ ВІДКЛ." ("EMERGENCY OUTAGES"). Other words are not known
  to the panel. A message about a part of the region counts for all its groups.
- The two sources may differ about emergency outages. In Kyiv SvitloPulse
  takes the schedule from Yasno, which reports them too, and at other times,
  it seems, from a copy of the operator's data without its message. So SvitloPulse may say
  "emergency" and a few minutes later show the plan again, while the backup
  source says "emergency" as long as the operator's message is there (seen
  on 26 December 2026).
- On the two days a year when the clocks change the backup is not used.

The code: `src/MiniPowerBackup.h`, `src/MiniFilePart.h`, `src/MiniPowerPoll.h`
and `serviceBackup()` in `src/MiniClient.cpp`. The tests:
`tests/test_power_backup.cpp`, `tests/test_file_part.cpp`,
`tests/test_power_poll.cpp` and `tests/test_backup_requests.py`.
