# b2ps

`b2ps` is a small C++ converter for simple Bash command wrappers. It emits scripts for PowerShell 7.3 or later.

## Try it on Linux

Use a C++17 compiler, Bash, Python 3, and PowerShell 7.3 or later.

```bash
g++ -std=c++17 -Wall -Wextra -Wpedantic b2ps.cpp -o b2ps
bash wrapper.sh
./b2ps wrapper.sh > generated.ps1 && pwsh -NoProfile -File ./generated.ps1
```

Both runs should print `["dev kit", ""]`.
