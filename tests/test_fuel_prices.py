"""Checks of the fuel price collector (tools/fuel_prices.py).

The pages here are short hand-made pieces in the layout of the real sites;
no site is read. Run: python3 tests/test_fuel_prices.py
"""
import http.client
import json
import sys
import tempfile
import unittest
import urllib.error
from email.message import Message
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import fuel_prices as fp

fp.logger.remove()   # the checks need no log lines

AUTOTRANS = ("<div>ЦІНИ НА ПАЛЬНЕ * 14.12.2026</div><b>EURO 95</b> <i>78.90</i>"
             "<b>EURO А-98</b> <i>85.90</i><b>EURO ДП</b> <i>92.90</i>"
             "<b>ГАЗ пропан бутан</b> <i>57.90</i>")
WOG = ("<li>ДП Євро5 <b>94.90</b></li><li>ДП Mustang+ <b>99.90</b></li>"
       "<li>95 Євро5-Е10 <b>81.90</b></li><li>95 Mustang Євро5-Е10 <b>84.90</b></li>"
       "<li>100 Mustang Євро5-Е0 <b>91.90</b></li><li>ГАЗ <b>59.90</b></li>"
       "<li>AdBlue <b>62.90</b></li>")
OKKO = ('<script>window.__NUXT__={bullets:{items:['
        '{__id:192,color:"#000",title:a,price:"99.90",fuel_code:"DP-PULLS"},'
        '{__id:191,color:"#111",title:b,price:"94.90",fuel_code:"DP"},'
        '{__id:194,color:"#222",title:c,price:"81.90",fuel_code:"A-95"},'
        '{__id:195,color:"#333",title:d,price:"59.90",fuel_code:"SPBT"}]}}</script>')


def pair(block, name, price):
    """One name and price pair in the layout of KLO or BVS."""
    if block == "klo":
        return ('<div class="general-price-item">'
                f'<div class="general-price-item__title">{name}</div>'
                f'<div class="general-price-item__value">{price} грн</div></div>')
    return ('<div class="front-fuel-wgt-new__header"><div class="front-fuel-wgt-new__icon">'
            f'<img src="x.png"></div><span class="front-fuel-wgt-new__name">{name}</span>'
            '</div><div class="front-fuel-wgt-new__content">'
            f'<span class="front-fuel-wgt-new__price">{price}</span><span>грн/л</span></div>')


KLO = "".join(pair("klo", name, price) for name, price in (
    ("F 100", "89,20"), ("Ventus 95", "81,40"), ("Euro 95", "79,70"),
    ("А-95", "75,20"), ("А-92", "73,30"), ("Ad Blue", "52,59"),
    ("Diesel Euro", "91,70"), ("Diesel Ventus", "95,70"), ("Газ", "58,40")))
BVS = "".join(pair("bvs", name, price) for name, price in (
    ("Газ", "57.90"), ("Метан", "43.99"), ("ДП", "93.90"), ("ДП PRO", "96.90"),
    ("А95", "79.90"), ("А95 PRO", "82.90"), ("A98", "85.90"), ("A95 ЕКО", "66.90")))
MARSHAL = json.dumps([{
    # An old list the site still carries: it must not be read.
    "mrs_products": [{"title": "A95", "price": "49,00 грн"}],
    "msr_products_items_items": [
        {"msr_products_items_title": title, "msr_products_items_price": price}
        for title, price in (("95 ЄВРО", "78,90 грн/л"), ("95 EVOX", "81,90"),
                             ("ДП EVOX", "96,90"), ("ДП ЄВРО", "93,90"),
                             ("LPG", "57,50"), ("100", "93,90"))],
}])

PAGES = {"autotrans": AUTOTRANS, "wog": WOG, "okko": OKKO, "klo": KLO,
         "bvs": BVS, "marshal": MARSHAL}
EXPECTED = {
    "autotrans": {"a95": 7890, "dp": 9290, "lpg": 5790},
    "wog": {"a95": 8190, "dp": 9490, "lpg": 5990},
    "okko": {"a95": 8190, "dp": 9490, "lpg": 5990},
    "klo": {"a95": 7970, "dp": 9170, "lpg": 5840},
    "bvs": {"a95": 7990, "dp": 9390, "lpg": 5790},
    "marshal": {"a95": 7890, "dp": 9390, "lpg": 5750},
}


def marshal_page(items):
    """A Marshal answer whose product list is `items` (any JSON value)."""
    return json.dumps([{"msr_products_items_items": items}])


def save_pages(folder, pages):
    """Write the pages as <chain>.html files into `folder`."""
    for name, body in pages.items():
        (Path(folder) / f"{name}.html").write_text(body, encoding="utf-8")


class ReaderTests(unittest.TestCase):
    """Each reader finds the three plain fuels and skips the branded ones."""

    def test_every_chain_has_a_page_here(self):
        self.assertEqual(sorted(fp.CHAINS), sorted(PAGES))

    def test_readers(self):
        for name, (_, reader) in fp.CHAINS.items():
            with self.subTest(chain=name):
                self.assertEqual(fp.kopecks(reader(PAGES[name])), EXPECTED[name])

    def test_fuel_names(self):
        for title, fuel in (("Euro 95", "a95"), ("А95", "a95"), ("ДП", "dp"),
                            ("Diesel Euro", "dp"), ("Газ", "lpg"), ("LPG", "lpg"),
                            ("А95 PRO", None), ("A98", None), ("А-92", None),
                            ("Метан", None), ("Ad Blue", None), ("F 100", None)):
            with self.subTest(title=title):
                self.assertEqual(fp.fuel_key(title), fuel)

    def test_wrong_prices_are_dropped(self):
        self.assertEqual(fp.kopecks({"a95": 0.5, "dp": 950.0, "lpg": 59.9}),
                         {"lpg": 5990})

    def test_page_without_prices(self):
        self.assertEqual(fp.parse_wog("<p>Сайт на обслуговуванні</p>"), {})
        with self.assertRaises(ValueError):
            fp.parse_marshal("<html>not JSON</html>")

    def test_marshal_product_list_kinds(self):
        # Only a real list is read; any other kind is a bad page.
        for items in (None, 42, "95 ЄВРО", {"title": "95 ЄВРО"}):
            with self.subTest(items=items):
                with self.assertRaises(fp.PageError):
                    fp.parse_marshal(marshal_page(items))
        self.assertEqual(fp.parse_marshal(marshal_page([])), {})
        self.assertEqual(fp.kopecks(fp.parse_marshal(MARSHAL)), EXPECTED["marshal"])

    def test_page_summary(self):
        page = ("<html><head><title> Just a\nmoment... </title><style>b{}</style>"
                "<script>var a = 1;</script></head>"
                "<body><p>Checking your browser</p></body></html>")
        summary = fp.page_summary(page)
        self.assertIn(f"{len(page)} characters", summary)
        self.assertIn("title 'Just a moment...'", summary)
        self.assertIn("starts with 'Just a moment... Checking your browser'", summary)
        self.assertNotIn("var a", summary)
        self.assertIn("title ''", fp.page_summary("no tags here"))

    def test_page_summary_looks_only_at_the_start(self):
        # The whole length is named, but the end of a long page is not read:
        # reading a long page of "<" to its end would take many minutes.
        page = " " * fp.SUMMARY_SCAN_CHARS + "<title>late</title>"
        self.assertEqual(fp.page_summary(page),
                         f"{len(page)} characters, title '', starts with ''")


class CollectTests(unittest.TestCase):
    """The whole file: fresh chains, kept chains and forgotten chains."""

    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        save_pages(self.folder.name, PAGES)

    def test_all_chains(self):
        chains, fresh = fp.collect(list(fp.CHAINS), self.folder.name, {}, 1000, 3600)
        self.assertEqual(fresh, len(PAGES))
        self.assertEqual(chains["klo"], {"t": 1000, **EXPECTED["klo"]})

    def test_failed_chain_keeps_recent_prices(self):
        (Path(self.folder.name) / "wog.html").write_text("no prices", encoding="utf-8")
        old = {"wog": {"t": 900, "a95": 8000}, "okko": {"t": 1, "a95": 1}}
        chains, fresh = fp.collect(["wog", "okko"], self.folder.name, old, 1000, 3600)
        self.assertEqual(fresh, 1)
        self.assertEqual(chains["wog"], {"t": 900, "a95": 8000})   # kept as it was
        self.assertEqual(chains["okko"]["t"], 1000)                # read again

    def test_broken_marshal_list_skips_only_marshal(self):
        # A broken list must not stop the round: the other chains are read
        # anew and Marshal keeps its kept prices with their old time.
        old = {"marshal": {"t": 900, "a95": 7800}}
        for items in (None, 42):
            with self.subTest(items=items):
                (Path(self.folder.name) / "marshal.html").write_text(
                    marshal_page(items), encoding="utf-8")
                chains, fresh = fp.collect(list(fp.CHAINS), self.folder.name,
                                           old, 1000, 3600)
                self.assertEqual(fresh, len(PAGES) - 1)
                self.assertEqual(chains["marshal"], {"t": 900, "a95": 7800})
                self.assertEqual(chains["wog"], {"t": 1000, **EXPECTED["wog"]})

    def test_failed_chain_loses_old_prices(self):
        (Path(self.folder.name) / "wog.html").unlink()
        old = {"wog": {"t": 100, "a95": 8000}}
        chains, fresh = fp.collect(["wog"], self.folder.name, old, 100 + 3600, 3600)
        self.assertEqual((chains, fresh), ({}, 0))

    def test_previous_file(self):
        path = Path(self.folder.name) / "old.json"
        path.write_text('{"v":1,"t":5,"n":{"wog":{"t":5,"a95":8000}}}', encoding="utf-8")
        self.assertEqual(fp.load_previous(path), {"wog": {"t": 5, "a95": 8000}})
        path.write_text('{"v":2,"n":{"wog":{}}}', encoding="utf-8")
        self.assertEqual(fp.load_previous(path), {})   # another format: not used
        path.write_text("broken", encoding="utf-8")
        self.assertEqual(fp.load_previous(path), {})
        self.assertEqual(fp.load_previous(None), {})

    def test_bad_previous_chain_is_dropped(self):
        # A broken kept chain must not stop the other chains.
        (Path(self.folder.name) / "wog.html").unlink()
        now, keep = 100000, 86400
        for taken in (None, "invalid", True, [5], -1, now + 1, now - keep):
            with self.subTest(t=taken):
                old = {"wog": {"t": taken, "a95": 8000}}
                chains, fresh = fp.collect(["wog", "okko"], self.folder.name,
                                           old, now, keep)
                self.assertNotIn("wog", chains)
                self.assertEqual(fresh, 1)   # okko is still read

    def test_kept_chain_is_cleaned(self):
        old = {"t": 90, "a95": 8000, "dp": 1, "lpg": "5990", "x": 7}
        self.assertEqual(fp.valid_cached_chain(old, 100, 3600), {"t": 90, "a95": 8000})
        self.assertIsNone(fp.valid_cached_chain({"t": 90, "dp": 1}, 100, 3600))
        self.assertIsNone(fp.valid_cached_chain("wog", 100, 3600))
        # Just less than keep_sec old: kept, at keep_sec: forgotten.
        self.assertIsNotNone(fp.valid_cached_chain({"t": 1, "a95": 8000}, 3600, 3600))
        self.assertIsNone(fp.valid_cached_chain({"t": 0, "a95": 8000}, 3600, 3600))


class MergeTests(unittest.TestCase):
    def test_newer_record_is_never_replaced(self):
        mine = {"wog": {"t": 900, "a95": 8000}}
        other = {"wog": {"t": 800, "a95": 7000}, "okko": {"t": 850, "a95": 8100}}
        merged = fp.merge_chains(["wog", "okko"], mine, other, 1000, 3600)
        self.assertEqual(merged, {"wog": {"t": 900, "a95": 8000},
                                  "okko": {"t": 850, "a95": 8100}})

    def test_newer_record_of_the_other_file_wins(self):
        mine = {"wog": {"t": 800, "a95": 7000}}
        other = {"wog": {"t": 900, "a95": 8000}}
        merged = fp.merge_chains(["wog"], mine, other, 1000, 3600)
        self.assertEqual(merged["wog"], {"t": 900, "a95": 8000})
        self.assertEqual(mine["wog"]["t"], 800)   # the input is not changed

    def test_unknown_chain_of_the_other_file_is_left_out(self):
        merged = fp.merge_chains(["wog"], {}, {"socar": {"t": 900, "a95": 8000}}, 1000, 3600)
        self.assertEqual(merged, {})

    def test_log_says_why_previous_prices_are_not_kept(self):
        now, keep = 1798072128, 86400   # 2026-12-24 00:28:48 UTC
        not_valid = "the record is not valid"
        for record, reason in (
                # The average of 23 December, read again after midnight UTC.
                ({"t": 1797984000, "a95": 7652},
                 "they are 24.5 hours old, the limit is 24 hours"),
                ({"t": now + 1, "a95": 7652}, not_valid),   # in the future
                ({"t": now}, not_valid),                    # no price
                ({"t": -10 ** 400}, not_valid),
                ("ua", not_valid)):
            with self.subTest(reason=reason, record=str(record)[:40]), \
                    mock.patch.object(fp.logger, "warning") as warning:
                self.assertEqual(fp.merge_chains(["ua"], {}, {"ua": record}, now, keep), {})
                self.assertEqual(warning.call_args.args[1:], ("ua", reason))

    def test_file_time_is_never_older_than_a_chain(self):
        # A chain from a computer whose clock runs ahead is not dropped by
        # the panel, because the file is at least as new as that chain.
        text = fp.file_text({"wog": {"t": 1005, "a95": 8000}}, 1000)
        self.assertEqual(json.loads(text)["t"], 1005)
        self.assertEqual(json.loads(fp.file_text({}, 1000))["t"], 1000)
        self.assertTrue(text.endswith("\n"))


class FakeAnswer:
    """A stand-in for the answer of urlopen, with a body and headers."""

    status = 200

    def __init__(self, body, length=None, kind=None):
        self.body = body
        self.headers = Message()
        if length is not None:
            self.headers["Content-Length"] = str(length)
        if kind is not None:
            self.headers["Content-Type"] = kind

    def __enter__(self):
        return self

    def __exit__(self, *details):
        return False

    def read(self, limit):
        return self.body[:limit]


class NetworkTests(unittest.TestCase):
    """robots.txt answers and too long pages; no site is read."""

    URL = "https://example.invalid/fuels"

    def robots_answer(self, code):
        """What robots_allow says when robots.txt answers `code`."""
        error = urllib.error.HTTPError(self.URL, code, "test", {}, None)
        with mock.patch.object(fp, "download", side_effect=error):
            return fp.robots_allow(self.URL)

    def test_robots_errors(self):
        for code, allowed in ((404, True), (410, True), (401, False), (403, False),
                              (429, False), (500, False), (503, False)):
            with self.subTest(code=code):
                self.assertEqual(self.robots_answer(code), allowed)

    def test_robots_rules(self):
        for rules, allowed in (("User-agent: *\nDisallow:", True),
                               ("User-agent: *\nDisallow: /fuels", False)):
            with self.subTest(rules=rules):
                with mock.patch.object(fp, "download", return_value=rules):
                    self.assertEqual(fp.robots_allow(self.URL), allowed)

    def test_robots_unreachable(self):
        with mock.patch.object(fp, "download", side_effect=OSError("timed out")):
            self.assertFalse(fp.robots_allow(self.URL))

    def test_denied_page_is_not_read(self):
        with mock.patch.object(fp, "robots_allow", return_value=False), \
                mock.patch.object(fp, "download") as download:
            self.assertIsNone(fp.read_chain("wog", None))
        download.assert_not_called()

    def test_long_answer_is_refused(self):
        for body, length in ((b"x" * 11, None), (b"x", 11)):
            with self.subTest(length=length):
                with mock.patch.object(fp.urllib.request, "urlopen",
                                       return_value=FakeAnswer(body, length)):
                    with self.assertRaises(fp.PageError):
                        fp.download(self.URL, limit=10)
        with mock.patch.object(fp.urllib.request, "urlopen",
                               return_value=FakeAnswer(b"x" * 10, 10)):
            self.assertEqual(fp.download(self.URL, limit=10), "x" * 10)

    def fetch(self, answer):
        """What fetch returns when the site gives this answer."""
        with mock.patch.object(fp.urllib.request, "urlopen", return_value=answer):
            return fp.fetch(self.URL)

    def test_facts_of_an_answer(self):
        text, facts = self.fetch(FakeAnswer("ціна".encode(), 8, "text/csv"))
        self.assertEqual(text, "ціна")
        self.assertEqual(facts, "HTTP status 200, type 'text/csv', 8 bytes received, "
                                "length announced: '8'")
        self.assertEqual(self.fetch(FakeAnswer(b""))[1],
                         "HTTP status 200, type 'none', 0 bytes received, "
                         "length announced: 'not given'")

    def test_facts_are_short_and_on_one_line(self):
        facts = self.fetch(FakeAnswer(b"", None, "a\x1b[31m" + "b" * 5000))[1]
        self.assertLess(len(facts), 250)
        self.assertTrue(facts.isprintable())

    def test_shorter_answer_than_announced_is_refused(self):
        with self.assertRaisesRegex(fp.PageError, "cut short .*3 bytes.*'4'"):
            self.fetch(FakeAnswer(b"abc", 4))
        # A length beside an answer in chunks is not used, as HTTP asks.
        answer = FakeAnswer(b"abc", 4)
        answer.headers["Transfer-Encoding"] = "chunked"
        self.assertEqual(self.fetch(answer)[0], "abc")

    def test_unknown_encoding_is_refused(self):
        with self.assertRaisesRegex(fp.PageError, "unknown text encoding .*no-such"):
            self.fetch(FakeAnswer(b"abc", 3, "text/csv; charset=no-such"))

    def test_broken_answer_is_a_page_error(self):
        # Without this a site that breaks off stops the whole collection.
        for error in (http.client.IncompleteRead(b"date,fuel"),
                      http.client.BadStatusLine("x" * 5000)):
            answer = FakeAnswer(b"")
            answer.read = mock.Mock(side_effect=error)
            with self.subTest(error=type(error).__name__), \
                    self.assertRaisesRegex(fp.PageError, "broken answer") as caught:
                self.fetch(answer)
            self.assertLess(len(str(caught.exception)), 250)


if __name__ == "__main__":
    unittest.main()
