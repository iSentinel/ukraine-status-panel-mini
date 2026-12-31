"""Bad connections for the made-up panel (tools/mock_panel.py).

A real panel sometimes answers late, stops in the middle of an answer or
does not answer at all. This module does the same on purpose, so that the
settings page can be tried on a bad connection without a panel.

Only the answers of /api/ are spoiled. The page itself always opens.

    good     every answer is whole and comes at once
    slow     the answer comes after 3 seconds (the panel is busy)
    late     the answer comes after 12 seconds, when the page has given up
    silent   the panel takes the request and never answers
    cut      the answer stops in the middle
    close    the connection is closed without an answer
    error    the panel refuses with 503
"""

import re
import threading
import time

MODES = ("good", "slow", "late", "silent", "cut", "close", "error")
# Seconds before the answer. The page waits 8 seconds for the status. After
# "silent" the connection is closed, so none is left open for good.
WAIT_SEC = {"slow": 3, "late": 12, "silent": 60}
# "cut" or "cut 3": the name, and one answer in how many is spoiled.
ORDER = re.compile(r"(\w+)(?: ([1-9]\d{0,3}))?")


class LinkFaults:
    """Says which answers are spoiled, and how."""

    def __init__(self):
        self.mode = "good"
        self.every = 1
        self._seen = 0
        self._lock = threading.Lock()   # the server runs one thread per request

    def set(self, text):
        """Take an order such as "cut" or "cut 3"; ValueError when it is wrong."""
        match = ORDER.fullmatch(text.strip())
        if not match or match[1] not in MODES:
            raise ValueError("use one of: " + ", ".join(MODES)
                             + ", and after a space one answer in how many (1 to 9999)")
        with self._lock:
            self.mode, self.every, self._seen = match[1], int(match[2] or 1), 0

    def next(self):
        """Wait as long as the fault asks, then give the mode of this answer."""
        with self._lock:
            self._seen += 1
            mode = self.mode if self._seen % self.every == 0 else "good"
        time.sleep(WAIT_SEC.get(mode, 0))
        return mode
