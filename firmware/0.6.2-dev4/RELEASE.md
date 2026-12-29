# 0.6.2-dev4: тестова збірка · тестовая сборка · test build

🇺🇦 Тестова версія для панелей, де ввімкнено «Отримувати тестові версії».
**SmallTV-Ultra:** панель відповідає в мережі надійніше. З версії 0.6.1 у
частини користувачів губилися перевірки тривог і не відкривалася сторінка
панелі. На одній такій панелі пробна збірка з цією зміною виконала 1206 з
1208 перевірок тривог, а з 0.6.2-dev2 на тому ж місці лише 55 зі 134.
**За це довелося прибрати курси monobank на Ultra**: для них не вистачає
пам'яті. Якщо у вас вибрано monobank, виберіть ПриватБанк або НБУ.
Панель також сама звільняє пам'ять від зв'язку з AIDA64 перед
завантаженнями. Якщо Wi-Fi перестає надсилати дані й пам'ять закінчується,
вона вчасно перезапускається і за кілька секунд знову перевіряє тривоги.
**SDC2:** сторінка панелі більше не продовжує відповідь, на яку вийшов час,
тому не затримує перевірки тривог. monobank на SDC2 залишився. На справжній
SDC2 цю зміну ще не перевірено.
Якщо перевірки знову губляться, збережіть `/api/status` до перезапуску.
Перед оновленням збережіть копію налаштувань.

🇷🇺 Тестовая версия для панелей, где включено «Получать тестовые версии».
**SmallTV-Ultra:** панель отвечает в сети надёжнее. С версии 0.6.1 у части
пользователей терялись проверки тревог и не открывалась страница панели. На
одной такой панели пробная сборка с этим изменением выполнила 1206 из 1208
проверок тревог, а с 0.6.2-dev2 на том же месте только 55 из 134.
**За это пришлось убрать курсы monobank на Ultra**: для них не хватает
памяти. Если у вас выбран monobank, выберите ПриватБанк или НБУ.
Панель также сама освобождает память от связи с AIDA64 перед
загрузками. Если Wi-Fi перестаёт отправлять данные и память кончается, она
вовремя перезапускается и через несколько секунд снова проверяет тревоги.
**SDC2:** страница панели больше не продолжает ответ, на который вышло
время, поэтому не задерживает проверки тревог. monobank на SDC2 остался. На
настоящей SDC2 это изменение ещё не проверено.
Если проверки снова теряются, сохраните `/api/status` до перезапуска.
Перед обновлением сохраните копию настроек.

🇬🇧 A test version for panels with "Get test versions" ticked.
**SmallTV-Ultra:** the panel answers on the network more reliably. Since
0.6.1 some users lost alert checks and could not open the panel's page. On
one such panel a trial build with this change made 1206 of 1208 alert
checks; with 0.6.2-dev2 in the same place it was only 55 of 134.
**The price is that monobank rates are gone on the Ultra**: there is not
enough memory for them. If you chose monobank, choose PrivatBank or NBU.
The panel also frees the memory of the AIDA64 connection before
downloads. When Wi-Fi stops sending and memory runs out, it restarts in time
and checks alerts again within seconds.
**SDC2:** the panel's page no longer goes on with an answer whose time is
over, so it does not hold up the alert checks. monobank stays on the SDC2.
This change has not been tested on a real SDC2.
If checks are lost again, save `/api/status` before a restart.
Save a copy of the settings before the update.

What is new since 0.6.1: [RELEASE_NOTES.md](../../RELEASE_NOTES.md).

Built from commit `895480e61644dbf67ef31193f834601549510d79f3f042ae6793bcc624918c9d`.

| File | Board | Shelly | Power schedule |
|---|---|:-:|:-:|
| `usp-mini-0.6.2-dev4.bin` | ESP8266 | — | ✅ |
| `usp-mini-0.6.2-dev4-shelly.bin` | ESP8266 | ✅ | ✅ |
| `usp-mini-0.6.2-dev4-nopower.bin` | ESP8266 | — | — |
| `usp-mini-0.6.2-dev4-sdc2.bin` | SDC2 | — | ✅ |
| `usp-mini-0.6.2-dev4-sdc2-shelly.bin` | SDC2 | ✅ | ✅ |
| `usp-mini-0.6.2-dev4-sdc2-nopower.bin` | SDC2 | — | — |
