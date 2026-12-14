## 📦 Файли · Files

**GeekMagic SmallTV, SmallTV-Ultra, SDPro (ESP8266)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.6.0.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.6.0-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.6.0-nopower.bin` | ✅ | ✅ | — | — |
| `usp-mini-loader-0.6.0.bin` | завантажувач / загрузчик / loader | | | |
| `smalltv-mod-loader-v3.17.0.bin` | запасний / запасной / spare | | | |

**ESP32: SDC2 (`sdc2`), SmallTV ESP32-C2 (`c2`), NM-TV-154 (`nmtv`), SmallTV Pro (`pro`)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.6.0-<плата/board>.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.6.0-<плата/board>-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.6.0-<плата/board>-nopower.bin` | ✅ | ✅ | — | — |
| `usp-mini-0.6.0-<c2/nmtv/pro>-factory.bin` | перше встановлення кабелем / первая установка по кабелю / first install over a cable | | | |

🚨 тривоги / тревоги / alerts · 🎯 тип загрози в областях / тип угрозы в областях / threat type in regions · ⚡ графік відключень / график отключений / power schedule · 🔌 Shelly

| Пристрій / Устройство / Device | Статус / Status | Встановлення / Установка / Install |
|---|---|---|
| SmallTV-Ultra (ESP8266) | ✅ перевірено / проверено / tested | [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_EN.md) |
| SmallTV, SDPro (ESP8266) | 🟡 не перевірено, на власний ризик / не проверено, на свой страх и риск / not tested, at your own risk | [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_EN.md) |
| JUZIPi SD PRO, SDC2 (ESP32-C2) | ✅ перевірено / проверено / tested | [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_EN.md) |
| SmallTV ESP32-C2, NM-TV-154, SmallTV Pro | 🟡 не перевірено, на власний ризик / не проверено, на свой страх и риск / not tested, at your own risk | [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_ESP32_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_ESP32_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_ESP32_EN.md) |

Перевірте суми / Проверьте суммы / Check the sums: `SHA256SUMS`.

⚠️ Кожен файл лише для своєї плати. Файл `factory` лише для запису кабелем, не для оновлення через Wi‑Fi. / Каждый файл только для своей платы. Файл `factory` только для записи по кабелю, не для обновления по Wi‑Fi. / Each file is for its own board only. A `factory` file is for a cable only, not for an update over Wi‑Fi.

---

### 🇺🇦 Що нового в 0.6.0

- 📟 **Більше пристроїв:** збірки для SmallTV ESP32-C2, NM-TV-154 і SmallTV Pro. Ми не мали цих пристроїв для перевірки: встановлюйте на власний ризик і спершу зробіть резервну копію.
- 🛡 **Файл оновлення перевіряється на відповідність платі:** панель не прийме файл для іншої плати.
- 🪙 **Екран криптовалют** (вимкнено за замовчуванням; вкладка «Курси»): до трьох монет із 24, ціни в доларах з Kraken.
- 💱 **Вкладка «Курси»:** банківські курси і криптовалюти окремо, з власною кнопкою збереження.
- ⚡ **План і факт на екрані світла:** під графіком видно, що було насправді, за напругою Shelly або за відповіддю пристрою в мережі (перевірка Світлобота). Є окремий екран стану Світлобота.
- 🔀 **Власний порядок екранів** (вкладка «Екрани»).
- 🏷 **Власне мережеве ім’я кожної панелі:** `usp-mini-` і 12 символів адреси Wi‑Fi.
- 🧠 **ESP8266:** менше пам’яті під час захищених запитів; очікування сервера, що не відповідає, 10 с замість 20 с.

### 🇷🇺 Что нового в 0.6.0

- 📟 **Больше устройств:** сборки для SmallTV ESP32-C2, NM-TV-154 и SmallTV Pro. У нас не было этих устройств для проверки: устанавливайте на свой страх и риск и сначала сделайте резервную копию.
- 🛡 **Файл обновления проверяется на соответствие плате:** панель не примет файл для другой платы.
- 🪙 **Экран криптовалют** (выключен по умолчанию; вкладка «Курсы»): до трёх монет из 24, цены в долларах с Kraken.
- 💱 **Вкладка «Курсы»:** банковские курсы и криптовалюты отдельно, со своей кнопкой сохранения.
- ⚡ **План и факт на экране света:** под графиком видно, что было на самом деле, по напряжению Shelly или по ответу устройства в сети (проверка Світлобота). Есть отдельный экран состояния Світлобота.
- 🔀 **Свой порядок экранов** (вкладка «Экраны»).
- 🏷 **Своё сетевое имя у каждой панели:** `usp-mini-` и 12 символов адреса Wi‑Fi.
- 🧠 **ESP8266:** меньше памяти во время защищённых запросов; ожидание сервера, который не отвечает, 10 с вместо 20 с.

### 🇬🇧 What's new in 0.6.0

- 📟 **More devices:** builds for SmallTV ESP32-C2, NM-TV-154 and SmallTV Pro. We had none of these devices to test: install at your own risk and take a backup first.
- 🛡 **An update file is checked for its board:** the panel refuses a file for another board.
- 🪙 **Crypto rates screen** (off by default; Rates tab): up to three coins out of 24, prices in US dollars from Kraken.
- 💱 **Rates tab:** bank rates and crypto rates apart, with a Save button of its own.
- ⚡ **Plan and fact on the Power screen:** under the schedule you see what really happened, by the Shelly voltage or by the answers of a device in your network (the SvitloBot check). There is also a SvitloBot status screen.
- 🔀 **Own screen order** (Screens tab).
- 🏷 **Own network name for every panel:** `usp-mini-` and the 12 characters of the Wi‑Fi address.
- 🧠 **ESP8266:** less memory during secure requests; a silent server is waited for 10 s instead of 20 s.

Full list / Повний список / Полный список: [RELEASE_NOTES.md](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/RELEASE_NOTES.md).
