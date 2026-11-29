"""Test browser trace validation without installing or launching Playwright."""
import unittest
from renderer_smoke import simulation_rows, compare_simulation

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

    def test_first_divergence(self):
        baseline = ["1 2 3", "2 4 5", "3 6 7"]
        for changed in ("2 9 5", "2 4 9"):
            with self.assertRaisesRegex(RuntimeError, "publication 2"):
                compare_simulation(baseline, [baseline[0], changed, baseline[2]])
        with self.assertRaisesRegex(RuntimeError, "lengths differ"):
            compare_simulation(baseline, baseline[:2])
        with self.assertRaisesRegex(RuntimeError, "insufficient"):
            compare_simulation([], [])

if __name__ == "__main__":
    unittest.main()
