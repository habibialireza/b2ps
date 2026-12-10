#include <cctype>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace std;

using Variables = map<string, string, less<>>;

bool isBlank(char ch) {
    return ch == ' ' || ch == '\t';
}

bool isPlain(char ch) {
    return isalnum(static_cast<unsigned char>(ch)) != 0 ||
           ch == '_' || ch == '-' || ch == '.' || ch == '/';
}

bool isVariableName(string_view name) {
    if (name.empty() || (name.front() != '_' &&
                         isalpha(static_cast<unsigned char>(name.front())) == 0)) {
        return false;
    }
    for (unsigned char ch : name) {
        if (ch != '_' && isalnum(ch) == 0) {
            return false;
        }
    }
    return true;
}

string readDoubleQuoted(string_view value, const Variables* variables) {
    if (value.find_first_of("$\\`") == string_view::npos) {
        return string(value);
    }
    if (value.front() != '$' || variables == nullptr) {
        throw runtime_error("expected a literal or a whole quoted variable argument");
    }

    auto name = value.substr(1);
    if (name.size() >= 2 && name.front() == '{' && name.back() == '}') {
        name = name.substr(1, name.size() - 2);
    }
    if (!isVariableName(name)) {
        throw runtime_error("expected a whole quoted variable argument");
    }
    const auto variable = variables->find(name);
    if (variable == variables->end()) {
        throw runtime_error("variable used before assignment: " + string(name));
    }
    return variable->second;
}

vector<string> splitWords(string_view line, const Variables* variables) {
    for (unsigned char ch : line) {
        if ((ch < 32 && ch != '\t') || ch >= 127) {
            throw runtime_error("expected printable ASCII or a tab");
        }
    }

    vector<string> words;
    size_t pos = 0;
    while (pos < line.size()) {
        if (isBlank(line[pos])) {
            ++pos;
            continue;
        }

        if (line[pos] == '\'' || line[pos] == '"') {
            const char quote = line[pos];
            const auto start = ++pos;
            const auto end = line.find(quote, start);
            if (end == string_view::npos) {
                throw runtime_error(quote == '\'' ? "unterminated single quote" :
                                                         "unterminated double quote");
            }
            const auto value = line.substr(start, end - start);
            if (quote == '\'') {
                words.emplace_back(value);
            } else {
                // The executable name and assignment values must be literal.
                words.push_back(readDoubleQuoted(value, words.empty() ? nullptr : variables));
            }
            pos = end + 1;
        } else {
            const auto start = pos;
            while (pos < line.size() && isPlain(line[pos])) {
                ++pos;
            }
            if (start == pos) {
                throw runtime_error("unsupported token");
            }
            words.emplace_back(line.substr(start, pos - start));
        }

        if (pos < line.size() && !isBlank(line[pos])) {
            throw runtime_error("expected a space or tab after the word");
        }
    }
    return words;
}

bool readAssignment(string_view line, Variables& variables) {
    const auto equals = line.find('=');
    if (equals == string_view::npos || !isVariableName(line.substr(0, equals))) {
        return false;
    }

    const auto name = line.substr(0, equals);
    if (name == "PATH" || name == "IFS" || name == "_" || name == "RANDOM" ||
        name == "SRANDOM" || name == "SECONDS" || name == "LINENO" || name == "SHELLOPTS" ||
        name == "EPOCHSECONDS" || name == "EPOCHREALTIME" || name == "UID" || name == "EUID" ||
        name == "PPID" || name.substr(0, 4) == "BASH") {
        throw runtime_error("expected a script-local variable name");
    }

    const auto value = line.substr(equals + 1);
    if (!value.empty() && isBlank(value.front()) &&
        value.find_first_not_of(" \t") != string_view::npos) {
        throw runtime_error("assignment must stand alone on its line");
    }
    auto words = splitWords(value, nullptr);
    if (words.size() > 1) {
        throw runtime_error("assignment must stand alone on its line");
    }
    variables.insert_or_assign(string(name), words.empty() ? "" : move(words.front()));
    return true;
}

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

int main(int argc, char* argv[]) {
    if (argc != 2) {
        cerr << "Usage: b2ps INPUT.sh\n";
        return 2;
    }

    ifstream input(argv[1]);
    if (!input) {
        cerr << argv[1] << ": cannot open input\n";
        return 2;
    }

    vector<vector<string>> commands;
    Variables variables;
    bool stopOnError = false;
    bool endsWithAssignment = false;
    string line;
    size_t lineNumber = 0;
    try {
        while (getline(input, line)) {
            ++lineNumber;
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            const auto first = line.find_first_not_of(" \t");
            if (first == string::npos || line[first] == '#') {
                continue;
            }
            const auto statement = string_view(line).substr(first);
            endsWithAssignment = readAssignment(statement, variables);
            if (endsWithAssignment) {
                continue;
            }
            auto words = splitWords(statement, &variables);
            if (words.front().empty()) {
                throw runtime_error("expected an executable name");
            }
            if (words.front() == "set") {
                if (!commands.empty() || !variables.empty() || stopOnError ||
                    words.size() != 2 || words[1] != "-e") {
                    throw runtime_error("only an initial 'set -e' is supported");
                }
                stopOnError = true;
                continue;
            }
            commands.push_back(move(words));
        }
        if (!input.eof()) {
            throw runtime_error("could not read input");
        }
        if (commands.empty()) {
            throw runtime_error("expected at least one command");
        }
    } catch (const runtime_error& error) {
        cerr << argv[1] << ':' << lineNumber << ": " << error.what() << '\n';
        return 2;
    }

    cout << "$ErrorActionPreference = 'Stop'\n"
                 "$PSNativeCommandUseErrorActionPreference = $false\n"
                 "$PSNativeCommandArgumentPassing = 'Standard'\n";
    for (const auto& words : commands) {
        cout << '&';
        for (const auto& word : words) {
            cout << ' ' << quotePowerShell(word);
        }
        cout << '\n';
        if (stopOnError) {
            cout << "if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }\n";
        }
    }
    cout << (endsWithAssignment ? "exit 0\n" : "exit $LASTEXITCODE\n");
    return 0;
}
