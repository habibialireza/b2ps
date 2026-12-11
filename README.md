# b2ps

`b2ps` is a small C++ converter for simple Bash command wrappers. It emits scripts for PowerShell 7.3 or later.

`b2ps` translates Bash scripts that run external programs in a fixed order, one command per line. A script can pass literal arguments, store and reuse simple values, and stop if a command fails. The supported syntax is listed [below](#supported-bash-syntax). Scripts that use branches, loops, functions, or pipelines are [outside the scope](#limits-and-error-messages).

**Which programs can a script call?** There is no list of approved tools. A command can name an external program you wrote yourself. If your wrapper says `mytool 'dev kit'`, the converter generates a call to `mytool` with one argument, even if `mytool` is absent from the machine doing the conversion. PowerShell looks up the executable when the generated script runs. If the target machine has only an alias or function with that name, or the executable is missing entirely, the generated script reports an error at that point.

## Build and try it

From the repository root in Linux or in an Ubuntu WSL terminal, build the converter with CMake 3.16 or later and a C++17 compiler. On Ubuntu, `sudo apt install build-essential cmake` supplies the build tools.

```bash
cmake -S . -B build/cli -DBUILD_TESTING=OFF
cmake --build build/cli
```

The converter takes one input filename and writes PowerShell to standard output. To try the included example, have `python3` and PowerShell 7.3+ (`pwsh`) on your path. [Install PowerShell on Ubuntu](https://learn.microsoft.com/en-us/powershell/scripting/install/install-ubuntu).

```bash
./build/cli/b2ps wrapper.sh > build/wrapper.ps1 && pwsh -NoProfile -File ./build/wrapper.ps1
```

The Bash source calls `python3 record_argv.py 'dev kit' ''`. The helper prints the arguments it received as JSON. The command above and `bash wrapper.sh` should both print the following line when run from the repository root.

```text
["dev kit", ""]
```

To convert your own script, substitute its filename for `wrapper.sh` and choose where to write the `.ps1`. Conversion itself never runs the input commands. On the machine running the generated script, each native tool must be available under the specified name or path and accept the same arguments. Relative paths are interpreted from the directory where you run the script. When moving the output from WSL to Windows, run it with `pwsh` and make sure any paths and tool names in the wrapper also work on Windows.

## Supported Bash syntax

| What the wrapper can do | Example or rule |
| --- | --- |
| Call a native executable | Write one command per physical line, with at least one command in the script. Use a literal program name such as `cmake` or a path such as `./tool`. |
| Pass literal arguments | Unquoted words use letters, digits, `_`, `-`, `.`, and `/`. Quote an entire argument to include spaces or punctuation, as in `'dev kit'`, `"--mode=debug"`, or `''`. Single quotes preserve a literal dollar sign. |
| Assign and reuse a value | Put `IMAGE='build output/firmware.hex'` on its own line. Use `"$IMAGE"` or `"${IMAGE}"` as a whole argument. Names are case-sensitive. Values are literal, can be empty, and can be reassigned before later calls. |
| Stop on a failed command | Put `set -e` before the first assignment or command. The generated script stops at the first nonzero native exit code and returns that code. Without it, later commands run and the last command supplies the exit code. A final assignment returns `0` if reached. |
| Add comments and spacing | Blank lines, a shebang, and full-line `#` comments are ignored. Statements accept printable ASCII and tabs. Input files can use LF or CRLF line endings. |

For a longer example, [the CMake wrapper](examples/cmake-workflow/workflow.sh) assigns `BUILD='build output'` and uses `"$BUILD"` in three successive commands. Run it from `examples/cmake-workflow/` so that `cmake -S .` finds the example project. A successful run leaves `build output/workflow-result.txt` containing `b2ps-cmake-probe-ok`.

## Limits and error messages

- **Shell features.** Pipelines, redirection inside the wrapper, `&&`, loops, conditionals, functions, and Bash built-ins such as `cd` and `echo` are outside the supported subset. So are wildcards for filename expansion, command substitution, inline comments, backslash escapes, line continuations, and joining quoted and unquoted text into one word.
- **Variables.** Use ordinary script-local names and assign them before use. Environment lookups, `export`, shell-managed variables, positional parameters such as `$1`, and expressions such as `"$DIR/file"` are outside scope. If an assigned name already exists in the target environment, even with an empty value, the generated script names it on stderr and exits with code `2` before running any commands. Rename the local variable to resolve the collision.
- **PowerShell arguments.** PowerShell gives `--%` special meaning. The converter rejects an argument equal to `--%`, including one supplied through a variable. Longer strings such as `'--%suffix'` are ordinary arguments.

The converter returns `0` on success and `2` for usage, input, or output errors. It validates the whole script before writing PowerShell. For example, using `"$IMAGE"` on line 3 before assigning it produces `input.sh:3: variable used before assignment: IMAGE` on stderr and leaves stdout empty. Shell redirection can still create or truncate the output file, which is why the example uses `&&` before invoking PowerShell.

## Roadmap

The next step is to support inline comments, followed by simple Bash `if` statements. For example, a wrapper could check whether a firmware file exists before running the flashing tool. Loops and pipelines are longer-term goals. Each addition will have tests that run the original Bash script and the generated PowerShell script and check that they behave the same way.

For the development setup, source layout, and test commands, see [Contributing](CONTRIBUTING.md).

[Read the project essay (PDF)](essay.pdf)
