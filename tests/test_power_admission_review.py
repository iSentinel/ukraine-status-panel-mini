"""Exercise strict RC7 receipt classification without a live device."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from review_power_admission import review, FIELDS, VERSION
from image_target import expected


def status(variant="esp8266", **updates):
    """Synthetic receipt for a passed pre-trust gate and failed post gate."""
    receipt = dict(stage="post-trust", preFree=31000, preBlock=20000,
                   preNeed=29012, blockNeed=6400, postFree=26000,
                   postBlock=12000, postNeed=26964, roots=4)
    receipt.update(updates)
    return dict(fw="USP Mini", version=VERSION, variant=variant,
                imageTarget=expected(variant), miniPowerEnabled=True,
                miniPowerAllocated=True, miniPowerTlsAdmission=receipt,
                ssid="PRIVATE", password="PRIVATE")


class ReviewTests(unittest.TestCase):
    def test_post_deficit(self):
        result = review(status(), "esp8266")
        self.assertEqual(result["classification"], "POST_TRUST_RESOURCE")
        self.assertEqual(result["post_deficit"]["heap_bytes"], 964)
        self.assertIsNone(result["attempt_count"])
        self.assertFalse(result["hardware_qualified"])
        self.assertNotIn("PRIVATE", str(result))

    def test_fragmentation(self):
        result = review(status(postFree=28000, postBlock=6000), "esp8266")
        self.assertEqual(result["post_deficit"], dict(heap_bytes=0, block_bytes=400))

    def test_pre_gate_and_empty(self):
        data = status(stage="pre-trust", preFree=28000, postFree=0,
                      postBlock=0, postNeed=0, roots=0)
        self.assertEqual(review(data, "esp8266")["classification"], "PRE_TRUST_RESOURCE")
        self.assertEqual(review(status(stage="trust-empty", roots=0),
                                "esp8266")["classification"], "TRUST_EMPTY")

    def test_initial_and_admitted(self):
        data = status(stage="not-attempted", **dict.fromkeys(FIELDS, 0))
        self.assertEqual(review(data, "esp8266")["classification"], "NOT_ATTEMPTED")
        data = status(stage="admitted", postFree=28000)
        self.assertEqual(review(data, "esp8266")["classification"], "ADMITTED")
        data = status("c2-noshelly", stage="admitted", preFree=180000,
                      preBlock=100000, preNeed=61812, blockNeed=17000,
                      postFree=0, postBlock=0, postNeed=0, roots=0)
        self.assertEqual(review(data, "c2-noshelly")["classification"], "ADMITTED")

    def test_rc8_compact_and_full(self):
        data = status(stage="admitted", postFree=29000, roots=2, profile="ye1-x2")
        data["version"] = "0.6.0-rc8"
        result = review(data, "esp8266", "0.6.0-rc8")
        self.assertEqual(result["classification"], "ADMITTED")
        self.assertEqual(result["receipt"]["profile"], "ye1-x2")
        with self.assertRaises(ValueError):
            review(data, "esp8266")
        data["miniPowerTlsAdmission"]["roots"] = 4
        with self.assertRaises(ValueError):
            review(data, "esp8266", "0.6.0-rc8")
        data["miniPowerTlsAdmission"]["profile"] = "full"
        self.assertEqual(review(data, "esp8266", "0.6.0-rc8")["classification"],
                         "ADMITTED")

    def test_rc9_explicit_identity(self):
        data = status(stage="admitted", postFree=29000, roots=2, profile="ye1-x2")
        data["version"] = "0.6.0-rc9"
        result = review(data, "esp8266", "0.6.0-rc9")
        self.assertEqual(result["classification"], "ADMITTED")
        with self.assertRaises(ValueError):
            review(data, "esp8266", "0.6.0-rc8")

    def test_reject_invalid(self):
        for edits in (dict(preNeed=1), dict(roots=5), dict(postFree=True),
                      dict(postBlock=50000), dict(stage="admitted"),
                      dict(preFree=28000), dict(postNeed=0), dict(roots=2)):
            with self.subTest(edits=edits), self.assertRaises(ValueError):
                review(status(**edits), "esp8266")
        with self.assertRaises(ValueError):
            review(dict(status(), version="0.6.0-rc4"), "esp8266")


if __name__ == "__main__":
    unittest.main(verbosity=2)
