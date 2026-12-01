import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from telemetry_replay import compare, validate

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

class TelemetryReplayProcessTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.output = self.root / "output"

    def run_replay(self, mode, timeout=10):
        exe = self.root / "fake_game"
        exe.write_text("#!" + sys.executable + "\n" + f"MODE={mode!r}\nBASE={BASE!r}\nTIMING={TIMING!r}\n" + """
import sys
import time
args = sys.argv[1:]
assert "--fast" in args and "gpu_native=1" in args
assert "simulation_state_trace=1" in args and "replay_sync_trace=1" in args
assert ("frame_trace=0" in args) != ("frame_trace=1" in args)
enabled = "frame_trace=1" in args
print("started", file=sys.stderr, flush=True)
if enabled and MODE == "timeout":
    print("partial replay", flush=True)
    time.sleep(60)
if enabled and MODE == "exit":
    print("failed replay", flush=True)
    sys.exit(7)
print(BASE.replace("2 7 8", "2 9 8") if enabled and MODE == "mismatch" else BASE, end="")
if enabled:
    print(TIMING, end="")
""")
        exe.chmod(0o755)
        compare(exe, self.root, self.output, timeout=timeout)

    def test_complete_comparison(self):
        self.run_replay("pass")
        for kind in ("sync", "state"):
            self.assertEqual((self.output / "trace0" / f"{kind}.trace").read_bytes(),
                             (self.output / "trace1" / f"{kind}.trace").read_bytes())
        self.assertIn("FRAMETRACE", (self.output / "trace1/stdout.log").read_text())
        self.assertNotIn("FRAMETRACE", (self.output / "trace0/stdout.log").read_text())

    def test_mismatch_rejected(self):
        with self.assertRaisesRegex(ValueError, "telemetry changed"):
            self.run_replay("mismatch")
        self.assertNotEqual((self.output / "trace0/state.trace").read_bytes(),
                            (self.output / "trace1/state.trace").read_bytes())

    def test_nonzero_exit_preserves_logs(self):
        with self.assertRaises(subprocess.CalledProcessError) as error:
            self.run_replay("exit")
        self.assertEqual(error.exception.returncode, 7)
        self.assertIn("failed replay", (self.output / "trace1/stdout.log").read_text())
        self.assertIn("started", (self.output / "trace1/stderr.log").read_text())
        self.assertFalse((self.output / "trace1/sync.trace").exists())

    def test_timeout_preserves_partial_logs(self):
        with self.assertRaises(subprocess.TimeoutExpired):
            self.run_replay("timeout", timeout=5)
        self.assertIn("partial replay", (self.output / "trace1/stdout.log").read_text())
        self.assertIn("started", (self.output / "trace1/stderr.log").read_text())
        self.assertFalse((self.output / "trace1/sync.trace").exists())
