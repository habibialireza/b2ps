import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


PROJECT = Path(__file__).resolve().parents[1]
CONVERTER = PROJECT / 'b2ps'


def run_process(command, directory):
    return subprocess.run(command, cwd=directory, text=True, capture_output=True, timeout=15)


class VariableTranslationTests(unittest.TestCase):
    def assert_parity(self, source, expected_calls, expected_exit=0):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            shutil.copyfile(PROJECT / 'record_argv.py', work / 'record_argv.py')
            bash_script = work / 'input.sh'
            bash_script.write_text(source, encoding='ascii', newline='\n')

            conversion = run_process([CONVERTER, bash_script], work)
            self.assertEqual(conversion.returncode, 0, conversion.stderr)
            self.assertEqual(conversion.stderr, '')
            powershell_script = work / 'generated.ps1'
            powershell_script.write_text(conversion.stdout, encoding='utf-8', newline='\n')

            commands = [
                ['bash', '--noprofile', '--norc', bash_script],
                ['pwsh', '-NoProfile', '-NonInteractive', '-File', powershell_script],
            ]
            for command in commands:
                with self.subTest(shell=command[0]):
                    result = run_process(command, work)
                    self.assertEqual(result.returncode, expected_exit, result.stderr)
                    self.assertEqual(result.stderr, '')
                    calls = [json.loads(line) for line in result.stdout.splitlines()]
                    self.assertEqual(calls, expected_calls)

    def test_path_with_spaces_stays_one_argument(self):
        self.assert_parity(
            (PROJECT / 'variables.sh').read_text(encoding='ascii'),
            [['program', 'build output/firmware.hex'], ['reset']],
        )

    def test_reassignment_and_case_sensitive_names(self):
        self.assert_parity(
            'LABEL="first kit"\npython3 record_argv.py "$LABEL"\n'
            'LABEL=second\nlabel=third\npython3 record_argv.py "${LABEL}" "$label"\n',
            [['first kit'], ['second', 'third']],
        )

    def test_empty_argument_and_literal_dollar(self):
        self.assert_parity(
            "EMPTY=\nLABEL='$OTHER | # literal'\npython3 record_argv.py \"$EMPTY\" \"$LABEL\" '$LABEL'\n",
            [['', '$OTHER | # literal', '$LABEL']],
        )

    def test_undefined_variable_leaves_stdout_empty(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            script = work / 'input.sh'
            script.write_text(
                'python3 record_argv.py start\npython3 record_argv.py "$MISSING"\n',
                encoding='ascii', newline='\n',
            )
            result = run_process([CONVERTER, script], work)
            self.assertEqual(result.returncode, 2)
            self.assertEqual(result.stdout, '')
            self.assertIn('input.sh:2: variable used before assignment: MISSING', result.stderr)

    def test_assignment_after_failure_matches_bash_exit_status(self):
        source = "python3 -c 'raise SystemExit(17)'\nLABEL=done\n"
        with self.subTest(errexit=False):
            self.assert_parity(source, [], expected_exit=0)
        with self.subTest(errexit=True):
            self.assert_parity('set -e\n' + source, [], expected_exit=17)
