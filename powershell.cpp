#include "b2ps.hpp"

#include <ostream>

using namespace std;

namespace b2ps {

string quotePowerShell(string_view word) {
    string quoted = "'";
    for (char ch : word) {
        quoted += ch;
        if (ch == '\'') {
            quoted += ch;
        }
    }
    quoted += '\'';
    return quoted;
}

void writePowerShell(const Script& script, ostream& output) {
    output << "$ErrorActionPreference = 'Stop'\n"
              "$PSNativeCommandUseErrorActionPreference = $false\n"
              "$PSNativeCommandArgumentPassing = 'Standard'\n";

    // Bash keeps inherited variables exported. Check the target environment before any child runs.
    for (const auto& [name, value] : script.localVariables) {
        output << "if ($null -ne [System.Environment]::GetEnvironmentVariable(" << quotePowerShell(name)
               << ")) {\n"
               << "    [Console]::Error.WriteLine('b2ps: " << name
               << " is already exported. Rename the script-local variable.')\n"
               << "    exit 2\n}\n";
    }

    for (const auto& words : script.commands) {
        output << "& (Microsoft.PowerShell.Core\\Get-Command -CommandType Application -TotalCount 1"
                  " -ErrorAction Stop -Name "
               << quotePowerShell(words.front()) << ").Path";
        for (size_t i = 1; i < words.size(); ++i) {
            output << ' ' << quotePowerShell(words[i]);
        }
        output << '\n';
        if (script.stopOnError) {
            output << "if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }\n";
        }
    }

    output << (script.endsWithAssignment ? "exit 0\n" : "exit $LASTEXITCODE\n");
}

} // namespace b2ps
