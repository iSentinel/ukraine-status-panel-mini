"""Exercise read-only downgrade compatibility without a device."""
import itertools
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_crypto_downgrade import compatibility


def config(mask):
    """Construct synthetic settings with a private field that must not escape."""
    return {"clock": {"miniCurrency": {"source": 2, "list": 6, "crypto": mask}},
            "password": "PRIVATE"}


class DowngradeTest(unittest.TestCase):
    def test_all_selections(self):
        count = 0
        for n in (1, 2, 3):
            for selection in itertools.combinations(range(24), n):
                mask = sum(1 << i for i in selection)
                data = config(mask)
                result = compatibility(data)
                self.assertEqual(result["compatible"], mask <= 7)
                self.assertEqual(result["legacy_mask"], (mask & 7) or 7)
                self.assertEqual(data, config(mask))
                self.assertNotIn("PRIVATE", str(result))
                count += 1
        self.assertEqual(count, 2324)

    def test_invalid(self):
        for mask in (0, 15, 1 << 24, -1, True, "7", None):
            with self.subTest(mask=mask), self.assertRaises(ValueError):
                compatibility(config(mask))

    def test_missing_legacy_setting(self):
        data = config(7)
        del data["clock"]["miniCurrency"]["crypto"]
        self.assertTrue(compatibility(data)["compatible"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
