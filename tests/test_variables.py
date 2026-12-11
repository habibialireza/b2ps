import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from component_support import CONVERTER, PROJECT, environment_without, run_process


class VariableTranslationTests(unittest.TestCase):
    def assert_parity(self, source, expected_calls, expected_exit=0, local_names=()):
        env = environment_without(*local_names)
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
                    result = run_process(command, work, env=env)
                    self.assertEqual(result.returncode, expected_exit, result.stderr)
                    self.assertEqual(result.stderr, '')
                    calls = [json.loads(line) for line in result.stdout.splitlines()]
                    self.assertEqual(calls, expected_calls)

    def test_path_with_spaces_stays_one_argument(self):
        self.assert_parity(
            (PROJECT / 'variables.sh').read_text(encoding='ascii'),
            [['program', 'build output/firmware.hex'], ['reset']],
            local_names=('IMAGE',),
        )

    def test_reassignment_and_case_sensitive_names(self):
        self.assert_parity(
            'LABEL="first kit"\npython3 record_argv.py "$LABEL"\n'
            'LABEL=second\nlabel=third\npython3 record_argv.py "${LABEL}" "$label"\n',
            [['first kit'], ['second', 'third']],
            local_names=('LABEL', 'label'),
        )

    def test_empty_argument_and_literal_dollar(self):
        self.assert_parity(
            "EMPTY=\nLABEL='$OTHER | # literal'\npython3 record_argv.py \"$EMPTY\" \"$LABEL\" '$LABEL'\n",
            [['', '$OTHER | # literal', '$LABEL']],
            local_names=('EMPTY', 'LABEL'),
        )

    def test_similar_arguments_preserve_literal_stop_marker_text(self):
        self.assert_parity(
            "python3 record_argv.py '--%suffix' 'prefix--%' 'a b'\n",
            [['--%suffix', 'prefix--%', 'a b']],
        )

    def test_exported_name_is_checked_when_the_generated_script_runs(self):
        name = 'B2PS_TEST_MODE'
        clean_env = environment_without(name)
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            script = work / 'input.sh'
            script.write_text(
                'python3 -c \'print("started")\'\n'
                'B2PS_TEST_MODE=updated\n'
                'python3 -c \'import json, os, sys; '
                'print(json.dumps([sys.argv[1], os.getenv("B2PS_TEST_MODE")]))\' "$B2PS_TEST_MODE"\n',
                encoding='ascii', newline='\n',
            )
            conversion = run_process([CONVERTER, script], work, env=clean_env)
            self.assertEqual(conversion.returncode, 0, conversion.stderr)
            converter_env = dict(clean_env, B2PS_TEST_MODE='converter')
            other_conversion = run_process([CONVERTER, script], work, env=converter_env)
            self.assertEqual(other_conversion.returncode, 0, other_conversion.stderr)
            self.assertEqual(other_conversion.stdout, conversion.stdout)
            generated = work / 'generated.ps1'
            generated.write_text(conversion.stdout, encoding='utf-8', newline='\n')

            for inherited in (None, 'original', ''):
                with self.subTest(inherited=inherited):
                    env = clean_env.copy()
                    if inherited is not None:
                        env[name] = inherited
                    bash = run_process(['bash', '--noprofile', '--norc', script], work, env=env)
                    self.assertEqual(bash.returncode, 0, bash.stderr)
                    child_env = 'updated' if inherited is not None else None
                    expected = 'started\n' + json.dumps(['updated', child_env]) + '\n'
                    self.assertEqual(bash.stdout, expected)

                    ps = run_process(
                        ['pwsh', '-NoProfile', '-NonInteractive', '-File', generated], work, env=env,
                    )
                    if inherited is None:
                        self.assertEqual(ps.returncode, 0, ps.stderr)
                        self.assertEqual(ps.stdout, expected)
                        self.assertEqual(ps.stderr, '')
                    else:
                        self.assertEqual(ps.returncode, 2, ps.stderr)
                        self.assertEqual(ps.stdout, '')  # Even the command before the assignment must not run.
                        self.assertIn(name, ps.stderr)
                        self.assertIn('already exported', ps.stderr)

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

    def test_set_e_controls_whether_later_commands_run(self):
        source = (
            'python3 record_argv.py start\n'
            "python3 -c 'raise SystemExit(17)'\n"
            'python3 record_argv.py finish\n'
        )
        with self.subTest(errexit=False):
            self.assert_parity(source, [['start'], ['finish']], expected_exit=0)
        with self.subTest(errexit=True):
            self.assert_parity('set -e\n' + source, [['start']], expected_exit=17)

    def test_assignment_after_failure_matches_bash_exit_status(self):
        source = "python3 -c 'raise SystemExit(17)'\nLABEL=done\n"
        with self.subTest(errexit=False):
            self.assert_parity(source, [], expected_exit=0, local_names=('LABEL',))
        with self.subTest(errexit=True):
            self.assert_parity('set -e\n' + source, [], expected_exit=17, local_names=('LABEL',))


class CommandBoundaryTests(unittest.TestCase):
    def test_exact_stop_marker_is_rejected_after_argument_expansion(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            script = work / 'input.sh'
            for argument in ("'--%'", '"$MARKER"'):
                with self.subTest(argument=argument):
                    script.write_text(
                        "python3 record_argv.py start\nMARKER='--%'\n"
                        f"python3 record_argv.py {argument} 'a b' end\n",
                        encoding='ascii', newline='\n',
                    )
                    result = run_process([CONVERTER, script], work)
                    self.assertEqual(result.returncode, 2)
                    self.assertEqual(result.stdout, '')
                    self.assertIn('input.sh:3: unsupported PowerShell stop-parsing argument: --%', result.stderr)

    def test_native_application_takes_precedence_over_powershell_alias(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            tool = work / 'where'
            tool.write_text('#!/bin/sh\nprintf "native:%s\\n" "$1"\nexit 17\n', encoding='ascii')
            tool.chmod(0o755)
            later = work / 'later'
            later.mkdir()
            other_tool = later / 'where'
            other_tool.write_text('#!/bin/sh\nprintf "wrong executable\\n"\n', encoding='ascii')
            other_tool.chmod(0o755)
            env = dict(os.environ, PATH=os.pathsep.join([directory, str(later), os.environ['PATH']]))
            bash_script = work / 'input.sh'
            bash_script.write_text("set -e\nwhere 'dev kit'\nwhere reset\n", encoding='ascii')
            conversion = run_process([CONVERTER, bash_script], work)
            self.assertEqual(conversion.returncode, 0, conversion.stderr)
            powershell_script = work / 'generated.ps1'
            powershell_script.write_text(conversion.stdout, encoding='utf-8')

            for command in [
                ['bash', '--noprofile', '--norc', bash_script],
                ['pwsh', '-NoProfile', '-NonInteractive', '-File', powershell_script],
            ]:
                with self.subTest(shell=command[0]):
                    result = run_process(command, work, env=env)
                    self.assertEqual(result.returncode, 17, result.stderr)
                    self.assertEqual(result.stdout, 'native:dev kit\n')
                    self.assertEqual(result.stderr, '')

    def test_unsupported_shell_words_and_special_names(self):
        cases = [
            ('if true', 'unsupported Bash keyword or builtin: if'),
            ('echo alpha beta', 'unsupported Bash keyword or builtin: echo'),
            ('GROUPS=placeholder', 'expected a script-local variable name'),
        ]
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            script = work / 'input.sh'
            for statement, diagnostic in cases:
                with self.subTest(statement=statement):
                    script.write_text('python3 record_argv.py start\n' + statement + '\n', encoding='ascii')
                    result = run_process([CONVERTER, script], work)
                    self.assertEqual(result.returncode, 2)
                    self.assertEqual(result.stdout, '')
                    self.assertIn('input.sh:2: ' + diagnostic, result.stderr)

    def test_output_write_failure_is_reported(self):
        with Path('/dev/full').open('wb') as output:
            result = subprocess.run(
                [CONVERTER, PROJECT / 'wrapper.sh'], stdout=output, stderr=subprocess.PIPE,
                text=True, timeout=15,
            )
        self.assertEqual(result.returncode, 2)
        self.assertIn('could not write output', result.stderr)
