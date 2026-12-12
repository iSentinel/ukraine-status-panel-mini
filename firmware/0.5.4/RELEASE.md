## 📦 Файли · Files

**GeekMagic SmallTV (ESP8266)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.4.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.4-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.4-nopower.bin` | ✅ | ✅ | — | — |
| `usp-mini-loader-0.5.4.bin` | завантажувач / загрузчик / loader | | | |
| `smalltv-mod-loader-v3.17.0.bin` | запасний / запасной / spare | | | |

**JUZIPi SD PRO, плата / плата / board SDC2 (ESP32-C2)**

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.5.4-sdc2.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.5.4-sdc2-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.5.4-sdc2-nopower.bin` | ✅ | ✅ | — | — |

🚨 тривоги / тревоги / alerts · 🎯 тип загрози в областях / тип угрозы в областях / threat type in regions · ⚡ графік відключень / график отключений / power schedule · 🔌 Shelly

Перше встановлення / Первая установка / First install:
SmallTV: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_EN.md).
SDC2: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_SDC2_EN.md).
Перевірте суми / Проверьте суммы / Check the sums: `SHA256SUMS`.

⚠️ Файли `-sdc2` лише для SDC2, інші лише для ESP8266. / Файлы `-sdc2` только для SDC2, остальные только для ESP8266. / `-sdc2` files are for SDC2 only, the others for ESP8266 only.

---

### 🇺🇦 Що нового в 0.5.4

- 🚨 **Повноекранна тривога в ротації** (вимкнено за замовчуванням; розділ «Тривоги»): якщо пріоритетний екран тривоги вимкнено, під час тривоги великий екран тривоги стає ще одним екраном ротації. Інші екрани (годинник, погода, світло) показуються далі. Після відбою екран тривоги прибирається.
- ⏱ Приклад: годинник, погода і світло по 15 с — цикл 60 с, з них екран тривоги 15 с.
- ℹ️ Без зв’язку під час тривоги екран лишається в ротації з попередженням про застарілі дані. Старі налаштування працюють як раніше.

### 🇷🇺 Что нового в 0.5.4

- 🚨 **Полноэкранная тревога в ротации** (выключена по умолчанию; раздел «Тревоги»): если приоритетный экран тревоги выключен, во время тревоги большой экран тревоги становится ещё одним экраном ротации. Остальные экраны (часы, погода, свет) показываются дальше. После отбоя экран тревоги убирается.
- ⏱ Пример: часы, погода и свет по 15 с — цикл 60 с, из них экран тревоги 15 с.
- ℹ️ Без связи во время тревоги экран остаётся в ротации с предупреждением об устаревших данных. Старые настройки работают как раньше.

### 🇬🇧 What's new in 0.5.4

- 🚨 **Full-screen alert in rotation** (off by default; Alerts section): with the priority alert screen off, the large alert screen becomes one more rotation screen during an alert. The other screens (clock, weather, power) keep showing. After the all-clear the alert screen is removed.
- ⏱ Example: clock, weather and power at 15 s each give a 60 s cycle, 15 s of it on the alert screen.
- ℹ️ Without network during an alert the screen stays in the rotation with an old-data warning. Old settings work as before.

Full list / Повний список / Полный список: [RELEASE_NOTES.md](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/RELEASE_NOTES.md).
