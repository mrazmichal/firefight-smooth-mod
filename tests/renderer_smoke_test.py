"""Test browser trace validation without installing or launching Playwright."""
import unittest
from renderer_smoke import simulation_rows, compare_simulation, restart_completed

class SimulationTraceTests(unittest.TestCase):
    def test_valid(self):
        rows = simulation_rows("noise\nlog: SIMTRACE 1 -25 18\nSIMTRACE 2 42 19\n")
        self.assertEqual(rows, ["1 -25 18", "2 42 19"])
        compare_simulation(rows, rows[:])
        self.assertEqual(simulation_rows("SIMTRACE 1  5 6\nSIMTRACE 2\t7 8"), ["1 5 6", "2 7 8"])

    def test_reject_incomplete_or_corrupt(self):
        for log in ("", "SIMTRACE 1 2 3",
                    "SIMTRACE 1 2 3\nSIMTRACE 3 4 5",
                    "SIMTRACE 1 2 3\nSIMTRACE 1 4 5",
                    "SIMTRACE 2 2 3\nSIMTRACE 1 4 5",
                    "SIMTRACE 1 2 3\nSIMTRACE 2 4 5junk",
                    "SIMTRACE 1 2 3\nSIMTRACE 2 4 5\nSIMTRACE 3 invalid"):
            with self.subTest(log=log), self.assertRaises(RuntimeError):
                simulation_rows(log)

    def test_state_trace(self):
        log = "SIMTRACE 1 2 3\nSTATETRACE 1 4294967295 0\nSTATETRACE 2 123 4"
        self.assertEqual(simulation_rows(log, "STATETRACE"), ["1 4294967295 0", "2 123 4"])
        for bad in ("-1 4", "4294967296 4", "123 -1", "123 4294967296"):
            with self.assertRaises(RuntimeError):
                simulation_rows("STATETRACE 1 123 4\nSTATETRACE 2 " + bad, "STATETRACE")
        with self.assertRaises(RuntimeError):
            simulation_rows(log + "\nSTATETRACE", "STATETRACE")
        with self.assertRaises(RuntimeError):
            simulation_rows(log.replace("STATETRACE 2", "STATETRACE 3"), "STATETRACE")

    def test_first_divergence(self):
        baseline = ["1 2 3", "2 4 5", "3 6 7"]
        for changed in ("2 9 5", "2 4 9"):
            with self.assertRaisesRegex(RuntimeError, "publication 2"):
                compare_simulation(baseline, [baseline[0], changed, baseline[2]])
        with self.assertRaisesRegex(RuntimeError, "lengths differ"):
            compare_simulation(baseline, baseline[:2])
        with self.assertRaisesRegex(RuntimeError, "insufficient"):
            compare_simulation([], [])

class RestartTraceTests(unittest.TestCase):
    def test_ordered_transaction(self):
        fade = "RESTARTTRACE fade-start 100 reason 2"
        begin = "RESTARTTRACE begin 110 reason 2"
        restored = "RESTARTTRACE restored 110"
        present = "RESTARTTRACE gameplay-present 130"
        self.assertTrue(restart_completed([fade, begin, restored, present], 2))
        for log, reason in (
            ([begin, restored, present], 2),
            ([fade, begin, present, restored], 2),
            ([fade, begin, restored, present], 1),
            ([fade, begin.replace("reason 2", "reason 20"), restored, present], 2),
            ([fade, begin, restored, fade, present], 2),
            ([fade, begin, begin, restored, present], 2),
            ([fade, begin, restored], 2),
        ):
            with self.subTest(log=log, reason=reason):
                self.assertFalse(restart_completed(log, reason))

if __name__ == "__main__":
    unittest.main()
