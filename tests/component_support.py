import os
from pathlib import Path
import subprocess


PROJECT = Path(__file__).resolve().parents[1]
CONVERTER = Path(os.environ.get('B2PS_TEST_EXECUTABLE', PROJECT / 'b2ps'))


def environment_without(*names):
    env = os.environ.copy()
    for name in names:
        env.pop(name, None)
    return env


def run_process(command, directory, env=None, timeout=15):
    return subprocess.run(command, cwd=directory, env=env, text=True, capture_output=True, timeout=timeout)
