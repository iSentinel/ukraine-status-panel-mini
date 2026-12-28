"""Checks of the reader of average fuel prices (tools/fuel_average.py).

No site is read: the CSV pieces below are made by hand in the layout of
the open data file of AZS24 (tsiny-ukraina.csv). Run:
python3 tests/test_fuel_average.py
"""
import json
import sys
import tempfile
import time
import unittest
from datetime import date
from email.message import Message
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import fuel_average as average

average.logger.remove()   # the checks need no log lines

HEADER = "date,fuel,fuel_name,min_uah,avg_uah,max_uah,prices_count,networks_count\n"
TODAY = date(2026, 12, 17)
DEC_16 = 1797379200   # 2026-12-16 00:00 UTC in Unix seconds
DEC_17 = 1797465600   # 2026-12-17 00:00 UTC

# Two days of the file: the newest day has a full set of prices, branded
# and other fuels the panel does not show are in it as well.
TWO_DAYS = HEADER + """\
2026-12-16,a95,А-95,77.99,81.40,86.99,4100,48
2026-12-16,dp,ДП,85.99,90.80,96.99,4050,47
2026-12-16,gaz,Газ,38.90,42.60,47.99,3200,41
2026-12-17,a92,А-92,74.99,78.10,82.99,900,20
2026-12-17,a95,А-95,77.99,81.65,86.99,4180,48
2026-12-17,a95-premium,А-95+,80.99,85.20,90.99,3500,40
2026-12-17,dp,ДП,85.99,91.10,96.99,4120,47
2026-12-17,dp-premium,ДП+,88.99,94.30,99.99,3300,39
2026-12-17,gaz,Газ,38.90,42.90,47.99,3300,41
2026-12-17,metan,Метан,30.00,35.00,40.00,150,5
"""


# What fuel_prices.fetch says about an answer of the site.
FACTS = "HTTP status 200, type 'text/csv', 512 bytes received, length announced: '512'"


def prices(newest):
    """Only the prices of {fuel: (day, price)}."""
    return {fuel: price for fuel, (_, price) in newest.items()}


class LatestAveragesTests(unittest.TestCase):
    def test_azs24_utf8_bom(self):
        # Header and first A-95 row from AZS24 on 2026-12-19 (CC BY 4.0).
        sample = "\ufeff" + HEADER + "2026-09-05,a95,А-95,75.99,81.97,85.99,2869,36\n"
        day = date(2026, 9, 5)
        self.assertEqual(average.latest_averages(sample, day), {"a95": (day, 81.97)})
        self.assertEqual(average.latest_averages("\ufeff" + TWO_DAYS, TODAY),
                         average.latest_averages(TWO_DAYS, TODAY))

    def test_unexpected_markup(self):
        with self.assertRaisesRegex(average.PageError, "received markup"):
            average.latest_averages("\ufeff  <html>unavailable</html>", TODAY)

    def test_newest_day_of_each_fuel(self):
        newest = average.latest_averages(TWO_DAYS, TODAY)
        self.assertEqual(prices(newest), {"a95": 81.65, "dp": 91.10, "lpg": 42.90})
        self.assertEqual({day for day, _ in newest.values()}, {TODAY})

    def test_order_of_rows_does_not_matter(self):
        lines = TWO_DAYS.splitlines(keepends=True)
        shuffled = lines[:1] + lines[:0:-1]   # header first, rows reversed
        self.assertEqual(prices(average.latest_averages("".join(shuffled), TODAY)),
                         {"a95": 81.65, "dp": 91.10, "lpg": 42.90})

    def test_day_with_few_prices_waits(self):
        # Just after midnight the new day has only a few prices: the day
        # before is still taken for that fuel.
        text = TWO_DAYS + "2026-12-18,a95,А-95,79.00,79.50,80.00,12,3\n"
        newest = average.latest_averages(text, date(2026, 12, 18))
        self.assertEqual(newest["a95"], (TODAY, 81.65))

    def test_old_data_is_not_current(self):
        # The site stopped updating the file: three days old is too old.
        self.assertEqual(average.latest_averages(TWO_DAYS, date(2026, 12, 20)), {})
        self.assertEqual(prices(average.latest_averages(TWO_DAYS, date(2026, 12, 19))),
                         {"a95": 81.65, "dp": 91.10, "lpg": 42.90})

    def test_day_after_today_is_not_used(self):
        # A day later than today (UTC) cannot be complete: the day before
        # is taken, and a day far ahead is refused all the same.
        for ahead in ("2026-12-18", "2026-12-25"):
            text = TWO_DAYS + f"{ahead},a95,А-95,77.99,99.00,86.99,4000,48\n"
            self.assertEqual(average.latest_averages(text, TODAY)["a95"], (TODAY, 81.65))

    def test_bad_newer_price_does_not_hide_an_older_one(self):
        for bad in ("nan", "inf", "0.50", "999.00", "-81.00"):
            with self.subTest(price=bad):
                text = HEADER + "2026-12-16,gaz,Газ,38.90,42.60,47.99,3200,41\n" + \
                    f"2026-12-17,gaz,Газ,1,{bad},1,3300,41\n"
                self.assertEqual(average.latest_averages(text, TODAY),
                                 {"lpg": (date(2026, 12, 16), 42.60)})

    def test_broken_rows_are_skipped(self):
        text = HEADER + """\
2026-12-17,a95,А-95,77.99,,86.99,4180,48
2026-12-17,dp,ДП,85.99,91.10,96.99,many,47
not-a-date,gaz,Газ,38.90,42.90,47.99,3300,41
2026-12-17,gaz,Газ
2026-12-16,a95,А-95,77.99,81.40,86.99,4100,48
"""
        self.assertEqual(average.latest_averages(text, TODAY),
                         {"a95": (date(2026, 12, 16), 81.40)})

    def test_diagnostics_explain_rejections_without_changing_selection(self):
        text = HEADER + """\
2026-12-14,a95,А-95,77,81,86,7,1
2026-12-16,a95,А-95,77,81,86,100,8
2026-12-17,a95,А-95,77,81,86,3,1
2026-12-17,a95,А-95,77,81,86,6,1
2026-12-18,dp,ДП,85,91,96,200,12
2026-12-17,gaz,Газ,38,broken,47,3300,41
2026-12-17,metan,Метан,30,35,40,150,5
"""
        stats = average.new_diagnostics(text, TODAY)
        selected = average.latest_averages(text, TODAY, stats)
        self.assertEqual(selected, average.latest_averages(text, TODAY))
        self.assertEqual(selected, {"a95": (date(2026, 12, 16), 81.0)})
        self.assertEqual((stats["rows"], stats["other_fuel"], stats["invalid"]),
                         (7, 1, 1))
        self.assertEqual(stats["fuels"]["a95"], {
            "eligible": 1, "too_few": 3, "too_old": 1, "future": 0,
            "newest_valid_day": "2026-12-17", "newest_day_max_count": 6})
        self.assertEqual(stats["fuels"]["dp"]["future"], 1)
        self.assertEqual(stats["fuels"]["lpg"]["newest_valid_day"], None)
        self.assertEqual(len(stats["source_text_sha256"]), 64)
        self.assertNotEqual(stats["source_text_sha256"],
                            average.new_diagnostics(text + "\n", TODAY)["source_text_sha256"])

    def test_changed_layout_is_refused(self):
        with self.assertRaises(average.PageError):
            average.latest_averages("date,fuel,price\n2026-12-17,a95,81.65\n", TODAY)
        with self.assertRaises(average.PageError):
            average.latest_averages("", TODAY)


class ReadAverageTests(unittest.TestCase):
    def saved(self, text):
        """A saved copy of the CSV with this text; returns its path."""
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        path = Path(folder.name) / "tsiny-ukraina.csv"
        path.write_text(text, encoding="utf-8")
        return str(path)

    def test_prices_in_kopecks_with_the_time_of_the_data(self):
        self.assertEqual(average.read_average(self.saved(TWO_DAYS), TODAY),
                         {"t": DEC_17, "a95": 8165, "dp": 9110, "lpg": 4290})

    def test_same_day_read_again_keeps_its_time(self):
        # The site stops updating: reading the same day on the next two
        # days gives the same time, so the panel sees the numbers age.
        saved = self.saved(TWO_DAYS)
        times = {average.read_average(saved, day)["t"]
                 for day in (TODAY, date(2026, 12, 18), date(2026, 12, 19))}
        self.assertEqual(times, {DEC_17})
        self.assertLess(DEC_17, average.day_start(date(2026, 12, 19)) - 36 * 3600)

    def test_mixed_days_take_the_oldest(self):
        # Gas has no full day 17 yet: the record is as old as its oldest price.
        text = TWO_DAYS.replace("2026-12-17,gaz,Газ,38.90,42.90,47.99,3300",
                                "2026-12-17,gaz,Газ,38.90,42.90,47.99,30")
        self.assertEqual(average.read_average(self.saved(text), TODAY),
                         {"t": DEC_16, "a95": 8165, "dp": 9110, "lpg": 4260})

    def test_day_start(self):
        self.assertEqual(average.day_start(date(2026, 12, 16)), DEC_16)
        self.assertEqual(DEC_17 - DEC_16, 86400)

    def test_nothing_current_gives_none(self):
        self.assertIsNone(average.read_average(self.saved(TWO_DAYS), date(2027, 1, 1)))
        self.assertIsNone(average.read_average(self.saved("a,b\n1,2\n"), TODAY))

    def test_missing_file_gives_none(self):
        self.assertIsNone(average.read_average("/no/such/file.csv", TODAY))

    def test_site_is_not_read_when_robots_forbid(self):
        with mock.patch.object(average, "robots_allow", return_value=False), \
                mock.patch.object(average, "fetch") as fetch:
            self.assertIsNone(average.read_average(None, TODAY))
        fetch.assert_not_called()

    def test_site_is_read_when_robots_allow(self):
        with mock.patch.object(average, "robots_allow", return_value=True), \
                mock.patch.object(average, "fetch", return_value=(TWO_DAYS, FACTS)):
            self.assertEqual(average.read_average(None, TODAY)["a95"], 8165)

    def warning_for(self, text):
        """The line in the log when the site answers with this text."""
        lines = []
        sink = average.logger.add(lines.append, format="{message}", level="WARNING")
        self.addCleanup(average.logger.remove, sink)
        with mock.patch.object(average, "robots_allow", return_value=True), \
                mock.patch.object(average, "fetch", return_value=(text, FACTS)):
            self.assertIsNone(average.read_average(None, TODAY))
        self.assertEqual(len(lines), 1)
        return lines[0].rstrip("\n")

    def test_log_says_what_came_instead_of_the_file(self):
        for name, text, shown in (
                ("empty", "", "0 characters, title '', starts with ''"),
                ("refusal", "Too many requests", "starts with 'Too many requests'"),
                ("cut in the header", "date,fuel,fuel_na", "starts with 'date,fuel,fuel_na'"),
                ("HTML", "<html><title>Just a moment</title></html>",
                 "title 'Just a moment'"),
                ("one endless field", "x" * 200000, "200000 characters")):
            with self.subTest(answer=name):
                line = self.warning_for(text)
                self.assertTrue(line.startswith("average prices not read: "), line)
                self.assertIn(FACTS, line)
                self.assertIn(shown, line)

    def test_log_line_is_short_and_has_no_control_characters(self):
        line = self.warning_for("no\n::error::access\x1b[31m" + " {x} <red>" * 5000)
        self.assertLess(len(line), 700)
        self.assertTrue(line.isprintable())

    def test_log_of_a_file_without_current_prices(self):
        self.assertEqual(self.warning_for(HEADER),
                         f"no current average prices in the file ({FACTS})")

    def read_over_http(self, body, length, kind="text/csv"):
        """What read_average gives for this HTTP answer, and its warnings."""
        answer = mock.MagicMock(status=200, headers=Message())
        answer.headers["Content-Type"] = kind
        answer.headers["Content-Length"] = str(length)
        answer.__enter__.return_value = answer
        answer.read.return_value = body
        with mock.patch.object(average, "robots_allow", return_value=True), \
                mock.patch("urllib.request.urlopen", return_value=answer), \
                mock.patch.object(average.logger, "warning") as warning:
            return average.read_average(None, TODAY), str(warning.call_args_list)

    def test_cut_file_with_good_rows_is_refused(self):
        # Every row that came is good, but the newest day is lost: without
        # the check of the length the prices of 16 December would be taken.
        body = TWO_DAYS.encode()
        part = TWO_DAYS[:TWO_DAYS.index("2026-12-17")].encode()
        self.assertEqual(self.read_over_http(body, len(body))[0]["t"], DEC_17)
        self.assertEqual(self.read_over_http(part, len(part))[0]["t"], DEC_16)
        record, warnings = self.read_over_http(part, len(body))
        self.assertIsNone(record)
        self.assertIn("cut short", warnings)

    def test_unknown_encoding_is_refused(self):
        body = TWO_DAYS.encode()
        record, warnings = self.read_over_http(body, len(body), "text/csv; charset=no-such")
        self.assertIsNone(record)
        self.assertIn("unknown text encoding", warnings)

    def test_file_cut_in_its_last_row_gives_no_wrong_price(self):
        # The last row is lost with its number of prices: the day before is
        # taken for that fuel, never a part of a number.
        text = TWO_DAYS[:TWO_DAYS.index("42.90") + 4]
        self.assertEqual(average.latest_averages(text, TODAY)["lpg"],
                         (date(2026, 12, 16), 42.60))

    def test_record_time_is_not_later_than_now(self):
        record = average.read_average(self.saved(TWO_DAYS.replace("2026-12-1", "2026-11-1")),
                                      date(2026, 11, 17))
        self.assertLessEqual(record["t"], time.time())


class FileTests(unittest.TestCase):
    def run_main(self, *words):
        """Run the script with these command line words; returns the exit code."""
        with mock.patch.object(sys, "argv", ["fuel_average.py", *words]):
            return average.main()

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.out = self.folder / "fuel-average.json"

    def test_file_of_one_record_with_the_source(self):
        day = int(time.time()) - 5 * 3600
        with mock.patch.object(average, "read_average",
                               return_value={"t": day, "a95": 8165, "dp": 9110}):
            self.assertEqual(self.run_main("--out", str(self.out)), 0)
        data = json.loads(self.out.read_text(encoding="utf-8"))
        self.assertEqual(data["v"], 1)
        self.assertEqual(data["src"], "AZS24 (azs24.com.ua), CC BY 4.0")
        self.assertEqual(set(data["n"]), {"ua"})
        self.assertEqual(data["n"]["ua"], {"t": day, "a95": 8165, "dp": 9110})
        # The file has the time of collection, the record that of the data.
        self.assertGreater(data["t"], day)

    def test_previous_average_is_kept(self):
        previous = self.folder / "old.json"
        made = int(time.time()) - 3600
        previous.write_text(json.dumps({"v": 1, "t": made, "n": {
            "ua": {"t": made, "a95": 8100}}}), encoding="utf-8")
        with mock.patch.object(average, "read_average", return_value=None):
            self.assertEqual(self.run_main("--out", str(self.out),
                                           "--previous", str(previous)), 0)
        record = json.loads(self.out.read_text(encoding="utf-8"))["n"]["ua"]
        self.assertEqual(record, {"t": made, "a95": 8100})

    def test_kept_as_long_as_the_site_would_be_believed(self):
        # The last second at which the CSV of 17 December is still read is
        # also the last second at which its average is kept.
        for later, current in ((date(2026, 12, 19), True), (date(2026, 12, 20), False)):
            with self.subTest(day=later):
                newest = average.latest_averages(TWO_DAYS, later)
                self.assertEqual(bool(newest), current)
                now = average.day_start(later) + (86399 if current else 0)
                kept = average.merge_chains(["ua"], {}, {"ua": {"t": DEC_17, "a95": 8165}},
                                            now, average.AVERAGE_KEEP_HOURS * 3600)
                self.assertEqual(bool(kept), current)

    def test_nothing_read_writes_nothing(self):
        with mock.patch.object(average, "read_average", return_value=None):
            self.assertEqual(self.run_main("--out", str(self.out)), 1)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
