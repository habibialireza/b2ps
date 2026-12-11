#include "b2ps.hpp"

#include <algorithm>
#include <cctype>
#include <istream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

using namespace std;

namespace b2ps {

bool isBlank(char ch) {
    return ch == ' ' || ch == '\t';
}

bool isPlain(char ch) {
    return isalnum(static_cast<unsigned char>(ch)) != 0 ||
           ch == '_' || ch == '-' || ch == '.' || ch == '/';
}

void validateExecutable(string_view name) {
    static const unordered_set<string_view> shellWords = {
        // Bash reserved words.
        "!", "[[", "]]", "{", "}", "case", "coproc", "do", "done", "elif", "else",
        "esac", "fi", "for", "function", "if", "in", "select", "then", "time", "until", "while",
        // Bash built-ins. An explicit path can still name an external executable.
        ".", ":", "[", "alias", "bg", "bind", "break", "builtin", "caller", "cd", "command",
        "compgen", "complete", "compopt", "continue", "declare", "dirs", "disown", "echo",
        "enable", "eval", "exec", "exit", "export", "false", "fc", "fg", "getopts", "hash",
        "help", "history", "jobs", "kill", "let", "local", "logout", "mapfile", "popd", "printf",
        "pushd", "pwd", "read", "readarray", "readonly", "return", "set", "shift", "shopt",
        "source", "suspend", "test", "times", "trap", "true", "type", "typeset", "ulimit",
        "umask", "unalias", "unset", "wait",
    };

    if (name.empty()) {
        throw runtime_error("expected an executable name");
    }
    if (shellWords.find(name) != shellWords.end()) {
        throw runtime_error("unsupported Bash keyword or builtin: " + string(name));
    }
    if (name.find_first_of("*?[`") != string_view::npos) {
        throw runtime_error("unsupported character in executable name or path");
    }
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
        name == "GROUPS" || name == "DIRSTACK" || name == "FUNCNAME" || name == "PIPESTATUS" ||
        name == "HISTCMD" ||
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

Script parseScript(istream& input) {
    Script script;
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
            script.endsWithAssignment = readAssignment(statement, script.localVariables);
            if (script.endsWithAssignment) {
                continue;
            }

            auto words = splitWords(statement, &script.localVariables);
            if (words.front() == "set") {
                if (!script.commands.empty() || !script.localVariables.empty() || script.stopOnError ||
                    words.size() != 2 || words[1] != "-e") {
                    throw runtime_error("only an initial 'set -e' is supported");
                }
                script.stopOnError = true;
                continue;
            }
            validateExecutable(words.front());
            if (find(words.begin() + 1, words.end(), "--%") != words.end()) {
                throw runtime_error("unsupported PowerShell stop-parsing argument: --%");
            }
            script.commands.push_back(move(words));
        }
        if (input.bad() || !input.eof()) {
            throw runtime_error("could not read input");
        }
        if (script.commands.empty()) {
            throw runtime_error("expected at least one command");
        }
    } catch (const runtime_error& error) {
        throw runtime_error(to_string(lineNumber) + ": " + error.what());
    }
    return script;
}

} // namespace b2ps
