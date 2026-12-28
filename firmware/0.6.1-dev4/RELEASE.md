# 0.6.1-dev4: тестова збірка · тестовая сборка · test build

🇺🇦 Тестова версія для панелей, де ввімкнено «Отримувати тестові версії».
Нове: панель більше не перезапускається, коли роутер ненадовго перестає
відповідати. Файл `usp-mini-0.6.1-dev4-shelly.bin` перевірено на справжній
SmallTV-Ultra протягом 30 хвилин; екран напруги не перевірено. Два інші
файли для ESP8266 перевірено там само коротко.
Файли для SDC2 лише зібрано: на справжній SDC2 їх ще не запускали.

🇷🇺 Тестовая версия для панелей, где включено «Получать тестовые версии».
Новое: панель больше не перезапускается, когда роутер ненадолго перестаёт
отвечать. Файл `usp-mini-0.6.1-dev4-shelly.bin` проверен на настоящей
SmallTV-Ultra в течение 30 минут; экран напряжения не проверен. Два других
файла для ESP8266 проверены там же коротко.
Файлы для SDC2 только собраны: на настоящей SDC2 их ещё не запускали.

🇬🇧 A test version for panels with "Get test versions" ticked. New: the
panel no longer restarts when the router stops answering for a short while.
The file `usp-mini-0.6.1-dev4-shelly.bin` was checked on a real
SmallTV-Ultra for 30 minutes; the voltage screen was not checked. The two
other ESP8266 files had a short check on the same panel.
The SDC2 files are only built: they have not run on a real SDC2 yet.

Built from commit `f28e6dfe4c6822b4acd2ae862df811fffb87d54d5fbf9196ed24feaf814dc5ae`.

| File | Board | Shelly | Power schedule |
|---|---|:-:|:-:|
| `usp-mini-0.6.1-dev4.bin` | ESP8266 | — | ✅ |
| `usp-mini-0.6.1-dev4-shelly.bin` | ESP8266 | ✅ | ✅ |
| `usp-mini-0.6.1-dev4-nopower.bin` | ESP8266 | — | — |
| `usp-mini-0.6.1-dev4-sdc2.bin` | SDC2 | — | ✅ |
| `usp-mini-0.6.1-dev4-sdc2-shelly.bin` | SDC2 | ✅ | ✅ |
| `usp-mini-0.6.1-dev4-sdc2-nopower.bin` | SDC2 | — | — |
