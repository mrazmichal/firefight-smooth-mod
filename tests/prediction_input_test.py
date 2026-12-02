"""Exercise the actual driver's post-game validation commands on synthetic logs."""
import subprocess
import tempfile
import unittest
from pathlib import Path

from check_camera_trace import CameraTraceTest
from check_camera_present_trace import PresentationTraceTest
from check_prediction_reset_trace import PredictionResetTraceTests

HERE = Path(__file__).resolve().parent
DRIVER = HERE / "prediction_input.sh"


class DriverValidationTest(unittest.TestCase):
    def run_validation(self, backend, defect=None):
        source = DRIVER.read_text()
        # Preserve the actual shell options, backend selection and final checks.
        # Only the game/window interaction is excluded from this fixture.
        prefix, middle = source.split("# GDB is the parent", 1)
        _, tail = middle.rsplit("trap - EXIT\n", 1)
        projection = CameraTraceTest.good.replace("native=1", "native=" + str(int(backend == "gpu-gl")))
        presentation = PresentationTraceTest.good.replace("gpu-gl", backend)
        reset = PredictionResetTraceTests.good
        if defect == "missing":
            presentation = ""
        elif defect == "duplicate":
            presentation = presentation.replace("serial=11", "serial=10")
        elif defect == "backend":
            presentation = presentation.replace(backend, "cpu-gl" if backend == "gpu-gl" else "gpu-gl")
        elif defect == "phase":
            presentation = presentation.replace("0.750000", "0.250000")
        elif defect == "reset":
            reset = reset.replace("paused=1 menu=0 focused=1 forecast=0", "paused=1 menu=0 focused=1 forecast=1")
        elif defect == "projection":
            projection = projection.replace("legacy=-1,3", "legacy=0,3")
        with tempfile.TemporaryDirectory() as tmp:
            log = Path(tmp) / "game.log"
            restart = f"RESTARTTRACE gameplay-present 1 backend={backend}\n"
            log.write_text(projection + restart + presentation + reset)
            # bash -c sets $0 to the real driver path, so dirname resolves
            # the real validators without copying or mocking their code.
            result = subprocess.run(
                ["bash", "-c", prefix + "\n" + tail, str(DRIVER), str(log), backend],
                capture_output=True, text=True, timeout=10,
            )
            summaries = {p.name: p.read_text() for p in Path(tmp).glob("*-summary.txt")}
        return result, summaries

    def test_valid_backends(self):
        for backend in ("cpu-gl", "gpu-gl"):
            with self.subTest(backend=backend):
                result, summaries = self.run_validation(backend)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(backend + ": 3 completed presentations validated",
                              summaries["camera-present-summary.txt"])
                self.assertIn("3 projection samples verified", summaries["camera-summary.txt"])
                self.assertIn("4 prediction eligibility samples verified",
                              summaries["prediction-reset-summary.txt"])

    def test_bad_presentation_stops_driver(self):
        for backend in ("cpu-gl", "gpu-gl"):
            for defect in ("missing", "duplicate", "backend", "phase"):
                with self.subTest(backend=backend, defect=defect):
                    result, summaries = self.run_validation(backend, defect)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn("projection samples verified", summaries["camera-summary.txt"])
                    self.assertEqual(summaries["camera-present-summary.txt"], "")
                    self.assertNotIn("prediction-reset-summary.txt", summaries)
                    self.assertIn("check_camera_present_trace.py", result.stderr)

    def test_existing_checks_still_fail(self):
        for defect, validator in (("projection", "check_camera_trace.py"),
                                  ("reset", "check_prediction_reset_trace.py")):
            with self.subTest(defect=defect):
                result, summaries = self.run_validation("gpu-gl", defect)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(validator, result.stderr)
                if defect == "projection":
                    self.assertNotIn("camera-present-summary.txt", summaries)
                else:
                    self.assertIn("completed presentations validated",
                                  summaries["camera-present-summary.txt"])


if __name__ == "__main__":
    unittest.main()
