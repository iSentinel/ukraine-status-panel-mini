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
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import fuel_average as average

average.logger.remove()   # the checks need no log lines

HEADER = "date,fuel,fuel_name,min_uah,avg_uah,max_uah,prices_count,networks_count\n"
TODAY = date(2026, 12, 17)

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


class LatestAveragesTests(unittest.TestCase):
    def test_newest_day_of_each_fuel(self):
        self.assertEqual(average.latest_averages(TWO_DAYS, TODAY),
                         {"a95": 81.65, "dp": 91.10, "lpg": 42.90})

    def test_order_of_rows_does_not_matter(self):
        lines = TWO_DAYS.splitlines(keepends=True)
        shuffled = lines[:1] + lines[:0:-1]   # header first, rows reversed
        self.assertEqual(average.latest_averages("".join(shuffled), TODAY),
                         {"a95": 81.65, "dp": 91.10, "lpg": 42.90})

    def test_day_with_few_prices_waits(self):
        # Just after midnight the new day has only a few prices: the day
        # before is still taken for that fuel.
        text = TWO_DAYS + "2026-12-18,a95,А-95,79.00,79.50,80.00,12,3\n"
        self.assertEqual(average.latest_averages(text, date(2026, 12, 18))["a95"], 81.65)

    def test_old_data_is_not_current(self):
        # The site stopped updating the file: three days old is too old.
        self.assertEqual(average.latest_averages(TWO_DAYS, date(2026, 12, 20)), {})
        self.assertEqual(average.latest_averages(TWO_DAYS, date(2026, 12, 19)),
                         {"a95": 81.65, "dp": 91.10, "lpg": 42.90})

    def test_day_far_ahead_is_not_trusted(self):
        text = HEADER + "2026-12-25,a95,А-95,77.99,99.00,86.99,4000,48\n"
        self.assertEqual(average.latest_averages(text, TODAY), {})
        # One day ahead is normal: Kyiv is ahead of UTC after midnight.
        text = HEADER + "2026-12-18,a95,А-95,77.99,81.70,86.99,4000,48\n"
        self.assertEqual(average.latest_averages(text, TODAY), {"a95": 81.70})

    def test_broken_rows_are_skipped(self):
        text = HEADER + """\
2026-12-17,a95,А-95,77.99,,86.99,4180,48
2026-12-17,dp,ДП,85.99,91.10,96.99,many,47
not-a-date,gaz,Газ,38.90,42.90,47.99,3300,41
2026-12-17,gaz,Газ
2026-12-16,a95,А-95,77.99,81.40,86.99,4100,48
"""
        self.assertEqual(average.latest_averages(text, TODAY), {"a95": 81.40})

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

    def test_prices_in_kopecks(self):
        self.assertEqual(average.read_average(self.saved(TWO_DAYS), TODAY),
                         {"a95": 8165, "dp": 9110, "lpg": 4290})

    def test_price_that_cannot_be_real_is_dropped(self):
        text = HEADER + "2026-12-17,a95,А-95,1,8165.00,9,4180,48\n" + \
            "2026-12-17,dp,ДП,85.99,91.10,96.99,4120,47\n"
        self.assertEqual(average.read_average(self.saved(text), TODAY), {"dp": 9110})

    def test_nothing_current_gives_none(self):
        self.assertIsNone(average.read_average(self.saved(TWO_DAYS), date(2027, 1, 1)))
        self.assertIsNone(average.read_average(self.saved("a,b\n1,2\n"), TODAY))

    def test_missing_file_gives_none(self):
        self.assertIsNone(average.read_average("/no/such/file.csv", TODAY))

    def test_site_is_not_read_when_robots_forbid(self):
        with mock.patch.object(average, "robots_allow", return_value=False), \
                mock.patch.object(average, "download") as download:
            self.assertIsNone(average.read_average(None, TODAY))
        download.assert_not_called()

    def test_site_is_read_when_robots_allow(self):
        with mock.patch.object(average, "robots_allow", return_value=True), \
                mock.patch.object(average, "download", return_value=TWO_DAYS):
            self.assertEqual(average.read_average(None, TODAY)["a95"], 8165)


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
        with mock.patch.object(average, "read_average",
                               return_value={"a95": 8165, "dp": 9110}):
            self.assertEqual(self.run_main("--out", str(self.out)), 0)
        data = json.loads(self.out.read_text(encoding="utf-8"))
        self.assertEqual(data["v"], 1)
        self.assertEqual(data["src"], "AZS24 (azs24.com.ua), CC BY 4.0")
        self.assertEqual(set(data["n"]), {"ua"})
        self.assertEqual(data["n"]["ua"]["a95"], 8165)
        self.assertEqual(data["n"]["ua"]["t"], data["t"])

    def test_previous_average_is_kept_for_a_day(self):
        previous = self.folder / "old.json"
        made = int(time.time()) - 3600
        previous.write_text(json.dumps({"v": 1, "t": made, "n": {
            "ua": {"t": made, "a95": 8100}}}), encoding="utf-8")
        with mock.patch.object(average, "read_average", return_value=None):
            self.assertEqual(self.run_main("--out", str(self.out),
                                           "--previous", str(previous)), 0)
        record = json.loads(self.out.read_text(encoding="utf-8"))["n"]["ua"]
        self.assertEqual(record, {"t": made, "a95": 8100})

    def test_nothing_read_writes_nothing(self):
        with mock.patch.object(average, "read_average", return_value=None):
            self.assertEqual(self.run_main("--out", str(self.out)), 1)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
