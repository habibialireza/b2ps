from pathlib import Path
import shutil
import tempfile
import unittest

from component_support import CONVERTER, PROJECT, environment_without, run_process


class CMakeWorkflowTests(unittest.TestCase):
    def test_configure_build_and_ctest_in_both_shells(self):
        example = PROJECT / 'examples' / 'cmake-workflow'
        env = environment_without('BUILD')

        with tempfile.TemporaryDirectory() as directory:
            for shell in ('bash', 'pwsh'):
                with self.subTest(shell=shell):
                    work = Path(directory) / shell
                    work.mkdir()
                    for filename in ('CMakeLists.txt', 'probe.cpp'):
                        shutil.copyfile(example / filename, work / filename)

                    bash_script = work / 'workflow.sh'
                    bash_script.write_text(
                        (example / 'workflow.sh').read_text(encoding='ascii'),
                        encoding='ascii', newline='\n',
                    )
                    if shell == 'bash':
                        command = ['bash', '--noprofile', '--norc', bash_script]
                    else:
                        conversion = run_process([CONVERTER, bash_script], work)
                        self.assertEqual(
                            conversion.returncode, 0,
                            f'b2ps conversion failed\nstdout:\n{conversion.stdout}'
                            f'\nstderr:\n{conversion.stderr}',
                        )
                        powershell_script = work / 'workflow.ps1'
                        powershell_script.write_text(conversion.stdout, encoding='utf-8', newline='\n')
                        command = ['pwsh', '-NoProfile', '-NonInteractive', '-File', powershell_script]

                    result = run_process(command, work, env=env, timeout=60)
                    logs = f'{shell} workflow\nstdout:\n{result.stdout}\nstderr:\n{result.stderr}'
                    self.assertEqual(result.returncode, 0, logs)

                    build = work / 'build output'
                    self.assertTrue((build / 'CMakeCache.txt').is_file(), f'Missing CMake cache\n{logs}')
                    marker = build / 'workflow-result.txt'
                    self.assertTrue(marker.is_file(), f'Missing CTest marker\n{logs}')
                    self.assertEqual(marker.read_bytes(), b'b2ps-cmake-probe-ok\n', logs)
