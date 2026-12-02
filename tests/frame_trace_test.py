import unittest
from frame_trace import parse, summarize, stats

class FrameTraceTests(unittest.TestCase):
    def test_known_intervals(self):
        rows = parse("prefix FRAMETRACE 1 2 1 1 0 2 3 4 5\n"
                     "FRAMETRACE 2 2 0 0.5 10 0 3 4 5\n"
                     "FRAMETRACE 3 4 2 1 30 4 3 4 5")
        report = summarize(rows[0], refresh_hz=100)
        self.assertEqual(report["fps"], 50)
        self.assertEqual(report["timings"]["interval_ms"]["median"], 20)
        self.assertEqual(report["timings"]["interval_ms"]["p95"], 30)
        self.assertEqual(report["estimated_missed_refreshes"], 2)
        self.assertEqual(report["catchup_frames"], 1)
        self.assertEqual(report["interpolated_frames"], 1)
        self.assertEqual(summarize(rows[0], warmup=2)["fps"], 100/3)

    def test_invalid(self):
        for s in ("", "FRAMETRACE 2 0 0 1 0 0 0 0 0",
                  "FRAMETRACE 1 0 0 nan 0 0 0 0 0",
                  "FRAMETRACE 1 0 0 1 0 -1 0 0 0",
                  "FRAMETRACE 1 0 0 1 10 0 0 0 0"):
            with self.assertRaises(ValueError):
                parse(s)
        with self.assertRaises(ValueError):
            summarize(parse("FRAMETRACE 1 0 0 1 0 0 0 0 0")[0])

    def test_missions(self):
        row = "FRAMETRACE 1 0 0 1 0 0 0 0 0"
        self.assertEqual(len(parse(row+"\n"+row)), 2)
        self.assertEqual(stats(range(1, 101))["p99"], 99)

    def test_truncated_marker_after_valid_frames(self):
        valid = ("FRAMETRACE 1 2 1 1 0 2 3 4 5\n"
                 "FRAMETRACE 2 2 0 0.5 10 0 3 4 5")
        self.assertEqual(summarize(parse(valid)[0])["fps"], 100)
        for suffix in ("FRAMETRACE", "prefix FRAMETRACE",
                       "FRAMETRACE ", "FRAMETRACE 3 2"):
            with self.subTest(suffix=suffix):
                with self.assertRaisesRegex(ValueError, "invalid FRAMETRACE row"):
                    parse(valid + "\n" + suffix)

    def test_error_locations(self):
        valid = "FRAMETRACE 1 2 1 1 0 2 3 4 5"
        cases = (
            ("FRAMETRACE", "invalid FRAMETRACE row"),
            ("FRAMETRACE 2 x 0 1 10 0 0 0 0", "invalid FRAMETRACE number"),
            ("FRAMETRACE 2 2 0 nan 10 0 0 0 0", "invalid FRAMETRACE values"),
            ("FRAMETRACE 3 2 0 1 10 0 0 0 0", "missing or duplicate frame sequence"),
            ("FRAMETRACE 1 2 0 1 10 0 0 0 0", "first interval must be zero"),
        )
        for row, reason in cases:
            with self.subTest(row=row):
                with self.assertRaisesRegex(ValueError, "line 4: " + reason):
                    parse("startup\n" + valid + "\nother log\n" + row)

if __name__ == "__main__":
    unittest.main()
