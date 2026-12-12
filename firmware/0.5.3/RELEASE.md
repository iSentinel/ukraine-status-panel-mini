## 📦 Файли · Files

**GeekMagic SmallTV (ESP8266)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.3.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.3-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.3-nopower.bin` | ✅ | ✅ | — | — |
| `usp-mini-loader-0.5.3.bin` | завантажувач / загрузчик / loader | | | |
| `smalltv-mod-loader-v3.17.0.bin` | запасний / запасной / spare | | | |

**JUZIPi SD PRO, плата / плата / board SDC2 (ESP32-C2)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.3-sdc2.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.3-sdc2-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.3-sdc2-nopower.bin` | ✅ | ✅ | — | — |

🚨 тривоги / тревоги / alerts · 🎯 тип загрози в областях / тип угрозы в областях / threat type in regions · ⚡ графік відключень / график отключений / power schedule · 🔌 Shelly

Перше встановлення / Первая установка / First install:
SmallTV: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_EN.md).
SDC2: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_EN.md).
Перевірте суми / Проверьте суммы / Check the sums: `SHA256SUMS`.

⚠️ Файли `-sdc2` лише для SDC2, інші лише для ESP8266. / Файлы `-sdc2` только для SDC2, остальные только для ESP8266. / `-sdc2` files are for SDC2 only, the others for ESP8266 only.

---

### 🇺🇦 Що нового в 0.5.3

- 🕐 **Секунди праворуч угорі або внизу**: новий вибір «Компактні секунди» в розділі «Годинник». «Як раніше» залишає вигляд 0.5.2.
- 🎨 **Свої кольори екрана годинника**: години й хвилини, двокрапка, секунди, дата, назва міста й другий годинник — кожне окремо. Готові набори: Стандарт, Чорний, Бурштин, Крига, Термінал, Нічний червоний.
- 👓 **Кольори завжди читабельні**: колір, який погано видно на фоні, не застосовується. Кольори тривог не змінюються.
- 💱 **Новий екран «Курси валют»** (вимкнений за замовчуванням): USD, EUR і PLN від ПриватБанку (картка), monobank або НБУ (офіційний курс). Оновлення раз на годину, ніколи під час тривоги. Старі курси сірі, через добу зникають.
- ℹ️ monobank працює лише на SDC2: на SmallTV (ESP8266) для його відповіді не вистачає пам’яті.

### 🇷🇺 Что нового в 0.5.3

- 🕐 **Секунды справа вверху или внизу**: новый выбор «Компактные секунды» в разделе «Часы». «Как раньше» оставляет вид 0.5.2.
- 🎨 **Свои цвета экрана часов**: часы и минуты, двоеточие, секунды, дата, название города и вторые часы — каждое отдельно. Готовые наборы: Стандарт, Чёрный, Янтарь, Лёд, Терминал, Ночной красный.
- 👓 **Цвета всегда читаемые**: цвет, который плохо видно на фоне, не применяется. Цвета тревог не меняются.
- 💱 **Новый экран «Курсы валют»** (выключен по умолчанию): USD, EUR и PLN от ПриватБанка (карта), monobank или НБУ (официальный курс). Обновление раз в час, никогда во время тревоги. Старые курсы серые, через сутки исчезают.
- ℹ️ monobank работает только на SDC2: на SmallTV (ESP8266) для его ответа не хватает памяти.

### 🇬🇧 What's new in 0.5.3

- 🕐 **Seconds upper right or lower right**: new "Compact seconds" choice under Clock. "As before" keeps the 0.5.2 look.
- 🎨 **Own clock screen colours**: hours and minutes, colon, seconds, date, city name and second clock, each on its own. Ready sets: Standard, Pure black, Amber, Ice blue, Terminal, Night red.
- 👓 **Colours stay readable**: a colour hard to see on the background is not used. Alert colours never change.
- 💱 **New "Exchange rates" screen** (off by default): USD, EUR and PLN from PrivatBank (card), monobank or the National Bank (official rate). Updated once an hour, never during an alert. Old rates turn grey and are dropped after a day.
- ℹ️ monobank works only on SDC2: the SmallTV (ESP8266) has too little memory for its answer.

Full list / Повний список / Полный список: [RELEASE_NOTES.md](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/RELEASE_NOTES.md).
