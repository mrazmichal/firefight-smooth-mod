"""Exercise the headless replay wrapper using Node, without game assets."""
from pathlib import Path
import shutil
import subprocess
import unittest

SCRIPT = Path(__file__).with_name("check_game_exit.cmake")


@unittest.skipUnless(shutil.which("node") and shutil.which("cmake"),
                     "requires Node and CMake")
class CheckedGameExitTest(unittest.TestCase):
    def run_node(self, code, *args):
        return subprocess.run(
            ["cmake", "-DEMULATOR=node", "-DEXPECTED_LOG=REPLAY_OK",
             "-DUNEXPECTED_LOG=REPLAY_BAD", "-P", str(SCRIPT),
             "--", "-e", code, "--", *args],
            capture_output=True, text=True, timeout=10)

    def test_exit_and_markers(self):
        cases = (
            ("console.log('REPLAY_OK')", None),
            ("console.error('REPLAY_OK')", None),
            ("console.log('REPLAY_OK');process.exitCode=7", "Game exited with 7"),
            ("console.log('other')", "Expected game log marker missing"),
            ("console.log('REPLAY_OK');console.error('REPLAY_BAD')",
             "Unexpected game log marker"),
        )
        for code, error in cases:
            with self.subTest(code=code):
                result = self.run_node(code)
                log = result.stdout + result.stderr
                self.assertEqual(result.returncode == 0, error is None, log)
                if error:
                    self.assertIn(error, log)

    def test_argument_boundaries(self):
        result = self.run_node(
            "if (process.argv.slice(1).join('|') === 'a b|c;d') console.log('REPLAY_OK')",
            "a b", "c;d")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
