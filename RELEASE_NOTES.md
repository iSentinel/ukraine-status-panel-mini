# Next version (0.7.0)

**Known problems**

- **SDC2 and SmallTV ESP32-C2:** the program for these boards is built in a new
  way, without C++ exceptions, so that all functions fit. It was checked by
  tests on a computer only, not yet on a real board (issue 532).

**What is new**

- **The panel tells what is new after an update.** Once the updated panel has
  started, it shows its new version and its address on the screen for 20
  seconds, one time. The settings page shows a short list of the changes in the
  page language until you press "Got it". The list is stored in the firmware
  and needs no Internet. An alert comes first: the message then waits. A panel
  installed for the first time shows neither.
- **Choose which status dots are shown.** The card "Status dots" on the
  Screens tab now has a check box for each dot: Wi-Fi, alerts, weather,
  outage schedule and Shelly. A dot without its tick is shown on no screen,
  and the others close up. This replaces the check boxes for each screen of
  0.6.1 and 0.6.2. If you had hidden the dots on every screen of the
  rotation, they stay hidden after the update. If you had hidden them only
  on some screens, they are shown there again.
- **Two views of the alert map.** The map can show signs of the reported
  threats (drones, missiles and others), and it can show one region large,
  with the signs where the targets are. The page sets which views take turns
  ([docs/ALERT_MAP.md](docs/ALERT_MAP.md)). Checked on the SmallTV Ultra.
- **Occupied territory on the alert map.** A check box on the Alerts tab makes
  the occupied part of Ukraine darker on the map. The colour of the alert stays
  visible there, and nothing changes in the alerts themselves. Off until you
  switch it on. The data is of 2026-12-28 and comes from VIINA
  ([docs/ALERT_MAP.md](docs/ALERT_MAP.md)). Checked on the SmallTV Ultra with
  a practice alert, not yet during a real one.
- **Ballistic missiles in Kyiv.** Kyiv Digital often names only "missile"
  when the Air Force warns of ballistic missiles. During an alert in Kyiv the
  panel now also reads the public report of alerts.in.ua about every 30
  seconds, and the alert screen turns purple when it names ballistic missiles
  over Kyiv. Only Kyiv Digital starts and ends an alert, as before
  ([docs/ALERT_SOURCES.md](docs/ALERT_SOURCES.md)). Checked by tests with real
  reports. A real panel read the report for 30 minutes without delaying the
  alert checks; the purple screen has not been seen on it in a real alert yet.
- **siren.pp.ua is the first source for the alerts of a region or district.**
  Its author made a short request for these panels. When it does not answer,
  the panel asks NEPTUN about 5 seconds later and tries siren.pp.ua again
  after 2 minutes. The settings do not change. The city of Kyiv still uses
  Kyiv Digital; the districts of Crimea and four districts of Luhansk region
  have only NEPTUN ([docs/ALERT_SOURCES.md](docs/ALERT_SOURCES.md)).
- **Your own alert server as an additional source.** Off by default. A small
  program on a computer at home asks several alert services every few seconds
  and tells the panel about an alert at once. The panel keeps asking its usual
  sources: an alert of either one is shown, the all-clear needs both, and
  without the server everything works as before
  ([docs/ALERT_RELAY.md](docs/ALERT_RELAY.md)). Checked on the SmallTV Ultra
  in a short test, not yet over a whole day.
- **The panel can use a USP Hub at home.** The Hub, an optional program on a
  computer at home, loads weather, air quality, rates and the outage schedule
  once for all panels. Enter its address in the WiFi tab. Without a Hub, or
  when it does not answer, the panel loads everything itself as before. Alerts
  never come this way ([docs/HUB.md](docs/HUB.md)). Checked by tests on a
  computer only, not yet on a panel.
- **Sport screen: more of Formula 1, and football.** Besides the next race
  weekend the screen can show the result of the last race, the standings of
  drivers and teams, football matches and a league table. Football
  competitions: Champions League, Ukrainian clubs in the European cups, Europa
  League, Conference League, the Premier League of England and the Bundesliga.
  Choose the views in the Screens tab. Results are not live: they come some
  hours after the race or the match ([docs/SPORTS.md](docs/SPORTS.md)). Works
  on every board; checked on the SmallTV Ultra.
- **Your own events and reminders.** Enter up to 8 events in the Screens tab,
  or let a small program on your computer send them from Google Calendar,
  Outlook, iCloud or another calendar. The panel shows the next events and
  reminds of each with a message on the whole screen for 30 seconds. It can
  also remind of races and football matches 15, 30 or 60 minutes before. An
  alert always comes first ([docs/EVENTS.md](docs/EVENTS.md)). Works on every
  board; checked on the SmallTV Ultra.
- **monobank rates are back on the SmallTV Ultra and the other ESP8266
  models.** The bank sends its whole list of rates in one piece of 8.5 KB,
  which these panels cannot receive. So the project asks the bank several times
  a day and publishes a small file with the US dollar, the euro and the Polish
  zloty; the panel reads that file. The rates can be several hours older than
  the bank's; the bottom line shows when they were collected, and they are
  marked as old after a day. The ESP32 boards keep
  asking the bank themselves
  ([docs/MONOBANK_RATES_FILE.md](docs/MONOBANK_RATES_FILE.md)).
- **Flip cards for the clock.** The Clock tab lets you put the large clock on
  split cards, as on a split-flap clock. They work with every time format, the
  second clock and your own colours ([docs/FLIP_CLOCK.md](docs/FLIP_CLOCK.md)).
  Seen on the SmallTV Ultra with compact seconds and a second clock; the other
  layouts were checked on a computer only.
- **A moving weather picture.** A check box on the Weather tab lets the picture
  of the weather screen move: rain and snow fall, clouds drift, fog slides,
  lightning flashes. It stands still during an alert and while the panel saves
  energy ([docs/WEATHER_MOTION.md](docs/WEATHER_MOTION.md)). Off until you
  switch it on. Checked on a computer only.
- **The backup outage schedule helps in more cases.** Chernivtsi region has a
  schedule now: enter your group as one number, 1 to 12 (a group such as 1.1
  saved for this region before is cleared). When SvitloPulse
  answers but has no schedule for today, the panel asks the backup source for
  it. The backup source also recognises more messages about emergency outages
  (Poltava and Dnipro)
  ([docs/POWER_BACKUP.md](docs/POWER_BACKUP.md)). Checked by tests with real
  files, not yet on a real panel.
- **SmallTV Ultra: more room for new functions** (issue 481). The program no
  longer carries a second, unused copy of the certificates it trusts. The
  certificates and the checks of a connection are the same.
- **Weather for five days.** The Weather tab has a new choice, "5 days
  (including today)". The weather screen then shows five narrow cards, and the
  layout "main city and summary" shows five days in its line. Nothing changes
  until you choose it. Checked by tests, not yet on a real panel.
- **More rows for your own screens.** A screen of your own can show the Wi-Fi
  signal and how long ago the alerts, the weather or the Shelly last answered
  ([docs/OWN_SCREENS.md](docs/OWN_SCREENS.md)). Checked by tests, not yet on a
  real panel.
- **Back to an earlier version from the page.** In the card "Firmware update"
  tick "Show earlier versions": the SmallTV Ultra and the SDC2 offer 0.6.2
  ([docs/EARLIER_VERSIONS.md](docs/EARLIER_VERSIONS.md)). Checked by tests, not
  yet on a real panel.
- **The panel says when the outage schedule is not published yet.** When the
  operator has no schedule for today, the screen shows "ЧЕКАЄМО ГРАФІК" ("NO
  PLAN YET") instead of "НЕМАЄ ДАНИХ", and the page explains it. The schedule
  comes by itself after the operator publishes it. This is what happens in
  Rivne region now. The page also says that the town of Varash has a schedule
  of its own, which the panel cannot read
  ([docs/POWER_BACKUP.md](docs/POWER_BACKUP.md)). Checked by tests with the
  real file of 31 December, not yet on a real panel.
- **The settings page for screen readers.** Every field has a name that is read
  aloud, and a tap on the text of a field reaches it.

**What has changed**

- **The Power screen shows today only.** The statistics for 7 and 30 days are
  gone, from the screen and from the Power tab. A panel that showed them now
  shows today by itself: the plan and the hours with and without power. The
  event history stays.
- **A restart does not clear today's hours of power any more.** The panel
  keeps the measurements of today in a small file. It writes the file every 10
  minutes and before a restart that it does itself. When the power of the
  panel goes off suddenly, up to 10 minutes before that are missing. They, and
  the time without the panel, count as unknown, not as an outage.

**Fixed**

- **The page confirms an update only after a real restart** (issue 511). A
  change of the computer's clock during the update, or an update started before
  the page had read the status, could give "Done" for a panel that had not
  restarted.
- **After an update the page waits for a slow panel** (issue 491). A panel that
  needed more than 3 seconds for an answer was reported as not come back,
  although it was running. The page now waits up to 8 seconds for each answer.
- **One save at a time** (issue 473). A double tap on "Save & connect" sent the
  settings twice. When the panel's answer to a save is lost, the page no longer
  hangs: after 20 seconds it says that the outcome is not known and keeps what
  you typed.
- **A failed Wi-Fi search says so** (issue 476). It looked like a search that
  found no networks. On the ESP32 boards a search now ends after 15 seconds at
  most.
- **Changing numbers no longer blink** (issue 505). The alert timer, the PC
  screen, the voltage and the seconds on the flip cards were cleared before
  each new value was drawn. Now the new value covers the old one. Checked by
  tests on a computer.
- **A long region or district name** at the bottom of the screen no longer runs
  into the green dot.
- **SmallTV Ultra: an answer that stops in the middle** (issue 488) no longer
  holds the panel up to twice the allowed time. Its page and the next alert
  check come sooner.
- **The loader tries three times** (issue 527). One short loss of the
  connection ended the installation from the Internet, and it had to be started
  again by hand.
- **ESP32 boards: memory of vanished connections comes back sooner** (issue
  421). The same change that the SmallTV Ultra got in 0.6.2, for the SDC2,
  SmallTV ESP32-C2, NM-TV-154 and Pro. In a computer test with their network
  library one such connection held up to about 6 KB for 32 minutes, now about
  11 seconds. Not yet tried on a real board.
- **ESP32 boards: SvitloBot no longer delays an alert check** (issue 489). When
  the home router was slow to look up the address of SvitloBot, the request
  could take longer than planned and the next alert check came late. Looking up
  the address now has a time limit too. Not yet tried on a real board.
- **ESP32 boards: the record of a lost Wi-Fi connection keeps the real reason**
  (issue 436). Disconnections made by the panel itself no longer replace it.
- A request that the panel could not send, for example for lack of memory, is no
  longer counted as a failure of the service. `/api/status` has a count of its
  own for these, `miniUnsent`.

# 0.6.2

**Known problems**

- **After an update the panel may take long to come back to Wi-Fi** (issue 42).
  It then shows the QR code of its setup hotspot and keeps trying by itself,
  usually for a few minutes, once for half an hour. The settings are kept.
- **No answer from the network for up to about a minute.** Seen a few times a
  night on both of our SmallTV Ultra. The panel notices it, joins the network
  again by itself and goes on; no alert was missed.
- **A rare restart by itself on the Ultra is not explained** (issue 333,
  "mac 684"): seen three times, on 24, 27 and 29 December. The panel starts
  again by itself.
- **When several programs load the settings page of the Ultra without a
  pause,** an alert check can be put off for lack of memory. The next one
  comes a few seconds later. MQTT then pauses too and may come back only after
  about 10 minutes.
- **SDC2:** the changes for coming back to the home Wi-Fi and the settings
  page were checked by tests on a computer only. The PC sensors screen
  together with MQTT has not been tried there.
- **C2, NM-TV-154 and Pro** were not tried on a real panel. They get 0.6.2
  only as a test version ("Get test versions" on the System tab).

**What is new**

- **Rotation as you like it.** Each screen can have its own time, one screen
  can be pinned so that it stays, and a screen can appear by itself 30 and
  10 minutes before an outage or when the power goes or comes back. An alert
  always comes first ([docs/SCREEN_ORDER.md](docs/SCREEN_ORDER.md)). Checked
  on the SmallTV Ultra.
- **Build your own screens.** Two screens made of rows: the clock, the date,
  the temperature outside, a text, the days to a date or a value from a home
  server. The page shows a preview while you build
  ([docs/OWN_SCREENS.md](docs/OWN_SCREENS.md)). Works on the SmallTV Ultra;
  its look was checked on a computer only.
- **Colour themes.** The Screens tab has five themes for the panel: the usual
  one, high contrast, blue and yellow, forest and warm. Alerts, warnings and
  the outage plan keep their colours ([docs/THEMES.md](docs/THEMES.md)).
  Works on the SmallTV Ultra; its look was checked on a computer only.
- **A timer on the panel.** Start it in the Screens tab: 1 to 180 minutes, up
  to 8 rounds with breaks. An alert always comes first, and a restart of the
  panel ends the timer ([docs/TIMER.md](docs/TIMER.md)). Works on the
  SmallTV Ultra; its look was checked on a computer only.
- **Event history.** The panel can keep a history of power cuts, alerts and
  its own restarts, 40 days or more. The Status tab shows the newest events
  and saves all of them as a CSV file. It is off until you switch it on
  there, because it writes to the panel's memory
  ([docs/EVENT_HISTORY.md](docs/EVENT_HISTORY.md)). Checked on the SmallTV
  Ultra.
- **Power statistics.** The Power tab shows for each day, week or month how
  long there was no power and how many outages there were, counted from the
  event history. Time in which the panel saw nothing is shown as unknown,
  never as an outage. The Power screen has a new layout with the same for
  the last 7 and 30 days. Both need the event history and a Shelly meter or
  the SvitloBot monitoring.
- **A battery layout for a UPS or a power station.** The Home server screen
  can show the charge in large digits with a battery, whether it runs on the
  mains or on the battery, the time left and the load. The data comes from
  Home Assistant or, for a UPS connected to a computer with NUT, from the
  script `tools/ups_to_panel.py`
  ([docs/LOCAL_API.md](docs/LOCAL_API.md#a-ups-or-a-power-station)). Checked
  by tests on a computer, not yet on a real panel.
- **Cards with large values on the Home server screen.** Two to four values
  from Home Assistant or a script, each on its own card with large digits,
  and a bar under a percentage: add `"layout":"cards"` to the text
  ([docs/LOCAL_API.md](docs/LOCAL_API.md#cards-with-large-values)). Checked
  on the SmallTV Ultra.
- **PC sensors without AIDA64, and Proxmox and GitHub on the panel.** Two
  scripts for a computer at home, the firmware itself does not change.
  `tools/pc_sensors.py` shows the readings of LibreHardwareMonitor or HWiNFO
  on the PC sensors screen. `tools/server_to_panel.py` shows the load of a
  Proxmox server or the state of a GitHub repository on the Home server
  screen; their keys stay on that computer
  ([docs/SERVER_SCREENS.md](docs/SERVER_SCREENS.md)). The Proxmox values were
  compared with a real server; nothing was tried on a real panel yet.
- **Energy saving at night or on a low UPS battery.** Off until switched on
  (Brightness tab). The clock then has no seconds, and the weather and
  crypto prices are updated half as often; a low battery also limits the
  brightness. The charge comes from the Home server screen. Alerts are
  checked and shown as always
  ([docs/ENERGY_SAVING.md](docs/ENERGY_SAVING.md)). Checked on the SmallTV
  Ultra; how much power it saves is not measured.
- **Messages of the smart home wait for their turn.** A message over MQTT that
  came during an alert, or less than 10 seconds after another one, was lost.
  Now up to four wait, for 5 minutes unless the sender says otherwise. New
  fields: `priority` (`low`, `normal`, `high`), the most important one is
  shown first, and `ttl`, how many seconds the message may wait. An alert
  removes a message at once, and the others wait until it is over. The same
  works for `/api/notify` with `priority`, `ttl` or `id`; without them it
  shows the message at once, as before
  ([docs/MQTT_HOME_ASSISTANT.md](docs/MQTT_HOME_ASSISTANT.md#short-messages-on-the-whole-screen)).
  Checked on the SmallTV Ultra.
- **NM-TV-154: the functions of the other panels, not tested on a real
  board** (issue 385). Both files (main and `-nopower`) now have
  the fuel prices with the generator cost, the "Home server" screen, the
  MQTT report with its topic, messages and commands, the PC sensors screen
  from AIDA64, the alert map and the diagnostics screen; the main file also
  has today's power totals and the Shelly and SvitloBot diagnostics. **Nobody
  has run this firmware on a real NM-TV-154**: it was checked by trial builds
  and tests on a computer only. Make a backup before the update and tell us
  how it went. There is still no build with Shelly: its room is kept for new
  functions. Enter the MQTT settings on the MQTT tab after the update: the
  older main file did not store them. The notes "Not on NM-TV-154" further
  down describe version 0.6.1.

- **A second source for the alerts of a region or district.** NEPTUN stays the
  first one. When it does not answer, the panel asks
  [siren.pp.ua](https://github.com/PaulAnnekov/uasiren) about 5 seconds later
  and tries NEPTUN again after 2 minutes. When neither answers, the alert is
  shown as old, never as ended. The settings do not change. The city of Kyiv
  still uses Kyiv Digital only; the districts of Crimea and four districts of
  Luhansk region have no second source
  ([docs/ALERT_SOURCES.md](docs/ALERT_SOURCES.md)). The start and the end of a
  real alert have not been seen with siren.pp.ua yet.

**Fixes and smaller changes**

- **The outage schedule works again during wide emergency outages.** With
  emergency outages in many regions the first answer of SvitloPulse became
  longer than the 8 KB the panel accepted. The panel refused it as "stale or
  oversized" and showed no current schedule; 0.6.0 and 0.6.1 do the same.
  Now it accepts up to 32 KB. Checked on the SmallTV Ultra with an answer
  of 10 KB.
- **A backup source for the outage schedule.** When SvitloPulse does
  not answer or its data is old, the panel takes the schedule from
  outage-data-ua, for 20 operators, Kyiv among them. The title of the Power
  screen then says "Backup plan", and the settings page names the source.
  A small line under the clock says when the backup schedule last
  changed.
  SvitloPulse comes back by itself with its next good answer
  ([docs/POWER_BACKUP.md](docs/POWER_BACKUP.md)).
- **SmallTV Ultra: about 1 KB more free memory** (issue 307). Tables of the
  C library that the panel does not need no longer take memory for good. The
  new functions use some of this room; the rest helps the alert checks while
  the settings page is under heavy use. On the ESP8266, the alert check itself
  now needs 512 fewer free bytes after loading its certificates than another
  request with the short certificate list and an equal receive buffer. In an
  earlier test build (#427; one Ultra run per build, 10 minutes of load and
  3 minutes of recovery) the panel missed 0 of 69 alert checks, before it
  5 of 73.
- **SmallTV Ultra and the other ESP8266 models: no monobank rates again, for a
  steadier connection** (issue 431). monobank needed half of the fast memory
  from which the panel runs its Wi-Fi code. Some panels that worked with 0.6.0
  lost their connection with 0.6.1. The Wi-Fi code now has all of that memory
  back, as in 0.6.0, and the settings page loads faster. When monobank was
  chosen, choose PrivatBank or the National Bank: until then the panel shows
  no rates, and the settings page says why. Checked on two SmallTV Ultra with
  a good signal and on one panel that lost its connection: in the same place
  a trial build with this change made 1206 of 1208 alert checks in almost
  4 hours, a test build without it 55 of 134.
- **SmallTV Ultra: AIDA64 makes room for other downloads** (issue 431). The PC
  sends its readings all the time, also while the panel downloads the weather
  or the outage schedule, and they wait in the memory. When memory is short,
  the panel now closes the connection to the PC for that moment and opens it
  again; the last readings stay on the screen. When an alert check was put off
  for lack of memory, the connection comes back only when there is room for
  both.
- **SmallTV Ultra: back sooner when Wi-Fi stops sending** (issue 431). A test
  panel lost all its free memory within 45 seconds after it lost the network,
  crashed and then showed no alerts for 3 minutes. When Wi-Fi sends nothing
  any more, its library keeps every message in memory. The panel now sees the
  memory run out and restarts in time, without that pause. Why Wi-Fi stopped
  sending is not known yet.
- **SmallTV Ultra: fewer waiting connections to the settings page** (issue
  307). One waits for its turn, before it was five: four unfinished requests
  took so much memory that no alert check could start. When a check that is
  due still has too little memory, the panel closes unfinished requests
  first. In normal use the page opens and saves as before (checked on the
  SmallTV Ultra). A check can still be put off for lack of memory.
- **SmallTV Ultra: fewer broken firmware uploads on a weak Wi-Fi** (issue
  330). When the first packets of an upload got lost, the panel closed the
  connection after 5 seconds without an answer, or almost at once when
  another client waited. It now waits up to 15 seconds and serves the others
  meanwhile. Checked on the SmallTV Ultra with uploads that started 6 seconds
  late: before 10 of 10 broke off, now 0 of 10.
- **MQTT is back sooner when the memory was short more than once** (issue
  423). The panel closes the MQTT connection when an alert check lacks
  memory. After the second time within half an hour it always stayed away
  for 10 minutes, then 20 and 40. These pauses now end after 2, 8 and 32
  minutes when all alert checks in that time were good and enough memory is
  free. Checked on the SmallTV Ultra.
- **The panel asks a silent source less and less often, and says why it
  restarted.** A server that does not answer could stop the screen for up to
  10 seconds, every few minutes. Now each pause is twice the one before, up
  to 10 to 60 minutes; alert checks are not affected. The Status tab names
  the sources that do not answer and says in words why the panel started the
  last time ([docs/SELF_RECOVERY.md](docs/SELF_RECOVERY.md)). Checked on the
  SmallTV Ultra.
- **A slow browser holds the panel for a limited time only.** While the panel
  sends an answer of its web page, no alert check can start, and a client
  that took a little every few seconds could hold it for minutes. Now one
  whole answer has a limit: 20 seconds on the ESP8266, 12 seconds on the
  ESP32 boards. Checked by tests on a computer, not yet on a real panel.
- **Bank rates and the outage schedule load faster on the ESP8266.**
  The panel took these answers from the secure connection one byte at a
  time. The 8.5 KB of monobank needed 1 to 2 seconds, close to the limit.
  Now they come in blocks: the rates took 0.4 seconds on the Ultra
  (checked with 0.6.1-dev4; the schedule part only by tests on a computer).
- **"Save & connect" always tries the network again in setup mode**
  (issue 398). When the network and its password were already saved, the
  button did nothing, and only a power cut helped. Now the panel restarts and
  tries the saved networks at once. A connected panel still restarts only
  when something about the network changed. Checked by tests on a computer,
  not yet on a real panel.
- **The alert frame is whole on the PC sensors screen.** Its left and right
  edge were wiped at the height of the lower lines.
- **The status names sources that fail now and then.** The Status tab has a
  new line, "Failed requests since the start", with a number for each
  source. The uptime no longer starts again from 0 after 49.7 days.
- **Place search: a place abroad keeps its own name.** The Ukrainian name as
  typed is used only for places in Ukraine. The limit of 100 places is for
  each spelling and language.
- **ESP8266: memory of vanished connections comes back sooner** (issue 389).
  When a phone left the Wi-Fi or a server disappeared, the connection the
  panel had already closed could hold up to about 1 KB of memory for more
  than half an hour. Now it is usually freed after 10 seconds without
  progress. Open connections are not touched. Checked on the SmallTV Ultra.
- **Wi-Fi: a slow router gets time to answer** (issues 42 and 436). After a
  drop the panel started a new join every 10 seconds, also when the router
  had accepted it and only the address was still missing. It now waits up to
  30 seconds for the address, and the pauses between joins grow from 10 to
  30 seconds. The next saved network still gets its turn. A normal join on
  the SmallTV Ultra is as fast as before; a slow router was not at hand.
- **Wi-Fi is connected, but answers stay away** (issues 431 and 436). For
  some minutes longer messages to the panel can be lost, and alert checks
  end without an answer. The SmallTV Ultra now joins the network again after
  two such checks in a row, which takes a few seconds, and at most every
  5 minutes when the trouble comes back. All boards count these
  times: `miniLink` in `/api/status` ([docs/LOCAL_API.md](docs/LOCAL_API.md)).
- **The end of an answer is no longer lost** (issue 445). When a server
  closed the connection right after its last bytes, the panel could miss
  them. The answer then counted as incomplete, for example an alert check,
  and was asked for again. Also for the Shelly.
- **Wi-Fi journal for slow joins** (issue 42). The SmallTV Ultra now
  keeps its last 31 Wi-Fi events in memory that survives a restart, but not a
  power cut. They cover the boot scan, each join try, the disconnect reasons,
  setup mode and its channel, and why the panel restarted itself. The status
  answer (`/api/status`) shows them as `wifiLog`, one short line each, for
  example `b3 +12s disc 4`. No network names or passwords are kept. Only the
  ESP8266 builds have it ([docs/WIFI_LOG.md](docs/WIFI_LOG.md)).
- **The Ultra's loader downloads the panel firmware itself.** Its page has a
  new part, "From the Internet": choose the home Wi-Fi in a list, and the loader takes
  the latest release from GitHub, checks it and installs it. Sending a file
  from the phone works as before
  ([src/loader/README.md](src/loader/README.md)).
- **The Ultra keeps its home Wi-Fi when you change from the factory firmware**
  (issue 430). The loader finds the network that the factory firmware saved,
  downloads and installs the latest release at once, without a phone, and hands
  the network to the panel firmware, which joins it at its first start. If
  something fails, the loader's page or **USP-mini-Setup** opens as before.
- **SDC2 and SmallTV ESP32-C2: about 66 KB more room for functions.** After a
  fault inside an Espressif library the serial port now shows an address
  instead of a file and a line. A user's SDC2 has run test versions
  with this change.

# 0.6.1

**Known problems**

- **After an update the panel may take long to come back to Wi-Fi** (issue 42).
  It then shows the QR code of its setup hotspot and keeps trying by itself,
  usually for a few minutes. On the test Ultra this happened after 6 of 50
  updates. If it does not come back within 10 minutes, unplug it from power
  for 10 seconds. The settings are kept.
- **A rare restart by itself on the Ultra is not explained** (issue 333,
  "mac 684"): seen once, on 24 December. The panel starts again by itself.
- **SDC2 with the PC sensors screen has little free memory.** All alert
  checks were good on the panel seen so far. MQTT together with the PC
  sensors has not been tried there.
- **Under heavy use of the settings page an alert check can be skipped** on
  the Ultra for lack of memory (issue 307). With three programs loading the
  page without a pause for 10 minutes this happened once in 64 checks; the
  next check came 5 seconds later. 0.6.1-dev4 had as many refusals.
- **The alert frame has gaps on the PC sensors screen**: its left and right
  edge are wiped at the height of the lower lines. The rest of the frame
  and the bottom line still show the alert.
- **C2, NM-TV-154 and Pro** were not tried on a real panel. They get 0.6.1
  only as a test version ("Get test versions" on the System tab).

**What is new**

- **Alert map of Ukraine**
  (issue 313). A new screen, off until switched on in the settings
  (Screens tab): every region in the colour of its alert, red or yellow,
  with stripes when only some districts have one, and a white line around
  your own region. It says how many regions have an alert and when the list
  came; levels older than three minutes turn grey. The map is for
  information only and never changes the panel's own alert. A panel that
  watches a region takes the map from the list it reads anyway; a panel
  that watches Kyiv asks for the list once a minute, only when that fits
  before the next alert check ([docs/ALERT_MAP.md](docs/ALERT_MAP.md)).
  Not on NM-TV-154 (no room).
- **The status dots can be hidden.** The Screens tab has a new card "Status
  dots": it says what each dot in the top right corner means and has a check
  box for every screen. All dots are shown until you change that. Without
  them an alert is still shown by the bottom line and the colour of the
  screen.
- **Large temperature on the PC sensors screen.** With the new box "Large
  temperature" on the AIDA64 tab, the CPU and GPU cards show the
  temperature in large digits and the load in small ones. Off by default.
- **The outage schedule stays on the screen.** The Power screen used to
  say "no data" when the source marked its own data as old, and it hid the
  schedule during emergency outages. Now the last known schedule of the
  day stays and the title says what is wrong with it: "stale data",
  "emergency outages", or "uncertain" when the source does not confirm it.
  A countdown is still shown only for a current schedule. After midnight
  the schedule already received for "tomorrow" is shown as today's. The
  screen is empty only when the panel has no schedule for that day; it says
  "no plan yet" while the operator has not published one. Emergency
  outages are now also recognised in Kyiv (DTEK): the source reports them
  in a field the panel did not read.
- **During a regional alert the outage schedule goes before the list of
  targets.** The list could take the turn of a schedule update several
  times in a row, and a new schedule then came minutes late. Now the second
  half of an update that has begun is asked for first, and the list follows
  after the next alert check. Alert checks still come before both.
- **The place search finds small villages.** Many Ukrainian villages have
  only a Latin name in the place catalogue, so "Новопетрівка" near
  Zaporizhzhia was not found. A name typed in Cyrillic is now searched in
  Latin letters too. The list shows up to 100 places of one search instead
  of 5, each with its district.
- **Settings page: four small fixes.** Settings changed meanwhile in
  another window or on the phone are no longer put back by a save here;
  when both changed the same one, the last save wins, and two saves at the
  very same moment can still undo each other (issue 355). A tap on a saved
  network in the Wi-Fi list no longer adds it a second time (issue 331).
  "First steps" advises to set a password. The list of power operators
  gives up after 5 seconds when its server is silent.
- **SDC2, SmallTV (ESP32-C2), Pro and NM-TV-154: a slow network no longer
  delays the next alert check** (issue 341). Finding the server's address
  had no time limit, and the connection and the encryption setup each got
  the full time. Now they share one limit, and an answer that stops
  half-way ends in time as well. Checked by tests on a computer, not yet
  on a real ESP32 panel.
- **The settings copy with passwords needs a page password** (issue 383).
  Without a page password anyone on the home network could download "Full
  copy with passwords" and read the Wi-Fi passwords. The panel now refuses
  that copy until a page password is set (System tab, card "Password"). A
  program that downloads `/api/export?secrets=1` from a panel without a page
  password now gets the answer 403. "Export settings", the copy without
  passwords, works as before, and every copy saved earlier can still be
  restored. This stops the plain download only. A panel without a page
  password still lets anyone on the network change its settings, set a
  password of their own or install other firmware. Set a page password to
  protect it.
- **A small New Year surprise.** From 31 December to 1 January the clock
  screen gets a garland, fir trees and snow, counts down to midnight and
  greets you with fireworks for the first hour of the year. The greeting
  stays on the clock screen all day on 1 January. It all comes and goes by
  itself; on 2 January the usual screens are back. Any alert always
  shows the usual alert screen.
- **SD PRO (SDC2) and SmallTV (ESP32-C2): about 60 KB more room in the
  program slot.** The
  system libraries no longer write their own service messages to the USB
  port. All screens and functions stay, and so do the panel's own messages
  there.
- **The panel recovers by itself after a crash.** After a crash it used to
  stay on the CRASH screen, without alerts and clock, until someone
  restarted it. Now it restarts normally after 3 minutes. Using the
  settings page gives 3 more minutes each time, for example for a firmware
  update, up to 15 minutes in all. The crash stays on the status page as before.
- **One cause of restarts by itself is gone on the Ultra** (issue 333). The
  panel sends the router a short message when it has heard nothing back for
  10 seconds. When the Wi-Fi library of the ESP8266 had no free buffer for
  it, the library stopped on purpose, and the panel restarted. Now such a
  message is left out, and a short silence of the router passes without a
  restart. If the router stays silent for 30 to 40 seconds, the panel
  joins the network again by itself, and only restarts when that has not
  worked for 3 minutes.
  `/api/status` counts the messages (`wifiKeepAliveSkips`,
  [docs/LOCAL_API.md](docs/LOCAL_API.md)). Another stop inside that
  library, seen once on 24 December ("mac 684"), is not explained by this
  and may still happen.
- **A lost alert answer is asked for again sooner.** After a failed alert
  check the next one now comes after 5 seconds, then 10, 20 and 30 (was
  always 30), so one lost answer usually no longer turns the screen to
  "state unknown". A server that fails again and again keeps the 30
  seconds, so that the other data still gets its turn. When the server refuses the panel (HTTP 403 or 429) the
  pause stays 2 minutes.
- **A silent weather server holds the panel less.** The panel gives up on
  a weather request after about 10 seconds instead of 16, also when the
  server takes the connection and then says nothing, and tries again
  after 1, 2 and then every 5 minutes instead of every minute.
- **MQTT is back sooner after a short lack of memory** (issue 307, mainly
  the Ultra). When an alert check cannot start for lack of memory, the
  panel closes the MQTT connection to free some. It then stayed away for
  5 minutes, even when the check succeeded 3 seconds later. Now it comes
  back after 30 seconds, once three alert checks in a row were good and
  enough memory is free. If that happens again soon, the long waits stay.
  `/api/status` keeps the last such check as `miniAlertSkip`: when it
  was, how much memory it saw and how long the next good check took.
- **Alert checks need less memory on the Ultra** (issue 307). They now load
  the two certificates that the alert servers use instead of three, so a
  check is less often skipped for lack of memory. If a server changes to
  another chain, the next check uses all three again.
  The panel also asks for less free memory before it loads these two, as
  they need less room; the check right before the connection is unchanged.
- **Fuel prices need less memory on the Ultra.** Their request now loads
  only the certificate that its server uses, as the sports calendar does.
  Before, it was sometimes skipped for lack of memory, and the prices came
  later or stayed old.
- **More stack in reserve on the Ultra.** The start of a secure connection
  used the small main stack for one large step. That step now runs on the
  second stack of the TLS library, as the rest of the connection does.
- **SvitloBot screen as a timer.** A colour band tells the state in large
  letters: green "СВІТЛО Є", gold "СВІТЛА НЕМАЄ", grey when it is not
  known. Below it the length in large digits ("3 год 12 хв") and since
  when ("з 11:14", with the date after a day; "або раніше" when the panel
  did not see the state begin, or "або більше" while the panel does not
  know the time). Very long states are shown in whole hours, then in
  whole days. The three service lines became one at the
  bottom: a green dot and "Прийнято 3 хв тому" while all is well, a gold
  line when something needs a look (the channel key, no answer from the
  service, the request limit, a Shelly or ping device not checked). The
  age of the last report taken stays on the status page. This also fixes
  the length drawn in the smallest letters after ten hours in Ukrainian
  ("БІЛЬШЕ 10 ГОД 12 ХВ" did not fit the line).
- **SD PRO (SDC2), SmallTV (ESP32-C2) and SmallTV Pro: the same functions
  as on the Ultra.** Each of the three files (main, `-shelly`, `-nopower`)
  now has the same screens and settings as the Ultra file of the same
  name. New on SDC2 and C2: the MQTT report to a broker and Home
  Assistant, the "Home server" screen with its MQTT topic, short messages
  and commands, and Formula 1 in every file. New on all three: the alert
  map and the PC sensors screen from AIDA64
  ([docs/AIDA64.md](docs/AIDA64.md)), both off until switched on in the
  settings. The files with Shelly stay for SDC2 and C2, so a panel with
  the Shelly build of 0.6.0 moves to the new one as before. NM-TV-154 keeps
  its own smaller set. A user's SDC2 has run test versions of 0.6.1 with the
  PC sensors; MQTT was off there. C2 and Pro: checked by build and host
  tests only, no such panel was at hand. After the update enter the MQTT settings on
  the MQTT tab: the older main files of SDC2 and C2 did not store them.
- **An impatient program on the network no longer costs alert checks**
  (issue 307, Ultra and the other ESP8266 files). A program that asks the
  panel for its status with a short timeout (1.5 s in the case found),
  gives up and asks again could keep the panel busy without end when it
  was already asking while the panel started: the panel spent one second
  on every request the program had already given up, the list of waiting
  connections stayed full, and about half of the alert checks were
  skipped for lack of memory until the program stopped. The panel no
  longer waits when it answers a request whose sender has already closed
  the connection. The request itself is carried out as before.
- **Back on Wi-Fi sooner** (issues 298 and 42). When the panel cannot join
  at the start, for example because the router is not ready after a power
  cut, it opens the setup hotspot (the QR code on the screen) and tries the
  saved networks again. The first of these tries now comes after 15
  seconds and the later ones 30 seconds apart (90 in version 0.6.0). The
  tries wait only while a person uses the settings page on the hotspot, and
  at most 5 minutes after the last thing done there. A phone that joined the
  hotspot by itself no longer keeps the panel off the home Wi-Fi (checked by
  tests on a computer, not yet with a real phone). If the router has let the panel in but has not given it an
  address yet, the panel waits once more, up to 30 seconds, instead of
  giving up. Nothing changes while the panel is on Wi-Fi.
- **monobank rates on the Ultra and the other ESP8266 models** (issue
  146). The exchange rates can now come from monobank on these panels
  too, with USD, EUR and a PLN cross rate. The answer of monobank needs a
  9 KB receive buffer, so the panel builds now keep a second memory area
  for it, taken from the instruction cache. Alerts still come first: the
  rates are asked in the same low-priority turn as before. Before going
  back to 0.6.0 or older, choose PrivatBank or the National Bank. See
  [docs/ULTRA_MONOBANK_IRAM.md](docs/ULTRA_MONOBANK_IRAM.md).
- **Commands from Home Assistant** (issue 108, phase 4). Off by default:
  with "Take commands from Home Assistant" on the MQTT tab, the panel
  listens to `<topic>/set` and takes only three commands: brightness
  (until the settings are saved or the panel restarts), which screen to
  show now, and a short message. Home Assistant gets them as the controls
  "Brightness", "Show screen" and "Message" by discovery. Retained commands
  are never carried out, anything not on the list is refused, and alerts
  come first. The state message now has `brightness`. Not on NM-TV-154.
  See [docs/MQTT_HOME_ASSISTANT.md](docs/MQTT_HOME_ASSISTANT.md#commands-from-home-assistant).
- **Short messages over MQTT** (issue 108, phase 3). A JSON text with
  the key `notice` (and no `items`) on the topic for the Home server screen is shown on the
  whole screen like `/api/notify` (`sec` 3 to 60, optional `id`). A repeat
  of the last message is not shown within five minutes, at most one message is
  shown every 10 seconds, retained messages are never shown, and alerts
  come first. The test alert now also removes a message on the screen,
  from MQTT or from `/api/notify`. Not on NM-TV-154. See
  [docs/MQTT_HOME_ASSISTANT.md](docs/MQTT_HOME_ASSISTANT.md#short-messages-on-the-whole-screen).
- **Layouts and colours on the "Home server" screen** (issue 108, phase 2).
  The JSON text of `/api/widgets` and of the MQTT topic may now choose
  `"layout":"single"` (one large value) or `"status"` (a large value with
  a status text), round a value (`"d"`), colour it green, yellow or red
  (`"st"`, or `"lo"` and `"hi"` limits; yellow and red also get `!`),
  keep old values on the screen in grey with an "Old: N min" line
  (`"keep"`), and set how long the screen stays in each turn (`"sec"`).
  Texts without these fields look as before. See
  [docs/LOCAL_API.md](docs/LOCAL_API.md#show-values-from-a-home-server).
- **Request line and headers of the web page (Ultra, ESP8266).** The
  panel no longer lets a client send a line of any length or headers one
  byte at a time. A line over 1 KB or more than 64 header lines gets
  `431`, headers that take longer than 2 s get `408`, a doubled or
  malformed Content-Length gets `400`, and a multipart form is taken only
  by the firmware upload (`415` elsewhere). A `GET` that announces a
  body is refused too (`413`, or `501` with `Transfer-Encoding`). See
  [docs/LOCAL_API.md](docs/LOCAL_API.md).
- **Time limit for a request body (Ultra, ESP8266).** The web page now
  gives the whole body of a request at most 3 s; a slower one gets
  `408`. Before, only a pause of 5 s ended the read, so a client sending
  a byte every few seconds held the panel, alerts included, for as long
  as it liked. The firmware upload is not affected (issue #95).
- **Request line and headers of the web page (SDC2, C2, NM-TV, Pro;
  ESP32).** The limits of the ESP32 web server are now as strict as on
  the Ultra: lines of at most 1 KB (`414` for the request line, `431`
  for a header), 2 s for all the headers (`408`, was 10 s), and a
  multipart form of at most 8 text fields with lines of at most 1 KB
  (was 32 fields with lines of 16 KB). A form over these limits is
  dropped without an answer.
  These boards do not count header lines and do not check the
  Content-Length for doubles (issue #95).
- **Receive limits of the web page** (plain request bodies only; partial
  protection, the rest in issue #95).
  Every address of the web page and
  of the local API now takes a request body of at most a set size (8192
  bytes for the settings, 512 for a message, less for the buttons) and
  refuses a longer one with `413` before reading it. Before, the panel
  read the whole body into memory first, as long as the request said, and
  only then refused it. Requests sent in pieces (`Transfer-Encoding`) are
  refused with `501`. A body within the limit that does not fit into the
  free memory at that moment (an 8 KB settings file while the panel is
  busy with a download) gets `503`, before it is read or, on the Ultra, as
  soon as the memory runs out while reading: before, the panel could
  stall for 5 seconds on it, alerts included. Multipart forms are
  not covered yet.
  See [docs/LOCAL_API.md](docs/LOCAL_API.md).
- **More memory for alert checks on the ESP8266 boards.** The panel
  kept server addresses, log messages and text formats in RAM. They now
  stay in flash, and a few shared tables are stored once. This gives back
  about 1.7 KB of RAM on the SmallTV Ultra (static RAM 44,248 → 42,548 B),
  a little more than the new features of this version took. Before this,
  an alert check was sometimes skipped with "TLS heap after trust" while
  the panel was idle. The names of the settings and of the values in
  downloaded answers (JSON keys) stay in flash as well. Nothing changes in
  what the panel shows or asks, or in its settings files.
- **MQTT and Home Assistant (first step).** The panel can report its own
  state to an MQTT broker in the home network: the alert state, Wi-Fi
  signal, free memory and uptime, once a minute, plus "online"/"offline".
  With "MQTT discovery" Home Assistant adds the panel as a device by
  itself. Off by default; set it up on the new **MQTT** tab. The panel
  only sends: it takes no commands and shows no Home Assistant data yet.
  The connection is not encrypted, so use a broker in your home network.
  Alert checks keep their priority. On the NM-TV board only
  the NoPower build has it: the main build has no room. See
  [docs/MQTT_HOME_ASSISTANT.md](docs/MQTT_HOME_ASSISTANT.md).
  When an alert check is short of memory, the MQTT connection steps
  aside: it closes and tries again after 5 minutes, then up to an hour.
- **Home server values over MQTT.** The "Home server" screen can also take
  its values from one MQTT topic: set "Topic for the Home server screen"
  on the MQTT tab and publish the same JSON text as for `/api/widgets`
  there. Off until a topic is set. Only fresh messages are shown: an old
  retained one is skipped, so send the values again before their `ttl`
  runs out. The Status tab says whether the broker accepted the
  subscription and why the last message was not shown. The NM-TV builds
  leave it out. See
  [docs/MQTT_HOME_ASSISTANT.md](docs/MQTT_HOME_ASSISTANT.md).
- **Today's totals on the "Plan vs actual" Power screen.** With the
  layouts "Plan vs actual (Shelly)" and "Plan and IP estimate
  (SvitloBot)", the bottom line now takes turns every 8 seconds: the
  reading now, then today's totals since midnight, for example
  "ON ~9:10 OFF ~3:05 UNKNOWN ~2:00", then "OFF PLAN ~0:40  DATA 85%",
  one small line at a time.
  The "~" means an estimate: the panel keeps one reading per five
  minutes, so the totals are counted in five-minute steps, and nothing
  after the last reading is counted. A minute without a clear answer is
  unknown, never off. "Off plan" counts only minutes with a known state
  and a clear plan, not the whole day. With the IP layout "off" means the
  router did not answer, an estimate rather than a measured voltage, and
  the line says "IP ESTIMATE" in place of "DATA". No new requests,
  nothing written to flash; the totals start again after a restart. On
  the two days a year when the clocks change, the whole day is unknown. Not
  on NM-TV-154: its firmware has no room for it (build flag
  `USP_MINI_POWER_TOTALS=0`), and its "Plan vs actual" screen stays as
  before.
- **The clock screen shows the weather in short.** While the main place
  has a fresh forecast, the date line also shows a small weather picture
  and the temperature there: `Чт 17.12.2026 ☁ -3°C` (the week day is short
  then, so the line fits). The full weather stays on the weather screen.
  Without a fresh forecast the line is as before: `Четвер, 17.12.2026`.
- **NM-TV-154: no Shelly build any more.** Its program slot had no
  room left for the new features together with Shelly, so Shelly is
  dropped there: the release has no `-nmtv-shelly` file, and the update
  list no entry for it. **A panel with the former
  Shelly build no longer finds updates by itself.** Move it to the main
  build once by hand: on its web page check for updates online and pick
  the main build in the "Build" list, or install
  `usp-mini-<version>-nmtv.bin` from a file. After that it updates as usual. The main build
  has no voltage screen, no Shelly requests and no SvitloBot report by
  Shelly (choose another SvitloBot way on the web page). The Shelly
  settings stay in the config file. The other boards keep their
  Shelly build.
- **Cost of running a generator.** The web page (Rates, card "Fuel
  prices") counts what a generator costs from its consumption in litres
  an hour, the hours and the fuel, at each chain the panel has prices for.
  Old prices are marked, and without prices no cost is shown. The values
  stay in the browser; the panel only adds its fuel prices to its status
  ([docs/FUEL_PRICES.md](docs/FUEL_PRICES.md)).
- **NM-TV-154: no fuel screen.** Its program slot has no room left for
  the fuel screen together with the generator cost, so NM-TV-154 builds
  are made without both. A fuel screen chosen before is simply not shown;
  the other boards keep it.
- **The network name shows the model.** The automatic name is now
  `usp-<model>-<last 6 characters of the Wi-Fi MAC>`, for example
  `usp-ultra-a1b2c3` (model words: `ultra`, `sdc2`, `c2`, `nmtv`, `pro`).
  Panels with the old automatic name `usp-mini-<12 characters>` get the new
  name after the update: bookmarks and router entries by the old name stop
  matching, a reservation by MAC keeps working. A name typed by hand stays,
  even one of the new form saved before; a new name of the form
  `usp-<model>-…` can no longer be saved by hand (leave the field empty),
  in any letter case: `USP-Ultra-…` is the same network name.
  The 6 characters are not unique across MAC vendor prefixes. See [docs/UNIQUE_HOSTNAME.md](docs/UNIQUE_HOSTNAME.md).
- **Second weather place.** The web page (Place) takes one more place, for
  example Kyiv while you live in Warsaw. It gets a weather screen of its
  own, "Weather, second place" in the screen list, with the same lines and
  forecast as the main one. Only the weather is shown for it: the time
  zone, sunrise and sunset, the alerts and the air quality follow the main
  place. The panel asks for it once in 15 minutes, in a free moment after
  the alerts and the main weather, and not during an alert: after 45
  minutes without a fresh answer the screen says that the weather is old.
  It is off until a place is chosen; old settings and saved screen orders
  are kept, and the new screen goes right after the weather screen.
- **Values from a home server.** A new screen, off by default, shows a
  title and up to four values that a smart home or a script sends to the
  panel with `POST /api/widgets`, for example the charge, runtime and load
  of a UPS. Switch it on under Screens -> Screen rotation -> "Home server
  values". The values stay on the screen for `ttl` seconds (10 to 3600) and
  the screen leaves the rotation when they get old, so old numbers are not
  shown as current; a value that is not known is shown as a dash, never as
  0. A request with any mistake is refused as a whole, with the reason.
  Alerts come first: when an alert check is short of memory, the panel
  drops these values and takes none for five minutes.
  See [docs/LOCAL_API.md](docs/LOCAL_API.md). Saved screen orders are
  kept, and the new screen goes to the end. On NM-TV-154
  only the `-nopower` file has it (the main file has no room), and that
  file has no diagnostics screen to make room for it.
- **World clock screen.** A new screen, off by default, shows the time of
  up to four cities as tiles, for example Warsaw, London, New York and
  Tokyo. Pick each city under Screens -> World clock: from the zone list
  or by searching the city name, and give it a short name for the screen.
  A small +1 or -1 after a time means that the city already has the next
  day (or still has the previous one). The time comes from the panel's
  own clock and each city's time zone rule, with summer time and half or
  quarter hour zones: no extra requests. The screen goes right after the
  clock screen in the rotation; old settings and saved screen orders are
  kept. A zone whose summer time rules change later needs to be picked
  again on the web page. The second clock and the world clocks now take
  only time zone rules in whole quarter hours with offsets of real zones
  (UTC-12 to UTC+14), as the web page has always made them. A second clock
  saved by hand with another rule is switched off after the update, and a
  settings file with such a rule is refused on import: pick the city again.
- **Formula 1 screen.** A new screen, off by default, shows the next race
  weekend: its name, the time left until the next session ("через 2 дн 5
  год") and the day and time of every session in the panel's time zone;
  started sessions are grey. Tick "Formula 1" under Screens. A job on
  GitHub reads the calendar of the Jolpica F1 service every six hours
  and publishes one small file; the panel downloads it about every six
  hours, only while the screen is on and only in a free moment after the
  alerts and the weather. The screen says only when a session is planned
  to start, never that it is running or over. A calendar older than two
  days is marked as old, after two weeks it is hidden. The screen goes to
  the end of the rotation; old settings and saved screen orders are kept.
  See [docs/SPORTS.md](docs/SPORTS.md).
- **No empty PLN row with PrivatBank.** PrivatBank's card rates have no
  PLN, so with that source the currency screen showed `PLN` with no rate.
  Now the screen shows only the chosen currencies that the source gives.
  In the web page the PLN box is greyed out while PrivatBank is chosen;
  its tick is kept and saved, so PLN shows again with another source. A
  choice of only PLN with PrivatBank is not saved. A saved copy of settings with such a choice
  still loads; the screen then says that the source has none of the chosen
  currencies. Monobank on the ESP8266 is treated the same way.
- **Place search finds local names abroad.** Open-Meteo finds a name only
  in the language of the search, so "Warszawa" typed on a Ukrainian page
  found a park in Ohio instead of Warsaw. The page now also searches in the
  browser's own language (Polish in a Polish browser). A picked name keeps
  only letters the screen can draw: "Łódź" is saved as "Lodz" (before, the
  marked letters were shown as gaps). Names saved earlier stay as they are:
  pick the place again to fix one. Saving "Custom location" without a
  picked place now says how to find it, instead of asking for latitude and
  longitude.
- **Status shows the last valid alert answer.** `/api/status` has two new
  fields: `miniAlertGoodChecks` (alert checks with a valid answer since the
  start) and `miniAlertGoodAgeSec` (seconds since the last one). Before,
  the status showed only how many checks started and how late, not whether
  any of them got a usable answer. See [docs/LOAD_TIMING.md](docs/LOAD_TIMING.md).
- **Choice of the second search language.** An English or Ukrainian
  browser in Poland still searched in English, so Polish names were not
  found. Place (web page) has a new "Second search language": pick, for
  example, Polski, and every place search on the page (main place, second
  clock) looks in the page language and in Polish. "Browser language"
  keeps the old behaviour. A search still makes at most two requests. The
  choice is kept in this browser only; the panel stores nothing for it.
- **Alert checks wait less for the weather.** An alert check that was
  due could start more than 2 s late when a weather download had just
  begun: it waited for the download and then for a 2 s pause after it.
  Now a weather download starts only when at least 6 s are left before the
  next alert check, and a due alert check skips that pause. A usual
  weather download (about 2 s) no longer makes an alert check late. A slow
  or failing weather server still can make it late.
- **ESP8266: more stack room when settings are saved.** Saving settings
  from the web page kept a full spare copy of the settings on the 4 KB
  stack until the file was written (with the world clocks the lowest free
  stack fell to 256 bytes). The spare copy is now kept in the heap only
  for the time of the save. With no memory for it the save is refused
  ("could not save settings") and nothing is changed.

# Ukraine Status Panel Mini 0.6.0

## Changes in 0.6.0

- **More devices.** One firmware for all seven devices that smalltv-mod
  supports. New builds: SmallTV ESP32-C2 (`-c2`), NM-TV-154 (`-nmtv`) and
  SmallTV Pro (`-pro`), three builds each, and one factory file per board
  for the first install over a USB cable. These three boards, the first
  SmallTV and the SDPro clock have **not been tested on real hardware**:
  use them at your own risk and take a backup first
  ([INSTALL_ESP32_EN.md](INSTALL_ESP32_EN.md)). SmallTV-Ultra and the SDC2
  board are tested.
- **An update file is checked for its board.** Every ESP32 file carries
  the board name and the memory layout it was built for. The panel refuses
  a file for another board or layout before anything is written.
- **Crypto rates screen** (off by default; web page: Rates). Up to three
  coins out of 24, with a search by symbol, in US dollars from Kraken. One
  request every 5 minutes; prices older than 15 minutes are marked old and
  dropped after an hour. Never asked during an alert.
- **Rates tab in the web page.** Bank rates and crypto rates are two
  screens, each with its own settings, and the tab has its own Save button
  that changes nothing else.
- **Plan and fact on the Power screen** (two new layouts). Under the
  published schedule the panel draws what really happened: the voltage of
  the chosen Shelly phase, or the answers of a device watched by its IP
  address (the SvitloBot check). A failed reading is never drawn as "no
  power".
- **SvitloBot status screen** (off by default): the local source, the
  last report and its result.
- **Own screen order** (web page: Screens). Move the rows, save, or put
  the default order back. By default the Shelly and SvitloBot screens are
  last.
- **Own network name for every panel.** The default name is `usp-mini-`
  and the twelve characters of the Wi-Fi address, so two panels in one
  network no longer share a name. A name typed by hand stays.
- **ESP8266: less memory during HTTPS.** Each source loads only the
  certificates it needs, in binary form, without the temporary copies the
  text form needed. The reading code is split into small steps, which
  leaves more free stack (832 bytes at the lowest point on the test panel,
  596 before).
- **Shorter waiting for a silent server.** The handshake limit is 10 s
  instead of 20 s (a good server answers in 0.8 to 2.4 s), so a dead source
  holds the screen and the alert checks half as long.
- **Update lists per board.** A panel reads at most 2048 bytes of its
  list. `firmware/latest.json` keeps the ESP8266 and SDC2 builds; C2,
  NM-TV-154 and Pro read `firmware/latest-<board>.json`.
- **Nearest target in a regional alert.** When NEPTUN knows where a
  target is, the alert screen names the nearest one: what it is, about how
  far from your place and on which side ("БПЛА ~23 КМ / НА ПН-СХ ВІД ВАС"),
  or "approaching" when it flies towards you. The other screens show it in
  one line at the bottom. The place of the panel is the weather place.
  Targets farther than 300 km and targets NEPTUN marks as old or closed
  are not named.
- **Fuel prices screen** (off by default; web page: Screens). Petrol A-95,
  diesel and gas at up to four chains of your choice: WOG, OKKO, KLO, BVS,
  Marshal, Autotrans. The panel downloads one small file about every three
  hours; the file is collected from the public price pages of the chains
  ([docs/FUEL_PRICES.md](docs/FUEL_PRICES.md)). Prices older than 36 hours
  are grey and marked as old, after a week they are hidden.
- **A switched-off screen asks for nothing.** Weather, power schedule,
  bank rates, crypto and fuel are downloaded only while their screen is
  in the list. The settings of a switched-off screen are kept.
- **Power screen: emergency outages.** When the source reports emergency
  outages, the screen says so (with the expected return time when it is
  known) instead of a countdown of a schedule that no longer applies.
- **All-clear note.** For 10 minutes after an alert the bottom line says
  "all clear", how long the alert lasted and how many there were today.
- **Curfew hours** (web page: Alerts). Type the hours of your region;
  during the curfew the bottom line says until when.
- **Weather: wind, ice warning, air quality.** Wind speed; a yellow ice
  warning for rain at +1 °C or colder and for freezing rain; an optional
  line with the air quality in one word (off by default; Open-Meteo Air
  Quality, forecast data, once an hour).
- **Weather tab in the web page.** The forecast, the air quality and a
  box for each line of the weather screen: feels like, humidity, wind and
  the ice warning. A line switched off is only hidden (these values come
  with the temperature in one answer); the lines left stand in the middle
  of the free room. The place stays on the Place tab.
- **SvitloBot screen in plain words.** In large letters: the power is on
  or off, and for how long.
- **For a smart home** ([docs/LOCAL_API.md](docs/LOCAL_API.md)). From the
  home network a program can show one screen now, show a short message or
  run a 5-second alert test. The web page has a "show now" button for each
  screen and a test alert button.
- **Web page.** A light and a dark look (System → Page theme; by default
  as on your device), one plain line about the state of the panel on the
  Status tab, a first-steps card for a new panel, and a link to the
  release text next to a found update.
- **Settings export without passwords.** "Export settings" now saves a
  file without the Wi-Fi, hotspot and page passwords and without the
  SvitloBot key. Restored on the same panel, it keeps the stored ones.
  "Full copy with passwords" gives the old file after a warning. The
  browser is told not to keep either file.
- **Safer saving.** A wrong value for the second clock, the district,
  Shelly or SvitloBot is now refused with a message and nothing is saved
  (before, it was left out and the page still said "saved"). Settings
  longer than 8 KB are refused. After a save the page reads the settings
  again and shows what the panel really keeps.
- **Firmware upload: the page waits for the panel.** After an upload the
  page waits until the panel has restarted and says which version and
  build it runs, or that it has not come back. For a file from the update
  list another version than the chosen one is reported as an error.
- **Calmer web page.** While a save, a firmware upload or the Wi-Fi
  search runs, the page does not ask the panel for its status (the panel
  answers one request at a time). A failed Wi-Fi search says so instead
  of showing "Scanning..." for ever. Values on the Status tab are shown
  as plain text.
- **Test versions** (off by default; System → Firmware update → Get test
  versions). The panel and the page then also offer test builds made
  before a release.
- **Browser install page** for the C2, NM-TV-154 and Pro boards: the first
  install over a USB cable from Chrome or Edge, without extra programs.
- **ESP8266: memory.** The web server keeps its list of addresses in
  flash, and screen words are kept in flash too, which makes room for the
  new features.
- **Alerts stay first under load.** An alert check that could not start
  because memory was short for a moment (for example while the web page
  was loading) is now tried again after 3 seconds, up to five times in a
  row, instead of after 30 seconds.
- **ESP8266: the web page loads on a weak Wi-Fi.** The web server gave
  an answer up when the browser took no data for 1 second, so one lost
  Wi-Fi packet (sent again after 1 to 3 seconds) cut the settings page or
  the settings part way. The page and the settings now wait 4 seconds.
- **Air quality: no made-up "good".** For an hour without values the
  service answers with zeros; the panel now treats that as "no data"
  instead of showing index 0.
- **Tools.** `tools/build_release_set.py` builds and checks every board;
  `tools/verify_release_images.py` checks each release file with the check
  of its board; `tools/panel_soak.py` watches a panel over its status page
  (power, services or a full day) and reviews saved logs.
- **Tested.** The release file on a SmallTV-Ultra (ESP8266, Shelly
  build): load tests of 15 and 30 minutes without a restart, 1052 loads
  of the settings page without a failure; alerts, weather, the power
  schedule, rates and fuel prices answered. Earlier test builds of 0.6.0,
  made before the features of 14 December: 7 h 40 min on the same panel
  without a restart, and 11.6 h on an SDC2 (ESP32-C2) at a tester. Host
  tests: 78 of 78.

## Changes in 0.5.4

- **Full-screen alert in rotation** (off by default; web page: Alerts,
  "Full-screen alert in rotation"). With the priority alert screen off,
  the large alert screen joins the rotation as the last screen while an
  alert is on, also when the alert data is old (no network). After the
  all-clear it is taken out; if it was on screen, the first screen follows
  at once. The other screens keep their turn when the alert screen comes
  or goes. With the priority screen on the box is greyed out and keeps its
  value. Example: clock, weather and power at 15 s each give a 60 s cycle
  with the alert screen a quarter of the time (USP-091, USP-092, USP-095).
- Old settings without "miniAlertInRotation" work as before (USP-096).
  New host test tests/test_rotation.cpp: active and old alert data, the
  all-clear, switching the priority screen during an alert, a 24-hour
  alert and millis() overflow (USP-097, USP-098).

## Changes in 0.5.3

From the deep review of 0.5.2 (owner's choice: seconds and clock colours):

- **Compact seconds can go upper right or lower right** (web page: Clock,
  "Compact seconds"). "As before" keeps the 0.5.2 look. Without a second
  clock the right-hand places use the 56 px clock font, so HH:MM and the
  seconds fit side by side (USP-071).
- **Own colours on the clock screen:** hours and minutes, the colon,
  seconds, date, city name and the second clock, each on its own (web
  page: "Clock colours"). Ready sets: Standard, Pure black, Amber, Ice
  blue, Terminal, Night red; a set fills the colours and the background,
  which can then be changed (USP-072, USP-073).
- **Colours stay readable:** a colour too dark for the background (as the
  panel shows it, with its colour gains) is not used; that part keeps its
  usual colour. Alerts, warnings and the alert line never use these
  colours (USP-075).
- **New screen: exchange rates** (off by default; web page: Screens,
  "Exchange rates", and the "Exchange rates" card). USD, EUR and PLN in
  hryvnias, from PrivatBank (card rates), monobank or the National Bank
  (official rate), asked once an hour as the lowest priority request
  (never during an alert, never between the two power schedule requests).
  monobank's PLN is shown as a cross rate, the National Bank's with its
  day; PrivatBank has no PLN card rate ("-"). Rates older than 3 hours are
  grey with a yellow "old" line; after a day they are dropped. The answers
  are read item by item, so even monobank's 8.5 KB list needs little
  memory; certificates are checked as for the other sources (USP-066..069).
- **monobank only on SDC2:** its server needs a larger TLS buffer than the
  ESP8266 can spare next to the other sources, so on the SmallTV it is
  greyed out in the web page and never asked.

## Changes in 0.5.2

From the outside code review of 0.5.1:

- **SvitloBot: no "power on" from old checks.** When the Shelly or ping
  checks stop for 3 minutes, the panel no longer keeps saying "power on":
  the state becomes "waiting" and nothing is sent (the service then
  decides by itself after its own wait). After such a pause the failed
  checks are counted from zero (USP-026).
- **SvitloBot: a ping answer counts only for its own device.** A check that
  was still running when the device address or the mode changed is thrown
  away (USP-028).
- **SvitloBot and Shelly work without the right time.** Before the clock
  is set (NTP blocked), the plain HTTP requests (Shelly, SvitloBot) still
  run; alerts, weather and the schedule wait for the clock as before
  (USP-030).
- **SvitloBot keeps the service's limit** of 2 requests in 45 seconds also
  when the power goes off and on quickly, waits a minute after "too many
  requests" (HTTP 429), and keeps the limit when the settings are saved
  again with the same channel (USP-032).
- **The countdown says when the plan has a gap.** If the plan says nothing
  about some time before the next outage, the card says "ВІДОМЕ ВІДКЛ.
  ЧЕРЕЗ" ("KNOWN OFF IN") in gray: another outage may come first. If an
  outage goes on and the plan says nothing about the time after it, the
  card says "ДО КІНЦЯ ПЛАНУ" ("PLAN ENDS IN") (USP-035).

From the screen feedback on 0.5.1:

- **Large hour cells: progress bar and note by choice.** Two new boxes
  under Power, "With large cells: progress bar" and "With large cells:
  note "plan, not live"" (both off, so the screen stays as in 0.5.1).
  With the bar the card keeps its old height; with the note the bottom
  line stays and the title says "Електрика" again. The cells take the
  room that is left (24 to 35 points high).
- **Weather screen easier to read** (USP-038…043): the weather name and
  the two lines under it are 4 points higher, with 5 points more space
  between "ВІДЧУВАЄТЬСЯ" and "ВОЛОГІСТЬ". In the forecast cards the day
  temperature is larger (size 3, was 2), the night one too (size 2, was
  1), and the date and both temperatures are in the middle of the card.
  A value too wide for its card gets a smaller size. Checked from -33 to
  +43 degrees, in all three languages.

## Changes in 0.5.1

From the outside code review of 0.5.0:

- **"No outages" only for a whole plan.** When the plan of the operator
  leaves some time out (a gap between its intervals), the power card no
  longer says "БЕЗ ВІДКЛЮЧЕНЬ" or "СЬОГОДНІ ВСЕ": it says "ПЛАН НЕПОВНИЙ"
  ("PLAN INCOMPLETE") in gray. The List layout says "Відомих відключень
  немає" ("No known outages") instead of "no more outages in the plan".
- **An outage across midnight is one row** in the List layout, as in the
  countdown: "22:00-02:00, 4 год" instead of 22:00-24:00 and 00:00-02:00.
- **The Grid layout draws less.** Each minute nothing on the grid is drawn
  again; when the hour changes only the two cells whose white frame moves.
- **SDC2: the firmware is confirmed later and more carefully.** A new
  firmware tells the boot loader "it works" 2 minutes after its start-up
  has finished (was 30 seconds from power-on), not in rescue or safe mode
  and not with unreadable settings ("CONFIG OFF"). A failed confirmation is
  tried again every minute. The setup hotspot counts as working; no
  Internet is needed. The rescue mode counter is unchanged (30 seconds).
- **The "↑ new version" notice goes away after 2 days without a working
  update check** also while the panel is offline or holds checks back
  (before, it was only looked at when a check ran).
- **The file check test fails without a file** or with a missing file,
  instead of passing with nothing checked.
- **Stricter reading of the NEPTUN lists.** Fields the panel does not use
  are still skipped, but they must be valid JSON: exact true/false/null,
  real numbers, matching brackets, commas and colons, JSON escapes, valid
  UTF-8, at most 16 levels deep. A broken list is not used at all (the
  last good state stays, then turns stale). A field the panel uses must
  not come twice.
- **All-clear for a region needs fetches close together.** The region must
  be missing from fetches no more than 65 s apart for a minute. After a
  longer pause (offline, failed fetches) or a list that conflicts with the
  one before, the minute starts again, and an all-clear already shown is
  taken back until then.
- **The update check reads latest.json exactly.** The entry for the
  panel's build must have exactly that build's file name, a full SHA-256
  and a whole size the board takes; otherwise the list counts as broken.
  The web page uses the same table of builds and file names.
- **The release job checks more before it publishes.** From 0.5.0 on the
  folder must hold exactly the six panel images, our loader (at most
  464 KB) and optionally the official spare loader; latest.json must be
  for this version and list exactly the builds, never a loader. All host
  tests run first (`tools/run_host_tests.py`). The tag is made by git on
  the checked commit itself and checked on GitHub before the release is
  created on it.

From the screen feedback on 0.5.0:

- **Large hour cells in the Grid layout** (Power -> "Large hour cells",
  off by default). The countdown card loses its progress bar and the note
  "ПЛАН, НЕ ФАКТ" is left out; the title then says "План · 2.1" instead of
  "Електрика · 2.1", so it stays clear that this is a plan. Tomorrow's
  band is drawn only when tomorrow's plan is known. The cells grow from
  26 x 24 to 26 x 35 points (26 x 29 with tomorrow's band). Without the
  setting, and in the Bands and List layouts, the screen is as before.
- **The text of the alert footer is in the middle.** "ТРИВОГИ НЕМАЄ" and
  "КИЇВ" (and the alert lines) now have the same free space above and
  below; before, the text sat low with almost no space under it.
- **Weather: "+5°C"** with a real degree sign (was "+5 C"), also in
  "ВІДЧУВАЄТЬСЯ -1°C", and "ВОЛОГІСТЬ: 81%" with a colon.

New:

- **SvitloBot power reports.** Own tab "SvitloBot": the panel tells a
  svitlobot.in.ua Telegram channel when the power goes off and on.
  "Panel itself" (every build) pings once a minute while the panel works.
  "By Shelly" (builds with Shelly, panel and router on a UPS) pings while
  the Shelly answers with 50 V or more, and sends "no power"
  (`channelPingOff`) once when the Shelly has been silent or without
  voltage for the chosen time (60-300 s, 120 by default) and missed 3
  checks in a row. Nothing is sent before the Shelly's first answer after
  a start. "By ping" (every build) works the same way with a home device
  that answers ping and runs only from the mains; the ping runs in the
  background every 15 seconds. Plain HTTP, one short request at a time:
  no TLS memory. The channel key is kept like the passwords: in the
  settings file and the export, never in the web API.
- **Problems on the web page are easier to see.** A field that stops the
  save (SvitloBot key or device, Shelly address, power operator or group)
  is red, its tab opens and the page scrolls to it. Error messages are red
  and stay 6 seconds; also for the search, the firmware upload and the
  update from GitHub.

## Changes in 0.5.0

- **Second board: SDC2 (ESP32-C2 / ESP8684).** JUZIPi SD PRO clocks with
  the SDC2 board get their own three builds: `usp-mini-<version>-sdc2.bin`,
  `-sdc2-shelly.bin` and `-sdc2-nopower.bin`, with the same screens and web
  page. The first install goes through the CAW Clock installer, see
  `INSTALL_SDC2_EN.md`. A panel offers only files for its own board in
  "Check for updates".
- **SDC2 memory.** The TLS send buffer is 4 KB instead of 16 KB (the panel
  sends only short requests), and the memory check before a download uses
  the measured need of one download (about 52 KB). One hour on an SDC2:
  the lowest free memory went from 1.9 KB to 15.8 KB, no restarts.
- **Snowflake on the weather screen.** Snow (WMO codes 71-77, 85, 86) is
  drawn as a snowflake instead of a cloud with plus signs.
- **Three layouts of the power screen.** Power -> "Screen layout": two
  12-hour bands (as before, the default), a list of the next outages with a
  thin band of today, or a grid of 24 hours where each cell is coloured by
  its exact minutes.

## Changes in 0.4.5

0.4.3 and 0.4.4 were not released on their own: 0.4.5 brings all
their changes, listed below. Nothing else is new.

## Changes in 0.4.4

- **Alerts for one district.** Alerts tab -> "District (NEPTUN)": keep
  "whole region", or pick one of its districts (136 districts of NEPTUN).
  With a district the panel shows an alert only when it is announced in
  that district or for the whole region; alerts in the neighbouring
  districts no longer count. The screen names the district
  ("NEPTUN Бучанський р-н"). The kinds of targets stay for the whole
  region: the NEPTUN target list does not say the district. Kyiv city has
  no districts. Costs about 3 KB of flash and 240 bytes of memory.
  Changing the region through the settings file or the API without a
  district resets the district to "whole region".
- **A NEPTUN "yellow" alert is named as NEPTUN names it.** The screen says
  "ЖОВТА ТРИВОГА" ("ЖЁЛТАЯ ТРЕВОГА", "YELLOW ALERT") instead of
  "ПОПЕРЕДЖЕННЯ", which sounded milder than the NEPTUN map ("Тривога:
  жовтий рівень"). Its colour follows the targets, as below.
- **Regional alert colour follows the targets.** In a NEPTUN alert the
  screen is yellow when only drones are seen in the region, red with
  missiles (or guided bombs, MiG), purple with ballistic missiles. When no
  target is seen, the colour follows the NEPTUN level: yellow for its
  yellow level (also in the last minute, while the panel waits to be sure
  the alert is over), red for its red level. A missile that NEPTUN has not yet placed in any
  region counts as ours for its first minute (the screen stays red or
  purple); the target list is then read again after one minute. If the
  missile is still without a region, it no longer counts. If that reading
  is late or fails, the missile keeps counting until a list is read. A new
  missile without a region (told apart by its NEPTUN id) gets its own
  minute, even when another one got its region meanwhile. The same applies
  to a NEPTUN "yellow" alert: its targets are read too, so a missile in the
  region makes it red; its text stays "ЖОВТА ТРИВОГА".
- **The alert frame has the alert's colour.** With "alert as a frame" the
  frame was red for ballistic missiles; now it is purple, like the full
  alert screen (yellow for drones, red for the rest, as before).
- **NEPTUN fields the panel does not use are skipped** instead of making
  the whole alert list unreadable (for example a future "reasons" field).
- **"Inverted backlight" takes effect at once.** Before, the checkbox
  changed nothing until the brightness level changed or the panel
  restarted, so it looked as if it did not work.
- **Your own background colour.** Screens tab -> "Background": tick "Own
  background colour" and pick a colour. It is the background of every
  screen; texts, icons and cards keep their own colours. A bright colour is
  darkened (same hue) so the light text stays readable. Only an alert that
  colours the whole screen (not "as a frame") and the alert screen use the
  alert colour instead. Saved as `miniBackground` ("#rrggbb", "" for the
  usual dark background).
- **Sunrise and sunset on the weather screen.** Under the place name: a
  small sun on the horizon before each time, "↑07:49" and "↓15:55". The panel works them out itself from the place's
  coordinates (no download), also when the brightness does not follow the
  sun. Not shown before the clock is set or without a place. The small
  clock that was on the weather screen is gone: the sun line took its row.
- **Loader page: help when "Choose file" does nothing.** The window that
  a phone opens by itself on joining the loader's Wi‑Fi often cannot pick
  files. The page now says so right under the button, tells how to open
  the address in Chrome (Android) or Safari (iPhone) without leaving the
  loader's network, and has a Copy button for the address. The file type
  filter of the button is gone, so phones no longer hide .bin files.
- **Online update is stricter** (from an outside code review of 0.4.2):
  an older version is no longer offered for any build (before, another
  build of an older version was offered); going back is done on purpose
  with a file. Versions must be three plain numbers (0.4.4) in the panel
  and in the page; a file in latest.json needs the expected name and a
  size the panel can take. Only one upload runs at a time (all update
  buttons are off meanwhile), and reading GitHub, downloading and
  uploading have time limits instead of waiting forever.
- **The panel's own update check is more careful.** It waits while the
  alert state is unknown (not only during an alert), during the first 15
  minutes after a crash restart, and when the free stack is low, like the
  power schedule. When GitHub's answer does not fit the receive buffer, the
  next check uses a larger one. A found new version is no longer shown
  when no check has worked for 2 days.
- **A long address and a long version no longer run into the status
  dots** on the clock screen: then only the arrow is shown.
- **The release job checks more** (`tools/check_release_dir.py`): version
  format, no file outside SHA256SUMS, latest.json matching the files, and
  that the tag goes to the commit that was checked.

## Changes in 0.4.3

- **The Shelly build shows the target kinds too.** `-shelly` now reads the
  NEPTUN target list during regional alerts, like the other builds. The
  separate full build of 0.4.2 is gone: it was the same thing. Panels
  running the 0.4.2 full build are offered the `-shelly` file as their
  update (latest.json lists it under both names).
- **Our own loader for the first install** (`usp-mini-loader-0.4.3.bin`,
  about 355 KB). It goes through the factory update page, opens the open
  Wi-Fi network **USP-mini-Loader** with a QR code on the screen, and the
  upload page opens on the phone by itself (Ukrainian, Russian, English).
  The file is installed only when it is a whole ESP8266 firmware: size,
  inner checksum and SHA-256 are checked before installing, and the stored
  copy is read back once more. A bad file changes nothing. The smalltv-mod
  loader stays in the release as a spare. See `src/loader/README.md`.

## Changes in 0.4.2

- **Choice of build in the online update.** System -> Firmware update ->
  "Check for updates" now shows a "Build" list with every build on GitHub.
  The panel's own build is picked first; another build can be installed
  the same way (no loader needed, settings are kept).
- **The panel looks for updates itself.** About every 12 hours (first 10
  minutes after start, never during an alert) it reads
  `firmware/latest.json` from GitHub. When it lists a newer version of the
  panel's own build (the same set of features), the clock screen shows
  "↑0.4.x" after the IP address and the web page shows the new version.
  The update is installed only with the button in the web page.
- **Full build** `pio run -e usp_mini_release_full` (variant
  `esp8266-full`): Shelly voltage screen and the kinds of targets in the
  region together. It needs the most memory.

## Changes in 0.4.1

- **Larger clock when there is no second clock.** With the second clock
  switched off, the clock screen uses the free space: the city name is
  almost twice as large (24 px, or smaller when a long name does not fit),
  the hours and minutes are 20 % larger, the seconds stand under them, and
  everything is centred on the screen. With a second clock the screen stays
  as it was. The firmware is about 40 KB larger (two more fonts).
- **Update from GitHub in the web page.** System -> Firmware update ->
  "Check for updates" reads the list of the latest release from GitHub
  (`firmware/latest.json`), offers the file for this panel's build, checks
  its size and SHA-256 sum in the browser and uploads it like a manual
  update. The browser downloads the file, not the panel, so the panel needs
  no extra memory and no new internet address. With a page password the
  browser asks for it as for a manual update.

## Changes in 0.4.0

- **Voltage screen (Shelly).** Enter the IP address of a Shelly meter in
  your home network (Power settings -> Voltage), its model and, for a Pro
  3EM, the phase. A new "Напруга" screen shows the voltage large, in green
  (207-253 V), yellow (a little outside) or red (far outside or none),
  with all three phases below for a Pro 3EM. The panel asks the Shelly
  about every 20 seconds over plain HTTP in the home network (no internet, no
  encryption, a few hundred bytes); when the Shelly does not answer it
  asks less often (every minute, then every 5 minutes). Without an
  address nothing changes: no screen, no dot, no requests. The Shelly must
  have no password.
- **Build without Shelly.** `pio run -e usp_mini_release_noshelly` builds
  the same firmware without the voltage screen: no Shelly requests, no
  voltage screen or status fields, and the web page hides the Shelly
  settings. It keeps a little more memory free. The status shows the
  variant `esp8266-noshelly`. Shelly settings stay in the config file, so
  exports and imports work between the two builds.
  This build also shows what is flying in the region during a regional
  alert (NEPTUN): about every 90 seconds it reads the NEPTUN target list
  and writes, for example, "БПЛА" or "РАКЕТИ І БПЛА" instead of "ТРИВОГА".
  The list is read only when the request surely ends before the next alert
  check and enough memory is free; otherwise, or with no target in the
  region, the panel just says "ТРИВОГА". These are tracked targets, not an
  official cause of the alert.
- **Build with alerts but without the power schedule.**
  `pio run -e usp_mini_release_nopower` builds the firmware without Shelly
  and without the power outage schedule: no schedule requests, no Power
  screen, and the web page hides the Power settings. The status shows the
  variant `esp8266-nopower`. Saved power settings stay in the config file.
- **Release set.** `tools/build_release_set.py` builds all release images
  (main, Shelly, without power schedule), checks them and writes
  `SHA256SUMS`; with `--loader` it also adds the checked loader file.
- **Alert frame (optional).** Alerts -> "Alert colour as a frame": during
  an alert the screens keep their normal dark background and only a 4 px
  frame of the alert colour (red, or yellow for drones) runs round the
  edges. Off by default: the whole background is coloured, as before. The
  priority alert screen is always fully coloured.
- **All alert causes are shown.** When a Kyiv alert has both missiles (or
  ballistic missiles) and drones, the bottom line and the alert screen say
  both, for example "РАКЕТИ І БПЛА". The colour follows the most dangerous
  cause. Kyiv Digital keeps every cause of an alert until the all-clear, so
  the panel no longer seems to "stick" on missiles when drones come later.
- **Regional alerts say "ТРИВОГА".** For a region (NEPTUN feed) the panel
  now writes "ТРИВОГА" instead of "Є ПОВІДОМЛЕННЯ". This feed has no
  cause, so no cause is shown.
- **Power plan readable during an alert.** On a red, yellow or purple
  alert background the plan bands sit on a dark card, so their colours stay
  easy to see. Without an alert the page looks as before.
- **Power plan loads during an alert when missing.** Before, no schedule
  was requested during an alert at all, so after a restart in the middle
  of an alert the Power screen said "no data" until the all-clear. Now,
  during an alert, the panel loads the schedule only when it has no
  current one (none yet, or older than 45 minutes), and only when the
  request ends before the next alert check. With a current schedule
  nothing changes.
- **Settings page in your language.** The language picked under System ->
  Language (moved there from Clock) now also switches the settings page: Ukrainian,
  Russian or English, right away and without saving. The translation runs
  in the browser only, so the panel's memory and speed do not change; the
  firmware file grows by about 14 KB. A text without a translation stays
  in English.
- **Settings tabs rearranged.** Status, Wi-Fi, Place, Screens,
  Brightness, Alerts, Power, System. Place holds the city search and the
  time zone; Screens holds the screen rotation, clock formats, second clock
  and forecast; Brightness holds brightness, night mode and the sun
  schedule; the panel orientation, backlight and colours moved to System.
  Saved settings do not change. On a phone the tabs wrap onto two rows
  instead of scrolling sideways.
- **New screen design.** Large clock digits and text use a smooth font.
  The clock screen shows the panel address small in the top left, the
  main city name above the clock, the week day with the date, and the
  second clock as a small city name with its time in blue. Four status
  dots in the top right corner of the clock, weather and power screens
  show Wi-Fi, alerts, weather and power data: green fine, yellow old or
  not known yet, red not working or an alert, gray off. The power page
  has the title "Електрика · group", a larger countdown, and tomorrow's
  plan as a thin band at the bottom once it is published (until then
  the "plan, not live" note). When a Kyiv alert has ended since the
  panel started, the bottom line says how long ago ("КИЇВ - ОСТАННЯ
  2 ГОД ТОМУ").
- **Rescue mode.** If the panel restarts itself 3 times in a row, each time
  within 30 seconds of starting (a crash or a watchdog during start-up), it
  starts in rescue mode: factory settings in memory only (your saved
  settings are not touched), the `USP-mini-Setup` hotspot with the password
  shown on the screen (a new random one each time), and the web page for a
  firmware update. Power cuts and restarts you ask for in the web page do
  not count, so flickering mains or saving settings cannot cause it. After 10 minutes with nobody joined to the hotspot the panel
  restarts normally with your settings.
- **Faster web page.** The settings page is kept by the browser and only
  checked for changes (ETag), so opening it again is quicker and lighter
  on the panel.
- **New network name.** The panel now answers at `http://usp-mini.local/`
  (was `smalltv-XXXX.local`). A panel that still has the old default name
  switches to the new one; a name you chose yourself is kept. With two
  panels on one network, give the second one its own name in Wi-Fi settings.
- **Pick a city, not a time zone.** In the web page, a place picked in
  the weather search now also sets the panel's time zone and, for a place
  in Ukraine, the alert region and (when only one fits) the power
  operator. The power group still has to be entered, because it depends on
  the street address. Untick the box under the search to set only the
  weather. Any city in the world works: the browser works out the time
  zone rule, including summer time, from the dates of the coming year.
  Zones whose summer time does not follow a fixed weekday rule (Israel,
  Morocco) are correct for one year; pick the city again after that.
- **All-clear for regions other than Kyiv.** When your region has been
  missing from the NEPTUN alert feed for about a minute (at least 3
  good downloads and at least 60 seconds), the panel shows "no alert".
  A failed or broken download never counts toward this. So night
  dimming and the power schedule now also work outside Kyiv. An alert
  that stays in the feed now stays shown as current instead of turning
  "stale" after 30 seconds.
- **Alerts can be switched off** (Alerts -> "Alerts on"): no alert line,
  colour, alert screen or alert downloads. Picking a place outside Ukraine
  switches alerts and the power screen off; picking a place in Ukraine again
  switches back on only what was switched off that way.
- **Power operator without a group** is saved as "power off" and the rest
  of the settings are saved; such an operator is not kept after a reload.
- **Second clock.** The clock screen can show the time of a second city
  under the date, for example "ПЕКІН 19:32 +1". Find the city by name (or
  pick a time zone from the list) and set its name in Settings -> Clock. "+1" or "-1" means that city already has
  the next day (or still has the previous one). Summer time is handled
  by the time zone rule. Off by default.
- **Install straight from the factory firmware.** On a first install the
  panel now prepares its own storage. If the storage area is blank or
  holds data left by the factory firmware (no LittleFS volume header at
  the start, or a volume that is provably empty), it is formatted, the
  factory defaults are saved and the open setup hotspot with its QR code
  is shown. This allows the path factory firmware -> loader -> USP Mini
  without installing smalltv-mod first. A storage area that was already
  used by USP Mini is never formatted automatically: if its settings are
  damaged or missing, the panel still shows "CONFIG OFF" as before.
  Any read error means "do not format". Every normal start and every
  settings save also writes the small marker file `/usp-mini`.
- **Faster HTTPS.** The panel now also trusts the intermediate certificates
  the servers send today (Let's Encrypt YE1, YE2; Google WE1), so a
  certificate is checked only up to the first one the panel already knows.
  This skips most of the slow P-384 signature checks on the schedule and
  weather servers. The old roots stay as a fallback. ISRG Root YE is not
  kept, to save about 0.8 KB of memory during each connection. Watch
  `miniPowerHandshakeMs`, `miniWeatherHandshakeMs` and `miniAlertHandshakeMs`
  in `/api/status`.
- **Wi-Fi stays awake** (no modem sleep), so server replies are not held
  until the next beacon of the access point.
- **Saved TLS sessions are kept** until a request fails, instead of being
  dropped every 15 minutes.
- **Choose the screens.** "Screens -> Screen rotation" has check boxes for
  the clock, weather and power screens. The power screen is skipped when no
  operator and group are set. Data is downloaded only for shown screens.
- **Cleaner clock screen.** The "WiFi dBm | RAM KB" line is gone; the IP
  stays, the clock and the date moved up.
- **Name and version.** The boot screen says "USP Mini"; the servers see
  the real firmware version in the User-Agent.
- **Smaller source.** Diagnostic (QA) code, experiments and leftovers of the
  smalltv-mod features (ticker, radar, rain, Home Assistant, WireGuard,
  GitHub update) are removed: about 14,000 lines. One build environment is
  left in platformio.ini. `/api/status` no longer has `updateMsg`,
  `githubUpdate`, `wg`, `miniPowerSelfTest*`, `miniPowerTransport` and
  `miniPageCount`.

## Changes in 0.3.2

- **Honest "no outages".** The green "no outages" line is shown only when
  tomorrow's plan is published and has no outages. When today's outages are
  over and tomorrow's plan is not out yet, the card says "no more today".
  "No data" is now gray.
- **Default brightness 50 %.** A new or reset panel starts at half
  brightness. A brightness already saved in the panel settings is kept.

## Changes in 0.3.1 (after testing 0.3.0 on the panel)

- **Schedule in two bands.** Today's plan is drawn as two 12-hour bands
  (00-12 and 12-24) with hour labels every 3 hours, so each hour is twice
  as wide. Planned "on" hours from the operator are green, planned off
  is orange, "maybe" is gray, unknown time stays dark gray.
- **Larger text.** Title, group, hour labels, the card title and the
  "plan, not live" note now use double-size text.
- **Clearer card.** The top line says what the countdown counts to:
  "off in", "off ends in", "maybe in", "no outages", "no data" or
  "stale data", in a matching color. The Kyiv clock moved into the card.
  The operator line and the small status chip are gone.

## Changes in 0.3.0

- **New power page design.** The page now shows a large Kyiv clock
  (HH:MM), a countdown to the next planned outage or to the end of the
  current one, a progress bar for the current interval, a colored status
  chip (planned off / maybe / no plan), the operator with the data age in
  minutes, and the note "plan, not live". Only today's line is drawn.
  The countdown can count past midnight when tomorrow's plan is known.
- **Less redrawing.** The page is no longer cleared every minute; only
  the clock, countdown and current-time marker are updated.
- Memory: no new buffers. The page code is about 4 KB larger in flash.


## Changes in 0.2.4

- The power page shows only today's schedule; the "tomorrow" line is gone.


## Changes in 0.2.3 (after testing 0.2.2 on the panel)

- **Schedule is accepted.** The server publishes a new snapshot about every
  30 s, so the group answer often came from a newer snapshot than the
  summary and was thrown away. Now the same snapshot or one of the next two
  (at most 90 s newer) is accepted. All freshness checks stay.
- **Clear error text.** `miniPowerError` now says `invalid group data`,
  `snapshot mismatch` or `stale group data` instead of `unqualified response`.


## Changes in 0.2.2 (after the first test of 0.2.0 on the panel)

- **Clock stays trusted.** 0.2.0 synced the time only once an hour, but the
  schedule is loaded only when the last sync is under 5 minutes old, so the
  panel stopped trying after 5 minutes. The time is now synced every 2 minutes.
- **More time for the schedule server.** The TLS connection may take up to
  8 s (it was 4 s), the answer up to 2 s. Such a request can delay the next
  alert check by at most 3 s, twice per schedule refresh.
- **Calmer retries.** After a failed schedule request the panel waits
  5 minutes (10 minutes if the server asks to slow down) instead of 1 minute.
- **No restart loop.** After a watchdog or crash restart the panel waits
  15 minutes before the first schedule request.
- **Alerts first.** No schedule requests while an air raid alert is active.
- **Visible timing.** `/api/status` now shows `miniPowerHttp`, `miniPowerTls`,
  `miniPowerHandshakeMs` and `miniPowerElapsedMs` for the last request.

## Changes in 0.2.0

Firmware for the GeekMagic SmallTV Ultra (ESP-12F / ESP8266, 4 MiB flash,
240 x 240 ST7789 screen). Built from the dev-057 source with every
diagnostic (QA) feature switched off.

- **Power schedule page works on its own.** When the page is turned on and an
  operator and group are chosen, the panel downloads the schedule every
  15 minutes (summary first, then your group). After an error it waits
  1 or 2 minutes and tries again. Air raid alerts and weather are always
  checked first; the schedule is only loaded in the quiet time between them.
- **Large schedule summary is supported.** The summary from the provider is
  about 2.3 KB, more than the old 2 KB buffer. It is now checked while it
  arrives and is never kept in memory as a whole.
- **Normal Web OTA is back.** The dev-057 code refused every firmware upload
  (the signed update path was never finished). 0.2.0 uses the same upload
  as dev-025: one file through "System -> Firmware update", protected by the
  web password when one is set.
- **No diagnostic code.** Challenge/arm/bench routes, test keys and
  measurement counters are not part of this build.

## Build

```bash
python3 -m venv .venv
. .venv/bin/activate
pip install platformio==6.1.19
pio run -e usp_mini_release
python tools/verify_usp_mini_image.py .pio/build/usp_mini_release/firmware.bin
```

The image is `.pio/build/usp_mini_release/firmware.bin`.

## Install (Web OTA)

1. Make a settings backup: System -> Settings backup -> Export settings.
   Keep the file private, it contains Wi-Fi passwords.
2. Keep a known-good firmware image (for example dev-025) at hand to
   return to the previous version the same way.
3. Upload with the browser (System -> Firmware update) or with the script:

   ```bash
   pip install requests loguru
   python tools/ota_upload.py --host <panel IP> \
       --image .pio/build/usp_mini_release/firmware.bin
   ```

   Run `python tools/ota_upload.py --help` for all options. Use
   `--check-only` to run the checks without uploading.

## Known limits

- There is no recovery without opening the case (UART). If the new image does
  not start, the panel can only be fixed with a USB-UART adapter.
- Free memory is tight. Watch `heap`, `lowHeap` and `miniPowerError` in
  `/api/status` during the first day.
- The schedule is an operator plan, not a measurement of real power.
- Do not use the panel as your only source of air raid alerts.
