import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from renderer_smoke import desktop_restart, restart_completed

class RestartTraceTest(unittest.TestCase):
    def trace(self, death=False):
        return ["RESTARTTRACE " + x for x in [
            "autostart", "test-death 120" if death else "test-request 120",
            "reason 2" if death else "reason 1", "begin 121",
            "restored 0", "gameplay-present 30"]]

    def test_success(self):
        for death in (False, True):
            self.assertTrue(restart_completed(self.trace(death), death))
            self.assertFalse(restart_completed(self.trace(death), not death))

    def test_missing(self):
        for i in range(6):
            logs = self.trace()
            del logs[i]
            self.assertFalse(restart_completed(logs, False))

    def test_wrong_order(self):
        logs = self.trace()
        logs[4], logs[5] = logs[5], logs[4]
        self.assertFalse(restart_completed(logs, False))
        logs = self.trace()
        logs.insert(4, "RESTARTTRACE gameplay-present 2")
        self.assertFalse(restart_completed(logs, False))

    def test_wrong_reason(self):
        logs = self.trace(True)
        logs[2] = "RESTARTTRACE reason 1"
        self.assertFalse(restart_completed(logs, True))

    def test_noise(self):
        self.assertTrue(restart_completed(["unrelated"] + self.trace() + ["other"], False))


class DesktopRestartRunnerTest(unittest.TestCase):
    def run_scenario(self, death, debugger, returncode=0, omit=None, fallback=False):
        markers = RestartTraceTest().trace(death)
        if omit is not None:
            del markers[omit]
        markers.append("experimental native indexed GPU scene active")
        if fallback:
            markers.append("video: SDL renderer")
        if returncode:
            markers.append("Program received signal SIGSEGV")
        with tempfile.TemporaryDirectory() as output:
            output = Path(output)
            def fake_run(args, **kwargs):
                prefix = ["gdb", "-batch", "-return-child-result", "-ex",
                          "set pagination off", "-ex", "run", "-ex",
                          "thread apply all bt full", "--args"]
                game = args[len(prefix):] if debugger else args
                if debugger:
                    self.assertEqual(args[:len(prefix)], prefix)
                self.assertEqual(game[0], str(Path("firefight").resolve()))
                self.assertIn("renderer=gpu", game)
                self.assertIn("restart_test_tick=120", game)
                self.assertIn("restart_test_death=" + str(int(death)), game)
                self.assertEqual(kwargs["timeout"], 180)
                self.assertEqual(kwargs["stderr"], subprocess.STDOUT)
                kwargs["stdout"].write("\n".join(markers))
                return subprocess.CompletedProcess(args, returncode)
            with patch("renderer_smoke.subprocess.run", side_effect=fake_run) as run:
                try:
                    result = desktop_restart(Path("firefight"), death, output, 180, debugger)
                finally:
                    self.assertEqual(run.call_count, 1)
                    self.assertEqual((output / "restart.log").read_text(),
                                     "\n".join(markers))
                return result

    def test_direct_and_debugger_restart_and_death(self):
        for death in (False, True):
            for debugger in (False, True):
                with self.subTest(death=death, debugger=debugger):
                    self.assertEqual(self.run_scenario(death, debugger), 0)

    def test_debugger_nonzero_child_result(self):
        with self.assertRaisesRegex(RuntimeError, "exited with code"):
            self.run_scenario(False, True, returncode=139)

    def test_debugger_missing_present_marker(self):
        with self.assertRaisesRegex(RuntimeError, "ordered desktop restart"):
            self.run_scenario(True, True, omit=5)

    def test_debugger_rejects_fallback(self):
        with self.assertRaisesRegex(RuntimeError, "renderer fallback"):
            self.run_scenario(False, True, fallback=True)

if __name__ == "__main__":
    unittest.main()
