"""Tries the Home Assistant examples of the layouts "battery" and "cards".

The templates are read from docs/LOCAL_API.md and filled in as Home Assistant
does it, so the text in the documentation is what is tested. The panel's own
reader is tried on the same texts in tests/test_widget.cpp.

Needs: Python 3.8+, jinja2 (pip install jinja2), the template language of
Home Assistant.
"""
import json
import re
import unittest
from pathlib import Path

import jinja2

DOC = Path(__file__).resolve().parents[1] / "docs" / "LOCAL_API.md"
USUAL = {
    "sensor.station_battery": "92",
    "sensor.station_input": "410",
    "sensor.station_output": "145",
    "sensor.station_time_left": "380",
    "binary_sensor.station_mains": "on",
}


INVERTER = {
    "sensor.inverter_battery": "78",
    "sensor.inverter_pv_power": "2430.5",
    "sensor.inverter_load_power": "920",
    "binary_sensor.inverter_grid": "on",
}


def section(title="A UPS or a power station"):
    """The part of the documentation under the heading `title`."""
    text = DOC.read_text(encoding="utf-8")
    return text.split("### " + title)[1].split("\n### ")[0]


def filled(text, sensors):
    """The template in the documentation part `text` with these states."""
    template = re.search(r"```yaml\n(.*?)```", text, re.DOTALL).group(1)
    return jinja2.Environment().from_string(template).render(states=sensors.__getitem__)


def rendered(**changes):
    """The text Home Assistant sends when `changes` differ from USUAL.

    A name is given without its domain: station_mains="off".
    """
    sensors = {name: changes.get(name.split(".")[1], state)
               for name, state in USUAL.items()}
    return filled(section(), sensors)


def values(text):
    """The numbers of the screen in their order."""
    return [item["v"] for item in json.loads(text)["items"]]


class BatteryExample(unittest.TestCase):
    def test_mains_on_and_off(self):
        """The state comes from the sensor of the mains."""
        self.assertEqual(json.loads(rendered())["status"], "On mains")
        self.assertEqual(values(rendered()), [92, 410, 145, 380])
        off = rendered(station_mains="off")
        self.assertEqual(json.loads(off)["status"], "On battery")

    def test_zero_input_is_not_on_battery(self):
        """A full battery takes 0 W with the mains on."""
        text = rendered(station_input="0")
        self.assertEqual(json.loads(text)["status"], "On mains")
        self.assertEqual(values(text)[1], 0)

    def test_no_answer_is_not_zero(self):
        """Without an answer: the text shown in the documentation."""
        documented = [json.loads(block) for block in
                      re.findall(r"```\n(\{.*?)```", section(), re.DOTALL)]
        for state in ("unavailable", "unknown"):
            with self.subTest(state=state):
                text = rendered(**{name.split(".")[1]: state for name in USUAL})
                self.assertEqual(values(text), [None] * 4)
                self.assertEqual(json.loads(text)["status"], "State unknown")
                self.assertIn(json.loads(text), documented)

    def test_only_the_mains_sensor_is_lost(self):
        """The numbers stay, the state is not guessed from them."""
        text = rendered(station_mains="unavailable", station_input="0")
        self.assertEqual(json.loads(text)["status"], "State unknown")
        self.assertEqual(values(text), [92, 0, 145, 380])

    def test_fits_the_panel(self):
        """The panel takes at most 512 bytes."""
        for text in (rendered(), rendered(station_mains="unknown")):
            self.assertLessEqual(len(text.encode()), 512)


class InverterExample(unittest.TestCase):
    """The solar inverter on the layout "cards"."""

    def text(self, **changes):
        """The text sent when the states in `changes` differ from INVERTER."""
        sensors = {name: changes.get(name.split(".")[1], state)
                   for name, state in INVERTER.items()}
        return filled(section("Cards with large values"), sensors)

    def test_grid_on_and_off(self):
        """The grid is green when it is there and red when it is not."""
        self.assertEqual(values(self.text()), [78, 2430.5, 920, "on"])
        self.assertEqual(json.loads(self.text())["items"][3]["st"], "ok")
        off = json.loads(self.text(inverter_grid="off"))["items"][3]
        self.assertEqual((off["v"], off["st"]), ("off", "bad"))

    def test_no_answer_is_not_zero(self):
        """Without an answer every value is a dash and has no colour."""
        text = self.text(**{name.split(".")[1]: "unavailable" for name in INVERTER})
        self.assertEqual(values(text), [None] * 4)
        self.assertIsNone(json.loads(text)["items"][3]["st"])

    def test_fits_the_panel(self):
        """The panel takes at most 512 bytes."""
        self.assertLessEqual(len(self.text().encode()), 512)


if __name__ == "__main__":
    unittest.main()
