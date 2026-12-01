"""Run the real cadence validator against controlled replay output."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

VALIDATOR = Path(__file__).with_name("check_gpu_simulation_cadence.cmake").resolve()
CADENCES = ("1", "2", "3", "10", "0", "-1")
FAKE_GAME = r'''
import os
import sys
args = sys.argv[1:]
assert "--headless" in args and "--fast" in args
assert args[args.index("--renderer") + 1] == "cpu"
assert "replay_sync_trace=1" in args and "simulation_state_trace=1" in args
cadence = next(a.split("=")[1] for a in args if a.startswith("mission_render_every="))
requested = os.environ.get("CADENCE_FIXTURE_DEFECT", "")
defect = requested if cadence == "2" or requested == "state_tail_all" else ""
for tick in (1, 2, 3):
    if (defect == "missing" and tick == 2) or (defect == "tail" and tick == 3):
        continue
    t = 1 if defect == "duplicate" and tick == 2 else tick
    rng = 100 + tick + (defect == "rng" and tick == 2)
    checksum = -200 - tick - (defect == "checksum" and tick == 2)
    state = 300 + tick + (defect == "state" and tick == 2)
    print(f"FF_SYNC tick={t} rng={rng} checksum={checksum}")
    if not (defect == "state_tail_all" and tick == 3):
        print(f"STATETRACE {t} {rng} {state}")
if defect == "renderer":
    print("video: OpenGL active", file=sys.stderr)
if defect != "unsynced":
    print("in sync to the end")
if defect == "exit":
    sys.exit(7)
'''


class CadenceValidatorTest(unittest.TestCase):
    def run_validator(self, defect="", demo="fixture"):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            game = root / "fake_game.py"
            game.write_text(FAKE_GAME)
            pref = root / "output"
            result = subprocess.run(
                ["cmake", "-DEMULATOR=" + sys.executable,
                 "-DFIREFIGHT=" + str(game), "-DDATA=" + str(root),
                 "-DPREF=" + str(pref), "-DDEMO=" + demo,
                 "-P", str(VALIDATOR)],
                env={**os.environ, "CADENCE_FIXTURE_DEFECT": defect},
                text=True, capture_output=True, timeout=30,
            )
            traces = {
                (cadence, kind): (pref / cadence / (kind + ".trace")).read_text()
                for cadence in CADENCES for kind in ("sync", "state")
                if (pref / cadence / (kind + ".trace")).exists()
            }
        return result, traces

    def test_identical_traces(self):
        result, traces = self.run_validator()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(traces), 12)
        for cadence in CADENCES:
            for kind in ("sync", "state"):
                self.assertEqual(traces[cadence, kind], traces["1", kind])
                self.assertEqual(len(traces[cadence, kind].splitlines()), 3)

    def test_rejects_mutations(self):
        for defect, diagnostic in (
            ("missing", "sync: discontinuity at cadence 2"),
            ("duplicate", "sync: discontinuity at cadence 2"),
            ("tail", "first divergent row/tick 3"),
            ("state_tail_all", "sync/state tick counts differ at cadence 1"),
            ("rng", "first divergent row/tick 2"),
            ("checksum", "sync: trace differs at cadence 2"),
            ("state", "state: trace differs at cadence 2"),
            ("renderer", "Headless replay activated a graphical renderer"),
            ("unsynced", "demo failed at cadence 2"),
            ("exit", "demo failed at cadence 2"),
        ):
            with self.subTest(defect=defect):
                result, _ = self.run_validator(defect)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic, result.stderr)

    def test_first_difference_values(self):
        result, _ = self.run_validator("checksum")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("first divergent row/tick 2", result.stderr)
        self.assertIn("checksum=-202", result.stderr)
        self.assertIn("checksum=-203", result.stderr)

    def test_capture_sequence_contract(self):
        helper = VALIDATOR.with_name("replay_validation.cmake")
        for names, valid in (
            ("frame_000060.idx;frame_000120.idx;frame_000180.idx", True),
            ("frame_000060.idx;frame_000180.idx", False),
            ("frame_000061.idx;frame_000121.idx", False),
        ):
            with self.subTest(names=names), tempfile.TemporaryDirectory() as tmp:
                script = Path(tmp) / "check.cmake"
                script.write_text(
                    f'include("{helper.as_posix()}")\n'
                    f'check_replay_capture_sequence("{names}" "fixture")\n'
                )
                result = subprocess.run(["cmake", "-P", str(script)],
                                        text=True, capture_output=True, timeout=10)
                self.assertEqual(result.returncode == 0, valid, result.stderr)

    def test_reference_not_replaced_by_synthetic_trace(self):
        result, _ = self.run_validator(demo="level1")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("sync: headless level1 differs from A09", result.stderr)


if __name__ == "__main__":
    unittest.main()
