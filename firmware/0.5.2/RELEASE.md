## 📦 Файли · Files

**GeekMagic SmallTV (ESP8266)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.2.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.2-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.2-nopower.bin` | ✅ | ✅ | — | — |
| `usp-mini-loader-0.5.2.bin` | завантажувач / загрузчик / loader | | | |
| `smalltv-mod-loader-v3.17.0.bin` | запасний / запасной / spare | | | |

**JUZIPi SD PRO, плата / плата / board SDC2 (ESP32-C2)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.2-sdc2.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.2-sdc2-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.2-sdc2-nopower.bin` | ✅ | ✅ | — | — |

🚨 тривоги / тревоги / alerts · 🎯 тип загрози в областях / тип угрозы в областях / threat type in regions · ⚡ графік відключень / график отключений / power schedule · 🔌 Shelly

Перше встановлення / Первая установка / First install:
SmallTV: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_EN.md).
SDC2: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_EN.md).
Перевірте суми / Проверьте суммы / Check the sums: `SHA256SUMS`.

⚠️ Файли `-sdc2` лише для SDC2, інші лише для ESP8266. / Файлы `-sdc2` только для SDC2, остальные только для ESP8266. / `-sdc2` files are for SDC2 only, the others for ESP8266 only.

---

### 🇺🇦 Що нового в 0.5.2

- 📡 **SvitloBot надійніше**: коли перевірки Shelly чи ping зупиняються на 3 хвилини, панель більше не каже «світло є» за старими даними, а чекає й нічого не надсилає. Відповідь ping зараховується лише для свого пристрою.
- 🕒 **SvitloBot і Shelly працюють без точного часу** (коли NTP заблоковано); тривоги, погода й графік, як і раніше, чекають годинник.
- 🚦 **Ліміт SvitloBot** (2 запити за 45 секунд) дотримується і при швидкому вимкненні-увімкненні світла; після «забагато запитів» (HTTP 429) панель чекає хвилину.
- ⏳ **Відлік показує пропуски в плані**: «ВІДОМЕ ВІДКЛ. ЧЕРЕЗ» сірим, якщо до наступного відключення в плані є невідомий час, і «ДО КІНЦЯ ПЛАНУ», якщо план закінчується під час відключення.
- 🔲 **Великі клітинки годин**: два нові прапорці в розділі «Електрика» — смуга прогресу і примітка «план, не наживо» (обидва вимкнені, екран як у 0.5.1).
- 🌡️ **Екран погоди легше читати**: назва погоди вище, більше місця між рядками, у прогнозі більші цифри денної й нічної температури, дата й температури по центру картки.

### 🇷🇺 Что нового в 0.5.2

- 📡 **SvitloBot надёжнее**: когда проверки Shelly или ping останавливаются на 3 минуты, панель больше не говорит «свет есть» по старым данным, а ждёт и ничего не отправляет. Ответ ping засчитывается только для своего устройства.
- 🕒 **SvitloBot и Shelly работают без точного времени** (когда NTP заблокирован); тревоги, погода и график, как и раньше, ждут часы.
- 🚦 **Лимит SvitloBot** (2 запроса за 45 секунд) соблюдается и при быстром отключении-включении света; после «слишком много запросов» (HTTP 429) панель ждёт минуту.
- ⏳ **Отсчёт показывает пропуски в плане**: «ВІДОМЕ ВІДКЛ. ЧЕРЕЗ» серым, если до следующего отключения в плане есть неизвестное время, и «ДО КІНЦЯ ПЛАНУ», если план заканчивается во время отключения.
- 🔲 **Крупные ячейки часов**: два новых флажка в разделе «Электрика» — полоса прогресса и примечание «план, не вживую» (оба выключены, экран как в 0.5.1).
- 🌡️ **Экран погоды легче читать**: название погоды выше, больше места между строками, в прогнозе крупнее цифры дневной и ночной температуры, дата и температуры по центру карточки.

### 🇬🇧 What's new in 0.5.2

- 📡 **More reliable SvitloBot**: when the Shelly or ping checks stop for 3 minutes, the panel no longer says "power on" from old data; it waits and sends nothing. A ping answer counts only for its own device.
- 🕒 **SvitloBot and Shelly work without the right time** (NTP blocked); alerts, weather and the schedule still wait for the clock.
- 🚦 **SvitloBot limit** (2 requests in 45 seconds) is kept also when the power goes off and on quickly; after "too many requests" (HTTP 429) the panel waits a minute.
- ⏳ **The countdown shows gaps in the plan**: "KNOWN OFF IN" in gray when part of the time before the next outage is unknown, and "PLAN ENDS IN" when the plan ends during an outage.
- 🔲 **Large hour cells**: two new boxes under Power — progress bar and the note "plan, not live" (both off, the screen stays as in 0.5.1).
- 🌡️ **Weather screen easier to read**: the weather name sits higher, more space between lines, larger day and night temperatures in the forecast, date and temperatures centred in the card.

Full list / Повний список / Полный список: [RELEASE_NOTES.md](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/RELEASE_NOTES.md).
