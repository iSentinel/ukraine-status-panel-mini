# Answers of the services for the host tests

`tests/test_service_answers.cpp` reads these files and gives them to the
code that the panel uses for the answers of the weather and alert services.

| File | What it is | Where it comes from |
| --- | --- | --- |
| `open_meteo_limit.json` | Open-Meteo refuses: too many requests today | The real answer, received on 2026-12-17 |
| `open_meteo_forecast.json` | Weather now and three days, Kyiv | Written by hand in the shape of the Open-Meteo documentation, for the request the panel sends |
| `open_meteo_now.json` | Weather now only (no forecast days), New York | Written by hand in the same shape |
| `kyiv_alert_quiet.json` | Kyiv Digital: no alert | The fields and values of the real answer of 2026-12-17. It was seen as XML in a browser and written here as JSON; how an empty `last_cause` looks in JSON was not seen (the panel does not read it) |
| `kyiv_alert_active.json` | Kyiv Digital: alert with two causes | Written by hand in the same shape |
| `outage_backup_kyiv.json` | Outage schedule of Kyiv for two days with a message about emergency outages, for `tests/test_power_backup.cpp` | The real file `data/kyiv.json` of [outage-data-ua](https://github.com/uapowerguardkit/outage-data-ua) (format under MIT, the hours are from the public page of the operator), version `ea75889` of 2026-12-23. Cut down to the groups 1.1, 9.1 and 10.1, with only a few lines left of `preset` |
| `outage_backup_chernivtsi.json` | Outage schedule of Chernivtsi region for two days; its groups have one number, for `tests/test_power_backup.cpp` | The real file `data/chernivtsi.json` of the same project, version `a1709ae` of 2026-12-28. Cut down to the groups 1, 10 and 12, with only group 1 left in two lists of `preset` |
| `outage_backup_rivne.json` | Rivne region on a day for which the operator has published nothing ("Очікується"), for the same test | The real file `data/rivne.json` of the same project, version `ce3bb8f6` of 2026-12-31. Only group 1.1 and a few lines are left of `preset` |
| `outage_backup_poltava_end.txt` | The last 4096 bytes of the file of Poltava region, as the panel asks for them, with a message about a schedule of emergency outages, for the same test | The end of the real file `data/poltava.json` of the same project, version `bd3c1f2` of 2026-12-30 |
| `siren_alerts.json`, `neptun_alerts.json` | The alert lists of siren.pp.ua and NEPTUN at the same time, for `tests/test_siren_alerts.cpp` | The real answers, recorded 15 seconds apart on 2026-12-25 |
| `alerts_in_ua_kyiv_ballistic.md`, `alerts_in_ua_no_ballistic.md` | The public report of alerts.in.ua during two alerts in Kyiv: with ballistic missiles over Kyiv, and without them, for `tests/test_ballistic_report.cpp` | The real answers, received on 2026-12-28 at 21:35 and 19:42 Kyiv time |

The hand-written files can be replaced by answers saved from the real
services: the test compares the numbers in its table `kForecast` /
`kNow` with the file, so change both together.
