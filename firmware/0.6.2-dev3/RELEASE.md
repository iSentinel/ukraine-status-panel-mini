# 0.6.2-dev3: тестова збірка · тестовая сборка · test build

🇺🇦 Тестова версія для панелей, де ввімкнено «Отримувати тестові версії».
**SDC2:** коли домашній Wi-Fi зникає, панель тепер сама пробує повернутися в
мережу кожні 10 секунд. Раніше вона могла надовго перестати пробувати або не
помітити, що мережі вже немає. Можливо, саме через це на одній справжній SDC2
з 0.6.2-dev1 перевірки тривог зупинялися на 75 і на 180 секунд, але причину
ще не доведено. Запис утрат мережі (`miniWifiDrops` у `/api/status`) з dev2
залишився. На справжній SDC2 ці зміни ще не перевірено.
Якщо перевірки знову зупиняться, збережіть `/api/status` до перезапуску.
**SmallTV-Ultra:** поводження таке саме, як у 0.6.2-dev1 і dev2. Дві справжні
Ultra з dev1 пропрацювали 10 і 11 годин без жодної пропущеної перевірки
тривог.
Перед оновленням збережіть копію налаштувань.

🇷🇺 Тестовая версия для панелей, где включено «Получать тестовые версии».
**SDC2:** когда домашний Wi-Fi пропадает, панель теперь сама пробует вернуться
в сеть каждые 10 секунд. Раньше она могла надолго перестать пробовать или не
заметить, что сети уже нет. Возможно, именно из-за этого на одной настоящей
SDC2 с 0.6.2-dev1 проверки тревог останавливались на 75 и на 180 секунд, но
причина ещё не доказана. Запись потерь сети (`miniWifiDrops` в `/api/status`)
из dev2 осталась. На настоящей SDC2 эти изменения ещё не проверены.
Если проверки снова остановятся, сохраните `/api/status` до перезапуска.
**SmallTV-Ultra:** поведение такое же, как в 0.6.2-dev1 и dev2. Две настоящие
Ultra с dev1 проработали 10 и 11 часов без единой пропущенной проверки
тревог.
Перед обновлением сохраните копию настроек.

🇬🇧 A test version for panels with "Get test versions" ticked.
**SDC2:** when the home Wi-Fi is lost, the panel now tries to come back by
itself every 10 seconds. Before, it could stop trying for a long time or not
notice that the network was gone. This may be why the alert checks stopped
for 75 and for 180 seconds on one real SDC2 with 0.6.2-dev1, but the cause is
not proven yet. The record of the losses (`miniWifiDrops` in `/api/status`)
from dev2 is still there. These changes have not been tested on a real SDC2.
If the checks stop again, save `/api/status` before a restart.
**SmallTV-Ultra:** it behaves as in 0.6.2-dev1 and dev2. Two real Ultra with
dev1 ran for 10 and 11 hours without a missed alert check.
Save a copy of the settings before the update.

What is new since 0.6.1: [RELEASE_NOTES.md](../../RELEASE_NOTES.md).

Built from commit `cfc34905e2da3a2b999af6ed0a4db201c61642987c301b4ab0108a16f4687245`.

| File | Board | Shelly | Power schedule |
|---|---|:-:|:-:|
| `usp-mini-0.6.2-dev3.bin` | ESP8266 | — | ✅ |
| `usp-mini-0.6.2-dev3-shelly.bin` | ESP8266 | ✅ | ✅ |
| `usp-mini-0.6.2-dev3-nopower.bin` | ESP8266 | — | — |
| `usp-mini-0.6.2-dev3-sdc2.bin` | SDC2 | — | ✅ |
| `usp-mini-0.6.2-dev3-sdc2-shelly.bin` | SDC2 | ✅ | ✅ |
| `usp-mini-0.6.2-dev3-sdc2-nopower.bin` | SDC2 | — | — |
