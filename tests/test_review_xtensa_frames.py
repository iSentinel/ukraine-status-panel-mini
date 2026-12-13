"""Host tests for conservative Xtensa prologue decoding."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from review_xtensa_frames import frame, scan


class FrameTests(unittest.TestCase):
    def test_direct(self):
        self.assertEqual(frame(["addi a1, a1, -128"]), 128)

    def test_large(self):
        self.assertEqual(frame(["movi a9, 0x230", "sub a1, a1, a9"]), 560)
        self.assertEqual(frame(["movi a9, -272", "add a1, a1, a9"]), 272)

    def test_unknown(self):
        self.assertIsNone(frame(["movi a9, 0x230", "callx0 a0", "sub a1, a1, a9"]))
        self.assertIsNone(frame(["addi a1, a1, 16"]))

    def test_scan(self):
        lines = ["40211974 <uspmini::MiniClient::serviceShelly()>:",
                 "40211974:\t30a292 \tmovi\ta9, 0x230",
                 "40211977:\tc01190 \tsub\ta1, a1, a9"]
        self.assertEqual(scan(lines)[0]["frame_bytes"], 560)


if __name__ == "__main__":
    unittest.main(verbosity=2)
