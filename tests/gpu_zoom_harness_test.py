"""Exercise the strict zoom CMake harness without a game binary or GL."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path


HARNESS = Path(__file__).with_name("check_gpu_zoom.cmake")

TRACES = (
    'print("FF_SYNC tick=1 rng=15 checksum=-4", flush=True)\n'
    'print("STATETRACE 1 11 22", flush=True)\n'
    'print("FF_SYNC tick=2 rng=16 checksum=5", flush=True)\n'
    'print("STATETRACE 2 12 23", flush=True)\n'
)
COMPLETE = (
    'print("experimental native indexed GPU scene active")\n'
    'print("in sync to the end")\n'
    'zoom = next(a.split("=", 1)[1] for a in sys.argv if a.startswith("zoom="))\n'
    'if zoom != "100":\n'
    '    print(f"GPU zoom replay active percent={zoom} extent=480x300")\n'
)


@unittest.skipUnless(os.name == "posix", "requires executable script fixture")
class ZoomHarnessTest(unittest.TestCase):
    def run_harness(self, directory, body, shorten_timeout=False):
        fake = directory / "firefight"
        fake.write_text("#!/usr/bin/env python3\nimport sys\n" + body, encoding="utf-8")
        fake.chmod(0o755)
        script = HARNESS
        if shorten_timeout:
            # Exercise the actual timeout branch quickly without altering the
            # production replay budget or accepting partial simulation traces.
            source = HARNESS.read_text(encoding="utf-8")
            self.assertEqual(source.count("TIMEOUT 360)"), 1)
            script = directory / "short_timeout.cmake"
            script.write_text(source.replace("TIMEOUT 360)", "TIMEOUT 5)"), encoding="utf-8")
        return subprocess.run(
            ["cmake", f"-DFIREFIGHT={fake}", f"-DDATA={directory}",
             f"-DPREF={directory / 'replays'}", "-P", str(script)],
            capture_output=True, text=True, timeout=30,
        )

    def assert_progress(self, directory, count, last_sync, last_state, exit_text):
        report = (directory / "progress.txt").read_text(encoding="utf-8")
        self.assertIn(f"sync: count={count}; last={last_sync}\n", report)
        self.assertIn(f"state: count={count}; last={last_state}\n", report)
        self.assertIn(f"exit={exit_text}\n", report)
        return report

    def test_complete_matrix(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            result = self.run_harness(root, TRACES + COMPLETE)
            self.assertEqual(result.returncode, 0, result.stderr)
            for wide in (0, 1):
                for zoom in (100, 125, 150):
                    case = root / "replays" / f"wide{wide}_zoom{zoom}"
                    self.assert_progress(case, 2, "FF_SYNC tick=2 rng=16 checksum=5",
                                         "STATETRACE 2 12 23", "0")
                    self.assertTrue((case / "sync.trace").is_file())
                    self.assertTrue((case / "state.trace").is_file())

    def test_failure_without_traces(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            result = self.run_harness(root, 'sys.exit(7)\n')
            self.assertNotEqual(result.returncode, 0)
            self.assert_progress(root / "replays/wide0_zoom100", 0, "none", "none", "7")
            self.assertIn("sync: count=0; last=none", result.stderr)

    def test_partial_failure_retains_traces(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            result = self.run_harness(root, TRACES + 'sys.exit(9)\n')
            self.assertNotEqual(result.returncode, 0)
            self.assert_progress(root / "replays/wide0_zoom100", 2,
                                 "FF_SYNC tick=2 rng=16 checksum=5", "STATETRACE 2 12 23", "9")
            self.assertIn("sync: count=2", result.stderr)
            self.assertIn("state: count=2", result.stderr)

    def test_timeout_remains_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            result = self.run_harness(root, TRACES + COMPLETE + 'import time\ntime.sleep(20)\n',
                                      shorten_timeout=True)
            self.assertNotEqual(result.returncode, 0)
            self.assert_progress(root / "replays/wide0_zoom100", 2,
                                 "FF_SYNC tick=2 rng=16 checksum=5", "STATETRACE 2 12 23",
                                 "Process terminated due to timeout")
            self.assertIn("timeout", result.stderr)

    def test_changed_state_trace_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            body = TRACES.replace('"STATETRACE 2 12 23"',
                                  '"STATETRACE 2 12 24" if "zoom=125" in sys.argv else "STATETRACE 2 12 23"')
            result = self.run_harness(root, body + COMPLETE)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("Different state trace", result.stderr)
            self.assert_progress(root / "replays/wide0_zoom125", 2,
                                 "FF_SYNC tick=2 rng=16 checksum=5", "STATETRACE 2 12 24", "0")


if __name__ == "__main__":
    unittest.main()
