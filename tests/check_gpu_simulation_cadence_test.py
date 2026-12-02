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


# Keep these fixtures in the existing standalone replay-validation job, avoiding
# changes to the shared workflow while other acceptance agents are using it.
GPU_VALIDATOR = VALIDATOR.with_name("check_gpu_demo.cmake")
GPU_FAKE_GAME = r'''
import os
import sys
import struct
from pathlib import Path
args = sys.argv[1:]
assert "--fast" in args and "shot_indices=1" in args
assert "replay_capture_summary=1" in args
assert args[args.index("--shot-every") + 1] == "60"
pref = Path(args[args.index("--pref") + 1])
gpu = "gpu_indexed=1" in args
defect = os.environ.get("GPU_FIXTURE_DEFECT", "")
demo = args[args.index("--demo") + 1]
for tick in range(1, 4279 if demo == "level1" else 4):
    if gpu and ((defect == "missing" and tick == 2) or
                (defect == "tail" and tick == 3)):
        continue
    t = 1 if gpu and defect == "duplicate" and tick == 2 else tick
    checksum = -200 - tick - (gpu and defect == "checksum" and tick == 2)
    print(f"FF_SYNC tick={t} rng={100+tick} checksum={checksum}")
    if not (defect == "state_tail_all" and tick == 3):
        print(f"STATETRACE {t} {100+tick} {300+tick}")
print("video: OpenGL fixture")
print("in sync to the end")
frames = [60, 120, 180]
# Independent presentation count: not derived from surviving capture files.
if defect != "summary_missing":
    print("REPLAY_CAPTURE_SUMMARY frames=199")
if defect == "summary_duplicate":
    print("REPLAY_CAPTURE_SUMMARY frames=199")
if defect == "capture_tail_all":
    frames.remove(180)
if defect == "capture_first_all":
    frames.remove(60)
if defect == "capture_gap_all":
    frames.remove(120)
if defect == "capture_off_all":
    frames = [61, 121, 181]
if gpu and defect == "capture_gpu":
    frames.remove(120)
for frame in frames:
    stem = pref / f"frame_{frame:06d}"
    value = 2 if gpu and defect == "pixels" and frame == 120 else 1
    stem.with_suffix(".idx").write_bytes(bytes([value]) * 256000)
    # Valid 640x400 uncompressed 24-bit BMP; synthetic, not gameplay evidence.
    pixels = bytes([value, value, value]) * 256000
    header = struct.pack("<2sIHHI", b"BM", 54+len(pixels), 0, 0, 54)
    header += struct.pack("<IiiHHIIiiII", 40, 640, 400, 1, 24, 0,
                          len(pixels), 0, 0, 0, 0)
    stem.with_suffix(".bmp").write_bytes(header + pixels)
if gpu:
    if defect != "fallback":
        print("strict indexed GPU scene active")
    upload = int(defect == "upload")
    reads = len(frames) + int(defect == "readback")
    print(f"GPU frame transfers: legacy={upload} seed=0 readback={reads} "
          f"uploaded={upload*256000} readpixels={reads*256000}")
'''


@unittest.skipUnless(os.name == "posix", "GPU fixture uses a POSIX executable script")
class GpuReplayValidatorTest(unittest.TestCase):
    def run_gpu(self, defect="", demo="fixture", cadence=1):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            game = root / "fake_game"
            game.write_text("#!/usr/bin/env python3\n" + GPU_FAKE_GAME)
            game.chmod(0o700)
            validator = Path(os.environ.get("GPU_REPLAY_VALIDATOR", str(GPU_VALIDATOR)))
            result = subprocess.run(
                ["cmake", "-DFIREFIGHT=" + str(game), "-DDATA=" + str(root),
                 "-DPREF=" + str(root / "output"), "-DDEMO=" + demo,
                 "-DRENDER_EVERY=" + str(cadence),
                 "-P", str(validator.resolve())],
                env={**os.environ, "GPU_FIXTURE_DEFECT": defect},
                text=True, capture_output=True, timeout=30)
        return result

    def test_gpu_valid_fixture(self):
        result = self.run_gpu()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("3 captured frames", result.stdout)

    def test_gpu_existing_guards(self):
        for defect, diagnostic in (
            ("missing", "non-contiguous simulation trace"),
            ("duplicate", "non-contiguous simulation trace"),
            ("tail", "scalar state trace differs"),
            ("checksum", "simulation traces differ"),
            ("capture_gpu", "missing or unequal capture frame sets"),
            ("pixels", "frame pairs x 2 formats differ"),
            ("fallback", "GPU scene was not activated"),
            ("upload", "Unexpected full-frame upload"),
            ("readback", "Unexpected framebuffer readbacks"),
        ):
            with self.subTest(defect=defect):
                result = self.run_gpu(defect)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic, result.stderr)

    def test_gpu_new_guards(self):
        for defect, demo, diagnostic in (
            ("state_tail_all", "fixture", "sync/state tick counts differ"),
            ("capture_gap_all", "fixture", "missing or unordered capture"),
            ("capture_tail_all", "fixture", "incomplete capture sequence"),
            ("capture_first_all", "fixture", "incomplete capture sequence"),
            ("summary_missing", "fixture", "expected exactly one replay capture summary"),
            ("summary_duplicate", "fixture", "expected exactly one replay capture summary"),
            ("capture_off_all", "fixture", "capture off 60-frame cadence"),
            ("", "level1", "level1 differs from A09"),
        ):
            with self.subTest(defect=defect, demo=demo):
                result = self.run_gpu(defect, demo)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic, result.stderr)

    def test_gpu_sparse_capture_completeness(self):
        valid = self.run_gpu(cadence=5)
        self.assertEqual(valid.returncode, 0, valid.stderr)
        invalid = self.run_gpu("capture_tail_all", cadence=5)
        self.assertNotEqual(invalid.returncode, 0)
        self.assertIn("incomplete capture sequence", invalid.stderr)

    def test_gpu_first_difference_values(self):
        result = self.run_gpu("checksum")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("first divergent row/tick 2", result.stderr)
        self.assertIn("checksum=-202", result.stderr)
        self.assertIn("checksum=-203", result.stderr)


if __name__ == "__main__":
    unittest.main()
