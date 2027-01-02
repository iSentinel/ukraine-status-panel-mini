# Diagnostic firmware

[Українською](#українською) · [На русском](#на-русском)

A special firmware for the SmallTV Ultra that helps to find why a panel
works badly. It does everything the full Ultra firmware does, and every
15 minutes it also sends a report about its own work to the author of the
project.

**Whoever installs it agrees to these reports.** There is no separate
switch: to stop them, install the regular firmware. The regular firmware
sends no reports.

## Install it and go back

The panel never offers this firmware, and it is in no list of updates. It is
installed only by hand: settings page, tab **System**, "Or upload a file".
The settings stay.

The panel then shows "DIAGNOSTIC, sends reports" at every start, and its
settings page has a line that leads to the page `http://PANEL/diag`.

To go back open the settings page, tab **System**, press "Check for updates"
and then "Install". The way back to the diagnostic firmware is again only
with a file. It does not look for updates itself.

## What is sent

The page `/diag` shows the last report in full, as it was or will be sent.

| Part of a report | What is in it |
| --- | --- |
| `id`, `boot`, `n` | a random number of the panel, the number of its start, the number of the report since the start |
| `sec`, `up` | how many seconds the counters of the report cover; seconds since the start |
| `model`, `fw`, `build` | model, version and source commit of the firmware |
| `start`, `starts`, `crashes`, `crash` | why the panel started, how many starts since the last report, how many after a crash; for a crash the addresses in the program |
| `mem` | free memory in bytes: now, the lowest since the start, the largest free piece, the stack |
| `wifi` | signal, channel, losses of the network and the longest of them in seconds since the start, the reason code of the last one, repairs of the Wi-Fi library ([SELF_RECOVERY.md](SELF_RECOVERY.md)) and the newest lines of the [Wi-Fi journal](WIFI_LOG.md) |
| `alerts` | alert checks: all, good, not sent for lack of memory; the longest delay since the start in milliseconds |
| `fails`, `steps` | failed downloads by source and by step, with the names of `miniFails` and `miniFailSteps` ([LOCAL_API.md](LOCAL_API.md)) |
| `unsent` | requests that the panel did not send, for example for lack of memory; left out when there are none |
| `on` | names of the features in use |
| `offline` | hours in which the server got nothing, at most 48: how many hours ago, lowest free memory, losses of the network, 1 when the panel started in it |

**Never sent:** passwords, keys, names of networks, addresses in your
network, your city, alert region and outage group, texts of your events.
The firmware has no place in a report for them, and the server refuses a
report with any other field. Like any site, the server sees your public IP
address; it does not store it.

Reports are kept for 30 days, totals of each day for a year. Only the author
of the project can read them.

## Delete the data

Press "Delete my data" on the page `/diag`. The server deletes everything
that this panel sent, and the next reports get a new number. Their counts
begin at the deletion. When you want no more reports, delete the data first
and install the regular firmware after that. A factory reset gives the panel
a new number too, but does not delete the old reports.

## How it sends

- The first report is sent 3 minutes after a start at the earliest, the
  next ones every 15 minutes. A report has at most 1536 bytes.
- Alerts come first. A report is sent only when there is time for it before
  the next alert check, enough memory, and no other download to do.
- A report does not change once it is made. It waits in the memory of the
  panel, also over a restart, until the server has it. A report that waits
  for 20 days is dropped and never sent: the server knows a repeat for 30
  days, after that it would count the report twice.
- When the flash of the panel does not take a change, nothing is made or
  sent until it does. The panel tries again every minute.
- The wish to delete the data is kept over a restart. After one the panel
  asks the server an hour later. Until the server has deleted the data, no
  report is made or sent.
- When the server does not answer, the panel tries again in 15 minutes,
  30 minutes, 1 hour and then every hour. It never restarts and never joins
  the network again because of that.
- When there is not enough memory to send a report, the next try comes in 5
  minutes. Like other downloads, a report closes the connection to AIDA64
  for a moment when it needs the memory.
- When the panel stops while a report is on its way for the first time, the
  next try comes an hour after the start, so that sending can never keep the
  panel in a circle of restarts.
- The connection is encrypted, and the certificate of the server is checked.

## Українською

Це особлива прошивка для SmallTV Ultra, яка допомагає знайти, чому панель
працює погано. Вона вміє все те саме, що й повна звичайна, і кожні 15 хвилин
надсилає автору проєкту звіт про свою роботу.

**Хто її встановлює, той погоджується на ці звіти.** Окремого вимикача
немає: щоб припинити, встановіть звичайну прошивку. Звичайна прошивка звітів
не надсилає.

- **Встановити:** сторінка налаштувань, вкладка «Система», вибрати файл.
  Іншого способу немає, панель її ніколи не пропонує.
- **Повернутися на звичайну:** там само «Перевірити оновлення» і
  «Встановити». Налаштування зберігаються.
- **Що надсилається:** сторінка `http://ПАНЕЛЬ/diag` показує останній звіт
  повністю. Паролі, ключі, назви мереж, адреси у вашій мережі, місто, регіон
  тривог, черга відключень і тексти подій не надсилаються ніколи.
- **Видалити надіслане:** кнопка «Видалити мої дані» на тій самій сторінці.
  Звіти зберігаються 30 днів, підсумки за день рік.

## На русском

Это особая прошивка для SmallTV Ultra, которая помогает найти, почему панель
работает плохо. Она умеет всё то же, что и полная обычная, и каждые 15 минут
отправляет автору проекта отчёт о своей работе.

**Кто её ставит, тот соглашается на эти отчёты.** Отдельного выключателя
нет: чтобы прекратить, установите обычную прошивку. Обычная прошивка отчётов
не отправляет.

- **Установить:** страница настроек, вкладка «Система», выбрать файл.
  Другого способа нет, панель её никогда не предлагает.
- **Вернуться на обычную:** там же «Проверить обновления» и «Установить».
  Настройки сохраняются.
- **Что отправляется:** страница `http://ПАНЕЛЬ/diag` показывает последний
  отчёт полностью. Пароли, ключи, названия сетей, адреса в вашей сети, город,
  регион тревог, очередь отключений и тексты событий не отправляются никогда.
- **Удалить отправленное:** кнопка «Удалить мои данные» на той же странице.
  Отчёты хранятся 30 дней, итоги за день год.

## For developers

Build: `pio run -e usp_mini_ultra_diag`. The flag is
`USP_MINI_DIAG_REPORTS=1`; `tests/test_diag_firmware.py` and the CI check
that no other build has the code or the address of the server.

| File | What it does |
| --- | --- |
| `src/MiniDiagReport.h` | text of a report, times, meaning of the answers; plain C++ |
| `src/MiniDiag.cpp` | collects the numbers, keeps the files `/diag-*` |
| `MiniClient::serviceDiag()` | the request itself |
| `src/web/diag.html` | the page `/diag` (`tools/gzip_webui.py` after a change) |

The server is in the folder `collector/` of the repository
[ukraine-status-panel-hub](https://github.com/iSentinel/ukraine-status-panel-hub).
A new field has to be allowed there first. To try reports on it, write them
with the host test: `/tmp/test_diag_report FOLDER`.

A version of this firmware must not be higher than the newest release:
otherwise the page does not offer the release, and the way back needs a file.
