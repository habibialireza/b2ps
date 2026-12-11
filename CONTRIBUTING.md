# Contributing to b2ps

Start with the [user guide](README.md) for the Bash syntax that b2ps accepts. The quickest way to see the whole converter at work is to build it and run both test suites on Linux.

## Set up a development build

Use a C++17 compiler, CMake 3.16+, and Catch2 v3 for the C++ tests. The Python component tests also need Python 3.10+, Bash, PowerShell 7.3+, and the CMake tools. They run local processes and use Linux facilities such as `/dev/full`. On Windows, run these steps inside Ubuntu on WSL.

On Ubuntu 24.04, install the build and test dependencies below. Install PowerShell in the same Linux environment so that `pwsh --version` works from Bash. [PowerShell installation instructions](https://learn.microsoft.com/en-us/powershell/scripting/install/install-ubuntu).

```bash
sudo apt update
sudo apt install build-essential cmake catch2 python3
```

From the repository root, configure a development build and run both suites.

```bash
cmake -S . -B build/dev -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DB2PS_COMPONENT_TESTS=ON
cmake --build build/dev
(cd build/dev && ctest --output-on-failure)
```

CTest should report two passing entries, `b2ps.unit` and `b2ps.component`. The first runs Catch2. The second runs Python's standard-library `unittest` against the CLI from this build. Component tests are opt-in, so if CTest lists only the unit suite, rerun the configure command with `B2PS_COMPONENT_TESTS=ON`.

## Follow a command through the code

1. [main.cpp](main.cpp) opens the input file, calls the parser and emitter, then reports failures on stderr. Keep argument handling and file I/O here.
2. [b2ps.cpp](b2ps.cpp) splits each line into words, applies literal assignments in source order, and rejects unsupported syntax. [b2ps.hpp](b2ps.hpp) defines the `Script` it returns. Each command stores the executable name and each argument as separate strings. That distinction matters for `tool ''`, which passes one empty argument.
3. [powershell.cpp](powershell.cpp) emits the PowerShell text. It quotes each argument, resolves the native application even when a PowerShell alias has the same name, and emits exit checks for `set -e`. It checks assigned names against the environment when the generated script runs, since conversion and execution can happen on different machines.

Parsing finishes before emission begins, so a syntax error on the last line still leaves stdout empty. The parser and emitter take streams, which lets the C++ tests exercise this code without opening files or spawning shells.

## Choose a test for the change

- **A rule inside the converter** belongs in [the Catch2 suite](tests/test_core.cpp). Call the smallest function that owns the rule. For example, exercise `splitWords` to check that `'dev kit'` stays one argument, or `parseScript` to check that an invalid argument introduced by a variable is reported on the line where it is used.
- **Behavior visible to a user** belongs in [the Python CLI tests](tests/test_variables.py). For a supported wrapper, run the original with Bash and the generated script with `pwsh`. Check each against an explicit expectation for arguments, exit status, or side effects. [record_argv.py](record_argv.py) prints a JSON array, so a missing empty argument is visible. For a rejected wrapper, assert the converter's status, stderr diagnostic, and empty stdout.
- **A workflow with build artifacts** has a worked example in [the CMake component test](tests/test_cmake_workflow.py). Each shell gets a fresh directory. The test checks a file written by the compiled probe, so success requires configure, build, and CTest to have run. Absolute paths and elapsed times in the build logs can vary.

For a focused run after editing C++, rebuild first. Catch2 tags select individual areas, and CTest can run just the Python suite.

```bash
cmake --build build/dev
./build/dev/b2ps_unit '[words]'
(cd build/dev && ctest -V -R '^b2ps\.component$')
```

If a change expands the supported Bash subset, include a small wrapper that shows the new behavior and update the scope in the README. A nearby unsupported case helps pin down where the new rule ends.
