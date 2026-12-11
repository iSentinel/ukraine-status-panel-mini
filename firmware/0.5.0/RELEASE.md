## 📦 Файли · Files

**GeekMagic SmallTV (ESP8266)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.0.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.0-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.0-nopower.bin` | ✅ | ✅ | — | — |
| `usp-mini-loader-0.5.0.bin` | завантажувач / загрузчик / loader | | | |
| `smalltv-mod-loader-v3.17.0.bin` | запасний / запасной / spare | | | |

**JUZIPi SD PRO, плата / плата / board SDC2 (ESP32-C2)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.0-sdc2.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.0-sdc2-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.0-sdc2-nopower.bin` | ✅ | ✅ | — | — |

🚨 тривоги / тревоги / alerts · 🎯 тип загрози в областях / тип угрозы в областях / threat type in regions · ⚡ графік відключень / график отключений / power schedule · 🔌 Shelly

Перше встановлення / Первая установка / First install:
SmallTV: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_EN.md).
SDC2: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_EN.md).
Перевірте суми / Проверьте суммы / Check the sums: `SHA256SUMS`.

⚠️ Файли `-sdc2` лише для SDC2, інші лише для ESP8266. / Файлы `-sdc2` только для SDC2, остальные только для ESP8266. / `-sdc2` files are for SDC2 only, the others for ESP8266 only.

---

### 🇺🇦 Що нового в 0.5.0

- ⌚ **Друга плата: SDC2** (годинник JUZIPi SD PRO на ESP32-C2). Свої три збірки, ті самі екрани й сторінка. Встановлення через CAW Clock, див. інструкцію SDC2.
- 🧠 **SDC2 стабільніша щодо пам'яті**: менший буфер TLS і точніша перевірка пам'яті перед завантаженням. Година роботи без збоїв.
- ❄️ **Сніжинка** на екрані погоди при снігу.
- 📊 **Три вигляди екрана світла**: дві смуги по 12 годин (як було), список найближчих відключень або сітка з 24 годин. Електрика → «Вигляд екрана».

### 🇷🇺 Что нового в 0.5.0

- ⌚ **Вторая плата: SDC2** (часы JUZIPi SD PRO на ESP32-C2). Свои три сборки, те же экраны и страница. Установка через CAW Clock, см. инструкцию SDC2.
- 🧠 **SDC2 стабильнее по памяти**: меньший буфер TLS и более точная проверка памяти перед загрузкой. Час работы без сбоев.
- ❄️ **Снежинка** на экране погоды при снеге.
- 📊 **Три вида экрана света**: две полосы по 12 часов (как было), список ближайших отключений или сетка из 24 часов. Электрика → «Вид экрана».

### 🇬🇧 What's new in 0.5.0

- ⌚ **Second board: SDC2** (JUZIPi SD PRO clock with ESP32-C2). Its own three builds, the same screens and web page. Installed through CAW Clock, see the SDC2 guide.
- 🧠 **SDC2 memory**: a smaller TLS buffer and a more exact memory check before a download. An hour without failures.
- ❄️ **Snowflake** on the weather screen when it snows.
- 📊 **Three power screen layouts**: two 12-hour bands (as before), a list of the next outages, or a 24-hour grid. Power → "Screen layout".

Full list / Повний список / Полный список: [RELEASE_NOTES.md](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/RELEASE_NOTES.md).
