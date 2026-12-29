# 0.6.2-dev2: тестова збірка · тестовая сборка · test build

🇺🇦 Тестова версія для панелей, де ввімкнено «Отримувати тестові версії».
**SDC2:** панель тепер запам'ятовує, коли й чому зникав домашній Wi-Fi
(поле `miniWifiDrops` у `/api/status`). На одній справжній SDC2 з
0.6.2-dev1 перевірки тривог двічі зупинялися: на 75 і на 180 секунд. Ця
збірка **ще не виправляє** такі паузи, вона допоможе знайти їхню причину.
**SmallTV-Ultra:** код той самий, що в 0.6.2-dev1, змінився лише номер
версії. Дві справжні Ultra з dev1 працюють понад сім годин без пропущеної
перевірки, добова перевірка ще триває.
Файли dev2 на справжніх панелях ще не запускали. Перед оновленням збережіть
копію налаштувань.

🇷🇺 Тестовая версия для панелей, где включено «Получать тестовые версии».
**SDC2:** панель теперь запоминает, когда и почему пропадал домашний Wi-Fi
(поле `miniWifiDrops` в `/api/status`). На одной настоящей SDC2 с
0.6.2-dev1 проверки тревог дважды останавливались: на 75 и на 180 секунд.
Эта сборка **ещё не исправляет** такие паузы, она поможет найти их причину.
**SmallTV-Ultra:** код тот же, что в 0.6.2-dev1, изменился только номер
версии. Две настоящие Ultra с dev1 работают больше семи часов без
пропущенной проверки, суточная проверка ещё идёт.
Файлы dev2 на настоящих панелях ещё не запускали. Перед обновлением
сохраните копию настроек.

🇬🇧 A test version for panels with "Get test versions" ticked.
**SDC2:** the panel now remembers when and why the home Wi-Fi was lost
(`miniWifiDrops` in `/api/status`). On one real SDC2 with 0.6.2-dev1 the
alert checks stopped twice, for 75 and for 180 seconds. This build **does
not fix** these pauses yet, it helps to find their cause.
**SmallTV-Ultra:** the same code as in 0.6.2-dev1, only the version number
is new. Two real Ultra with dev1 have run for more than seven hours without
a missed check, and a 24-hour check is still running.
The dev2 files have not been started on real panels yet. Save a copy of the
settings before the update.

What is new since 0.6.1: [RELEASE_NOTES.md](../../RELEASE_NOTES.md).

Built from commit `4248daab00e0abbab52a26b93265f992e606589fe3647ddeef227d790279e9ee`.

| File | Board | Shelly | Power schedule |
|---|---|:-:|:-:|
| `usp-mini-0.6.2-dev2.bin` | ESP8266 | — | ✅ |
| `usp-mini-0.6.2-dev2-shelly.bin` | ESP8266 | ✅ | ✅ |
| `usp-mini-0.6.2-dev2-nopower.bin` | ESP8266 | — | — |
| `usp-mini-0.6.2-dev2-sdc2.bin` | SDC2 | — | ✅ |
| `usp-mini-0.6.2-dev2-sdc2-shelly.bin` | SDC2 | ✅ | ✅ |
| `usp-mini-0.6.2-dev2-sdc2-nopower.bin` | SDC2 | — | — |
