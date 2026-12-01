import unittest
from telemetry_replay import validate

BASE = ("experimental native indexed GPU scene active\n"
        "FF_SYNC tick=1 rng=1 checksum=2\nFF_SYNC tick=2 rng=3 checksum=4\n"
        "STATETRACE 1 5 6\nSTATETRACE 2 7 8\nin sync to the end\n")
TIMING = "FRAMETRACE 1 1 1 1 0 2 3 4 5\nFRAMETRACE 2 2 1 1 10 2 3 4 5\n"

class TelemetryReplayTest(unittest.TestCase):
    def test_matching(self):
        self.assertEqual(validate(BASE, "", 0), validate(BASE + TIMING, "", 1))

    def test_changed_state(self):
        self.assertNotEqual(validate(BASE, "", 0),
                            validate(BASE.replace("2 7 8", "2 9 8") + TIMING, "", 1))

    def test_reject(self):
        for log, enabled in ((BASE, 1), (BASE + TIMING, 0),
                             (BASE.replace("tick=2", "tick=3"), 0),
                             (BASE.replace("STATETRACE 2", "STATETRACE 3"), 0),
                             (BASE.replace("in sync to the end", ""), 0),
                             (BASE + "using the SDL renderer", 0),
                             (BASE.replace("experimental native indexed GPU scene active", ""), 0),
                             (BASE + TIMING.replace("10 2 3 4 5", "-1 2 3 4 5"), 1)):
            with self.subTest(log=log, enabled=enabled), self.assertRaises(ValueError):
                validate(log, "", enabled)
