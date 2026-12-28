# 0.6.2-dev1: тестова збірка · тестовая сборка · test build

🇺🇦 Тестова версія для панелей, де ввімкнено «Отримувати тестові версії».
Нове: своя черга й час екранів, власні екрани, кольорові теми, таймер,
історія подій, друге джерело тривог для областей і районів. SmallTV-Ultra
сама наново підключається до Wi-Fi, коли перевірки тривог лишаються без
відповіді. Повний список: [RELEASE_NOTES.md](../../RELEASE_NOTES.md).
Її перевіряли на двох справжніх SmallTV-Ultra під час справжньої тривоги:
понад дві з половиною години до останньої правки і 40 хвилин із нею.
Добова перевірка ще триває.
**Файли для SDC2 лише зібрано: на справжній SDC2 цю версію ще ніхто не
запускав**, а системні бібліотеки в ній змінилися. Якщо вона не
запуститься, плата може сама повернутися до попередньої версії, але на
справжній платі це не перевірено. Перед оновленням збережіть копію
налаштувань.

🇷🇺 Тестовая версия для панелей, где включено «Получать тестовые версии».
Новое: свой порядок и время экранов, собственные экраны, цветовые темы,
таймер, история событий, второй источник тревог для областей и районов.
SmallTV-Ultra сама заново подключается к Wi-Fi, когда проверки тревог
остаются без ответа. Полный список:
[RELEASE_NOTES.md](../../RELEASE_NOTES.md).
Её проверяли на двух настоящих SmallTV-Ultra во время настоящей тревоги:
больше двух с половиной часов до последней правки и 40 минут с ней.
Суточная проверка ещё идёт.
**Файлы для SDC2 только собраны: на настоящей SDC2 эту версию ещё никто не
запускал**, а системные библиотеки в ней изменились. Если она не
запустится, плата может сама вернуться к прежней версии, но на настоящей
плате это не проверено. Перед обновлением сохраните копию настроек.

🇬🇧 A test version for panels with "Get test versions" ticked. New: own
order and time of the screens, screens you build yourself, colour themes, a
timer, the event history, a second source of alerts for regions and
districts. The SmallTV-Ultra joins the Wi-Fi again by itself when alert
checks stay without an answer. The whole list:
[RELEASE_NOTES.md](../../RELEASE_NOTES.md).
It was tried on two real SmallTV-Ultra during a real alert: more than two
and a half hours before the last fix and 40 minutes with it. A 24-hour
check is still running.
**The SDC2 files are only built: nobody has run this version on a real SDC2
yet**, and its system libraries have changed. If it does not start, the
board may return to the version before by itself, but this was not tried on
a real board. Save a copy of the settings before the update.

Built from commit `14831d288fcc429617d4e50325b11ee905d60bd37e961bc6032471431a17fd0f`.

| File | Board | Shelly | Power schedule |
|---|---|:-:|:-:|
| `usp-mini-0.6.2-dev1.bin` | ESP8266 | — | ✅ |
| `usp-mini-0.6.2-dev1-shelly.bin` | ESP8266 | ✅ | ✅ |
| `usp-mini-0.6.2-dev1-nopower.bin` | ESP8266 | — | — |
| `usp-mini-0.6.2-dev1-sdc2.bin` | SDC2 | — | ✅ |
| `usp-mini-0.6.2-dev1-sdc2-shelly.bin` | SDC2 | ✅ | ✅ |
| `usp-mini-0.6.2-dev1-sdc2-nopower.bin` | SDC2 | — | — |
