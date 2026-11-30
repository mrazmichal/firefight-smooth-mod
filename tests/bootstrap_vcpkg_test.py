"""Exercise the shared bootstrap wrapper without network or real delays."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

WRAPPER = Path(__file__).resolve().parents[1] / '.github/actions/setup/bootstrap-vcpkg-retry.sh'


class BootstrapRetryTest(unittest.TestCase):
    def run_case(self, runner, failures, expected_status, attempts):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / 'pinned vcpkg'
            root.mkdir()
            tools = Path(tmp) / 'bin'
            tools.mkdir()
            count = Path(tmp) / 'count'
            delays = Path(tmp) / 'delays'
            suffix = 'bat' if runner == 'Windows' else 'sh'
            bootstrap = root / ('bootstrap-vcpkg.' + suffix)
            bootstrap.write_text('''#!/usr/bin/env bash
set -eu
[[ "$#" == 1 && "$1" == -disableMetrics ]] || exit 99
n=0
if [[ -f "$COUNT" ]]; then read -r n < "$COUNT"; fi
n=$((n+1))
printf '%s\\n' "$n" > "$COUNT"
if ((n <= FAILURES)); then exit 23; fi
''')
            bootstrap.chmod(0o755)
            sleep = tools / 'sleep'
            sleep.write_text('#!/usr/bin/env bash\nprintf "%s\\n" "$1" >> "$DELAYS"\n')
            sleep.chmod(0o755)
            env = dict(os.environ, RUNNER_OS=runner, COUNT=str(count), DELAYS=str(delays),
                       FAILURES=str(failures), PATH=str(tools) + os.pathsep + os.environ['PATH'])
            result = subprocess.run(['bash', str(WRAPPER), str(root)], env=env,
                                    capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, expected_status, result.stderr)
            self.assertEqual(int(count.read_text()), attempts)
            self.assertEqual(delays.read_text().splitlines() if delays.exists() else [],
                             ['5', '10'][:attempts-1])
            self.assertEqual(result.stderr.count('bootstrap attempt'), min(failures, 3))

    def test_first_attempt(self):
        self.run_case('Linux', 0, 0, 1)

    def test_transient_failure(self):
        self.run_case('Linux', 1, 0, 2)

    def test_last_attempt(self):
        self.run_case('macOS', 2, 0, 3)

    def test_persistent_failure(self):
        self.run_case('Linux', 5, 23, 3)

    def test_windows_selection(self):
        self.run_case('Windows', 1, 0, 2)


if __name__ == '__main__':
    unittest.main()
