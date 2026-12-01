"""Exercise timing failure isolation using the real CMake harness and fake replays."""
import json
import os
import pathlib
import subprocess
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).with_name("check_gpu_native.cmake")


@unittest.skipUnless(os.name == "posix", "mock executable requires POSIX")
class NativeTimingTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        self.pref = self.root / "prefs"
        self.game = self.root / "fake-replay"
        self.game.write_text(
            "#!/usr/bin/env python3\n"
            "import pathlib, sys\n"
            "root = pathlib.Path(__file__).parent\n"
            "backend = 'native' if 'gpu_native=1' in sys.argv else 'cpu'\n"
            "(root / (backend + '.args')).write_text('\\n'.join(sys.argv[1:]))\n"
            "print((root / (backend + '.log')).read_text(), end='')\n"
            "err = root / (backend + '.err')\n"
            "if err.exists(): print(err.read_text(), end='', file=sys.stderr)\n"
            "sys.exit(int((root / (backend + '.exit')).read_text()))\n"
        )
        self.game.chmod(0o755)

    def replay(self, backend, *, exit_code=0, frames=True, counters=True,
               transfer=True, readback=0, trace=""):
        lines = ["video: OpenGL mock", "in sync to the end"]
        if backend == "native":
            lines.append("experimental native indexed GPU scene active")
        if frames:
            lines.extend(f"FRAMETRACE {i} {i} 1 1 {0 if i == 1 else 10} 1 2 0 1"
                         for i in range(1, 63))
        if counters:
            lines.append("GPU performance: scene_draws=10 present_draws=20")
        if transfer:
            lines.append(f"GPU frame transfers: legacy=0 seed=0 readback={readback} uploaded=0 readpixels=0")
        lines.append(trace)
        (self.root / (backend + ".log")).write_text("\n".join(lines) + "\n")
        (self.root / (backend + ".exit")).write_text(str(exit_code))

    def run_harness(self, performance=True):
        return subprocess.run(
            ["cmake", f"-DFIREFIGHT={self.game}", f"-DDATA={self.root}",
             f"-DPREF={self.pref}", "-DDRAWABLE_W=1920", "-DDRAWABLE_H=1080",
             f"-DPERFORMANCE_ONLY={'ON' if performance else 'OFF'}", "-P", str(SCRIPT)],
            capture_output=True, text=True, timeout=30)

    def assert_failed_backends(self, result, cpu, native):
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Performance replay failed for: cpu;native", result.stderr)
        for backend, expected in (("cpu", cpu), ("native", native)):
            path = self.pref / backend
            self.assertTrue((path / "stdout.log").is_file())
            self.assertTrue((path / "exit-result.txt").is_file())
            self.assertIn(expected, (path / "validation-error.txt").read_text())

    def test_launch_failures_preserve_both_results(self):
        self.replay("cpu", exit_code=7)
        self.replay("native", exit_code=8)
        result = self.run_harness()
        self.assert_failed_backends(result, "cpu replay failed (7)", "native replay failed (8)")
        self.assertEqual((self.pref / "cpu/exit-result.txt").read_text().strip(), "7")
        self.assertEqual((self.pref / "native/exit-result.txt").read_text().strip(), "8")

    def test_parser_failure_does_not_skip_native(self):
        self.replay("cpu", frames=False)
        self.replay("native", counters=False)
        result = self.run_harness()
        self.assert_failed_backends(result, "no FRAMETRACE rows", "missing draw counters")
        report = json.loads((self.pref / "native/timing.json").read_text())
        self.assertEqual(report["missions"][0]["frames"], 2)

    def test_stderr_trace_and_split_trace(self):
        for backend in ("cpu", "native"):
            self.replay(backend, counters=False)
        path = self.root / "cpu.log"
        rows = path.read_text().splitlines(keepends=True)
        frames = [row for row in rows if row.startswith("FRAMETRACE ")]
        path.write_text("".join(row for row in rows if not row.startswith("FRAMETRACE ")))
        (self.root / "cpu.err").write_text("".join(frames))
        (self.root / "native.err").write_text("".join(frames))
        result = self.run_harness()
        self.assert_failed_backends(result, "missing draw counters", "FRAMETRACE spans both output streams")
        report = json.loads((self.pref / "cpu/timing.json").read_text())
        self.assertEqual(report["missions"][0]["frames"], 2)

    def test_a09_and_transfer_requirements_remain_strict(self):
        # Contiguous synthetic ticks are deliberately not the historical A09 data.
        trace = "\n".join(f"FF_SYNC tick={i} rng=0 checksum=0\nSTATETRACE {i} 0 0"
                          for i in range(1, 4279))
        self.replay("cpu", trace=trace)
        self.replay("native", readback=1, trace=trace)
        result = self.run_harness()
        self.assert_failed_backends(result, "replay differs from A09", "Unexpected transfer during timing")
        self.assertTrue((self.pref / "cpu/sync-trace.txt").is_file())
        self.assertTrue((self.pref / "native/performance.txt").is_file())

    def test_noncontiguous_traces_preserve_both_failures(self):
        self.replay("cpu", trace="FF_SYNC tick=1 rng=0 checksum=0\nFF_SYNC tick=3 rng=0 checksum=0")
        trace = "\n".join(f"FF_SYNC tick={i} rng=0 checksum=0\nSTATETRACE {i+1} 0 0"
                          for i in range(1, 4279))
        self.replay("native", trace=trace)
        result = self.run_harness()
        self.assert_failed_backends(result, "non-contiguous trace at 2", "non-contiguous state trace at 1")

    def test_correctness_replay_still_fails_immediately(self):
        self.replay("cpu", exit_code=7)
        self.replay("native")
        result = self.run_harness(performance=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("cpu replay failed (7)", result.stderr)
        self.assertFalse((self.pref / "native").exists())

    def test_configuration_geometry_probe(self):
        result = subprocess.run(
            ["cmake", "-DCONFIGURATION_ONLY=ON", "-DSMOOTH_MODE=2",
             "-DDRAWABLE_W=1920", "-DDRAWABLE_H=1080", "-P", str(SCRIPT)],
            capture_output=True, text=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("Native backend configuration and geometry probe passed", result.stdout)

    def test_performance_replay_disables_captures_for_both_backends(self):
        trace = "\n".join(
            f"FF_SYNC tick={i} rng=0 checksum=0\nSTATETRACE {i} 0 0"
            for i in range(1, 4279)
        )
        self.replay("cpu", trace=trace)
        self.replay("native", trace=trace)
        result = self.run_harness()
        # These synthetic rows intentionally do not match A09; both launches must
        # still reach the replay validator so their timing arguments are observable.
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Performance replay failed for: cpu;native", result.stderr)
        self.assertIn("replay differs from A09", result.stderr)
        for backend in ("cpu", "native"):
            args = (self.root / f"{backend}.args").read_text().splitlines()
            self.assertNotIn("--shot-every", args)
            self.assertFalse(any(arg.startswith("shot_downscale=") for arg in args))
            config = (self.pref / backend / "configuration.txt").read_text()
            self.assertIn("shot_every=0\n", config)
            self.assertIn("shot_downscale=0\n", config)


if __name__ == "__main__":
    unittest.main()
