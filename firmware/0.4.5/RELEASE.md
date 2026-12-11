## 📦 Файли · Files

| Файл / File | 🚨 | 🎯 | ⚡ | 🔌 |
|---|:-:|:-:|:-:|:-:|
| `usp-mini-0.4.5.bin` | ✅ | ✅ | ✅ | — |
| `usp-mini-0.4.5-shelly.bin` | ✅ | ✅ | ✅ | ✅ |
| `usp-mini-0.4.5-nopower.bin` | ✅ | ✅ | — | — |
| `usp-mini-loader-0.4.5.bin` | завантажувач / загрузчик / loader | | | |
| `smalltv-mod-loader-v3.17.0.bin` | запасний / запасной / spare | | | |

🚨 тривоги / тревоги / alerts · 🎯 тип загрози в областях / тип угрозы в областях / threat type in regions · ⚡ графік відключень / график отключений / power schedule · 🔌 Shelly

Перше встановлення / Первая установка / First install: [UA](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_UA.md) · [RU](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_RU.md) · [EN](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/INSTALL_EN.md).
Перевірте суми / Проверьте суммы / Check the sums: `SHA256SUMS`.

ℹ️ Окремої збірки `-full` більше немає: `-shelly` тепер уміє все. Панелі з `-full` 0.4.2 отримають `-shelly`. / Отдельной сборки `-full` больше нет: `-shelly` теперь умеет всё. Панели с `-full` 0.4.2 получат `-shelly`. / There is no separate `-full` build any more: `-shelly` now has everything. Panels on the 0.4.2 `-full` build are offered `-shelly`.

🧪 Збірка `-shelly` перевірена на GeekMagic SmallTV-Ultra: день роботи з обласними тривогами, Shelly й графіком без збоїв. / Сборка `-shelly` проверена на GeekMagic SmallTV-Ultra: день работы с областными тревогами, Shelly и графиком без сбоев. / The `-shelly` build was tested on a GeekMagic SmallTV-Ultra: a day with regional alerts, Shelly and the power schedule, no failures.

---

### 🇺🇦 Що нового в 0.4.5

- 🏘️ **Тривога для свого району** (NEPTUN): Тривоги → «Район». Тривоги в сусідніх районах більше не рахуються.
- 🎨 **Колір тривоги за цілями**: жовтий для БПЛА, червоний для ракет, фіолетовий для балістики. Без цілей колір як рівень NEPTUN. Ракета без області рахується лише першу хвилину.
- 🟡 **«ЖОВТА ТРИВОГА»**, як на мапі NEPTUN, замість «ПОПЕРЕДЖЕННЯ».
- 🖼️ **Свій колір фону**: Екрани → «Фон». Під час тривоги на весь екран фон кольору тривоги.
- 🌅 **Схід і захід сонця** на екрані погоди, з маленьким сонцем.
- 💡 **«Інверсна підсвітка» діє одразу**, без перезапуску.
- 🔔 **Оновлення через сторінку суворіше**: старішу версію не пропонує, завантаження має ліміт часу.
- 🔌 **`-shelly` показує типи цілей**, як інші збірки.
- 📲 **Наш завантажувач** для першого встановлення: QR‑код на екрані, сторінка на телефоні, перевірка файлу до запису.

### 🇷🇺 Что нового в 0.4.5

- 🏘️ **Тревога для своего района** (NEPTUN): Тревоги → «Район». Тревоги в соседних районах больше не учитываются.
- 🎨 **Цвет тревоги по целям**: жёлтый для БПЛА, красный для ракет, фиолетовый для баллистики. Без целей цвет по уровню NEPTUN. Ракета без области учитывается только первую минуту.
- 🟡 **«ЖОВТА ТРИВОГА»**, как на карте NEPTUN, вместо «ПОПЕРЕДЖЕННЯ».
- 🖼️ **Свой цвет фона**: Экраны → «Фон». Во время тревоги на весь экран фон цвета тревоги.
- 🌅 **Восход и закат солнца** на экране погоды, с маленьким солнышком.
- 💡 **«Инверсная подсветка» действует сразу**, без перезапуска.
- 🔔 **Обновление через страницу строже**: более старую версию не предлагает, загрузка ограничена по времени.
- 🔌 **`-shelly` показывает типы целей**, как другие сборки.
- 📲 **Наш загрузчик** для первой установки: QR‑код на экране, страница на телефоне, проверка файла до записи.

### 🇬🇧 What's new in 0.4.5

- 🏘️ **Alerts for your district** (NEPTUN): Alerts → "District". Alerts in neighbouring districts no longer count.
- 🎨 **Alert colour follows the targets**: yellow for drones, red for missiles, purple for ballistic missiles. With no targets the colour follows the NEPTUN level. A missile without a region counts only for its first minute.
- 🟡 **"YELLOW ALERT"** as on the NEPTUN map, instead of "WARNING".
- 🖼️ **Your own background colour**: Screens → "Background". A full-screen alert still uses the alert colour.
- 🌅 **Sunrise and sunset** on the weather screen, with a small sun.
- 💡 **"Inverted backlight" works at once**, no restart needed.
- 🔔 **Stricter online update**: no older version is offered; downloads have a time limit.
- 🔌 **`-shelly` shows the target kinds** like the other builds.
- 📲 **Our own loader** for the first install: QR code on the screen, upload page on the phone, the file is checked before it is written.

0.4.3 і 0.4.4 окремо не виходили. / 0.4.3 и 0.4.4 отдельно не выходили. / 0.4.3 and 0.4.4 were not released on their own.

Full list / Повний список / Полный список: [RELEASE_NOTES.md](https://github.com/iSentinel/ukraine-status-panel-mini/blob/main/RELEASE_NOTES.md).
