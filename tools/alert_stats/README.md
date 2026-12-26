# Статистика тревог: кто сообщает раньше

Программа читает открытые страницы сервисов тревог, записывает каждое
начало и каждый отбой и показывает, кто и на сколько секунд опаздывает.
Панель она не трогает, ключи и пароли ей не нужны.

## Установка (Debian, Ubuntu)

```
sudo apt install python3-venv
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt
.venv/bin/python alert_stats.py record      # запись, остановка Ctrl+C
```

Для постоянной работы есть файл службы `alert-stats.service`: положите его в
`~/.config/systemd/user/`, проверьте в нём пути и выполните:

```
systemctl --user daemon-reload
systemctl --user enable --now alert-stats
sudo loginctl enable-linger "$USER"         # работать и без входа в систему
systemctl --user status alert-stats         # проверить
```

## Сводка

```
.venv/bin/python alert_stats.py report --days 7
.venv/bin/python alert_stats.py report --days 1 --list    # и каждая тревога
```

- **start**: сколько секунд прошло от официального времени начала.
- **end**: сколько секунд прошло от первого сервиса, показавшего отбой.
- Три числа: обычная задержка, задержка самых медленных 10 %, число тревог.
- **missed**: тревоги, которые этот сервис не показал. Источник «Ubilling
  alerts.in.ua» не различает новые тревоги в области, где уже есть давняя
  тревога у линии фронта, поэтому пропусков у него больше.
- **gaps**: сколько раз сервис не отвечал или запись прерывалась.

Страницы читаются раз в 10–40 секунд, поэтому каждая цифра включает до одного
такого шага. Сервисы считают запросы по интернет-адресу, а он общий с
панелями дома: не делайте паузы короче.

## Откуда данные

NEPTUN (neptun.in.ua), siren.pp.ua, alerts.in.ua, alerts-api.dan.org.ua,
JAAM (jaam.net.ua), Ubilling (ubilling.net.ua), [tryvoha.online](https://tryvoha.online/)
и Киев Цифровой (kyiv.digital). Это не официальные системы оповещения:
при тревоге следуйте официальным сигналам.

## Новый источник

В `feeds.py` добавьте функцию чтения и одну строку в `FEEDS`, затем
перезапустите службу: `systemctl --user restart alert-stats`.

## Файлы

| Файл | Что в нём |
| --- | --- |
| `alert_stats.py` | запись и команды |
| `feeds.py` | список сервисов и чтение их ответов |
| `report.py` | расчёт задержек |
| `data/changes-ГГГГ-ММ.jsonl` | записанные изменения, время UTC |
| `data/alert-stats.log` | журнал, не больше 20 МБ |
