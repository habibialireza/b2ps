#pragma once

#include <functional>
#include <iosfwd>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace b2ps {

using namespace std;

using Variables = map<string, string, less<>>;

struct Script {
    vector<vector<string>> commands;
    Variables localVariables;
    bool stopOnError = false;
    bool endsWithAssignment = false;
};

void validateExecutable(string_view name);
vector<string> splitWords(string_view line, const Variables* variables);
bool readAssignment(string_view line, Variables& variables);
Script parseScript(istream& input);

string quotePowerShell(string_view word);
void writePowerShell(const Script& script, ostream& output);

} // namespace b2ps
