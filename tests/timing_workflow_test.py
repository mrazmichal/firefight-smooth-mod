"""Exercise the actual parity workflow timing shell block with mocked xvfb."""
import os
from pathlib import Path
import subprocess
import tempfile
import textwrap
import unittest

WORKFLOW = Path(__file__).resolve().parents[1] / '.github/workflows/gpu-parity.yml'


@unittest.skipUnless(os.name == 'posix', 'requires Bash')
class TimingWorkflowTest(unittest.TestCase):
    def test_both_resolutions_attempted(self):
        step = WORKFLOW.read_text().split('      - name: Matched CPU and native GPU timing', 1)[1]
        block = step.split('        run: |\n', 1)[1].split('      - name:', 1)[0]
        script = textwrap.dedent(block)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            mock = root / 'xvfb-run'
            mock.write_text('''#!/bin/bash
set -eu
for arg in "$@"; do
  case "$arg" in -DDRAWABLE_H=*) h=${arg#*=};; esac
done
printf '%s\\n' "$h" >> "$CALLS"
[[ ",$FAILURES," != *",$h,"* ]]
''')
            mock.chmod(0o755)
            for failures in ('', '1080', '1440', '1080,1440'):
                with self.subTest(failures=failures):
                    calls = root / 'calls'
                    calls.write_text('')
                    env = dict(os.environ, PATH=f'{tmp}:{os.environ["PATH"]}',
                               CALLS=str(calls), FAILURES=failures)
                    result = subprocess.run(['bash', '--noprofile', '--norc', '-eo',
                                             'pipefail', '-c', script], env=env,
                                            capture_output=True, text=True, timeout=10)
                    self.assertEqual(calls.read_text().splitlines(), ['1080', '1440'])
                    self.assertEqual(result.returncode, int(bool(failures)))
                    for height in ('1080', '1440'):
                        self.assertEqual(f'x{height}' in result.stderr,
                                         height in failures.split(','))


if __name__ == '__main__':
    unittest.main()
