## 📦 Файли · Files

**GeekMagic SmallTV (ESP8266)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.1.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.1-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.1-nopower.bin` | ✅ | ✅ | — | — |
| `usp-mini-loader-0.5.1.bin` | завантажувач / загрузчик / loader | | | |
| `smalltv-mod-loader-v3.17.0.bin` | запасний / запасной / spare | | | |

**JUZIPi SD PRO, плата / плата / board SDC2 (ESP32-C2)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.1-sdc2.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.1-sdc2-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.1-sdc2-nopower.bin` | ✅ | ✅ | — | — |

🚨 тривоги / тревоги / alerts · 🎯 тип загрози в областях / тип угрозы в областях / threat type in regions · ⚡ графік відключень / график отключений / power schedule · 🔌 Shelly

Перше встановлення / Первая установка / First install:
SmallTV: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_EN.md).
SDC2: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_EN.md).
Перевірте суми / Проверьте суммы / Check the sums: `SHA256SUMS`.

⚠️ Файли `-sdc2` лише для SDC2, інші лише для ESP8266. / Файлы `-sdc2` только для SDC2, остальные только для ESP8266. / `-sdc2` files are for SDC2 only, the others for ESP8266 only.

---

### 🇺🇦 Що нового в 0.5.1

- 📡 **Звіти SvitloBot**: нова вкладка «SvitloBot», панель повідомляє канал svitlobot.in.ua, коли світло зникає і з'являється. Три способи: сама панель, через Shelly (збірки з Shelly) або через ping домашнього пристрою.
- 🔲 **Великі клітинки годин** у вигляді «Сітка» (Електрика → «Великі клітинки годин», вимкнено за замовчуванням).
- ⚡ **«ПЛАН НЕПОВНИЙ»** замість «БЕЗ ВІДКЛЮЧЕНЬ», коли в плані оператора є пропуски. Відключення через північ — один рядок у списку.
- 🌡️ **Погода: «+5°C»** зі справжнім знаком градуса; текст у нижньому рядку тривог по центру.
- 🛡️ **Надійніше**: суворіше читання списків NEPTUN, відбій тривоги лише за близькими запитами, точна перевірка latest.json, на SDC2 прошивка підтверджується через 2 хвилини після запуску.
- 🔴 **Помилки на сторінці червоні** і їх легше помітити.

### 🇷🇺 Что нового в 0.5.1

- 📡 **Отчёты SvitloBot**: новая вкладка «SvitloBot», панель сообщает каналу svitlobot.in.ua, когда свет пропадает и появляется. Три способа: сама панель, через Shelly (сборки с Shelly) или через ping домашнего устройства.
- 🔲 **Крупные ячейки часов** в виде «Сетка» (Электрика → «Крупные ячейки часов», по умолчанию выключено).
- ⚡ **«ПЛАН НЕПОЛНЫЙ»** вместо «БЕЗ ОТКЛЮЧЕНИЙ», когда в плане оператора есть пропуски. Отключение через полночь — одна строка в списке.
- 🌡️ **Погода: «+5°C»** с настоящим знаком градуса; текст в нижней строке тревог по центру.
- 🛡️ **Надёжнее**: более строгое чтение списков NEPTUN, отбой тревоги только по близким запросам, точная проверка latest.json, на SDC2 прошивка подтверждается через 2 минуты после запуска.
- 🔴 **Ошибки на странице красные** и их легче заметить.

### 🇬🇧 What's new in 0.5.1

- 📡 **SvitloBot power reports**: a new "SvitloBot" tab, the panel tells a svitlobot.in.ua channel when the power goes off and on. Three ways: the panel itself, by Shelly (Shelly builds) or by pinging a home device.
- 🔲 **Large hour cells** in the Grid layout (Power → "Large hour cells", off by default).
- ⚡ **"PLAN INCOMPLETE"** instead of "no outages" when the operator's plan has gaps. An outage across midnight is one row in the List layout.
- 🌡️ **Weather: "+5°C"** with a real degree sign; the alert footer text is centred.
- 🛡️ **More robust**: stricter reading of the NEPTUN lists, all-clear only from fetches close together, exact check of latest.json, on SDC2 the firmware is confirmed 2 minutes after start-up.
- 🔴 **Problems on the web page are red** and easier to see.

Full list / Повний список / Полный список: [RELEASE_NOTES.md](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/RELEASE_NOTES.md).
