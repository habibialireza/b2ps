#include <cctype>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace std;

bool isBlank(char ch) {
    return ch == ' ' || ch == '\t';
}

bool isPlain(char ch) {
    return isalnum(static_cast<unsigned char>(ch)) != 0 ||
           ch == '_' || ch == '-' || ch == '.' || ch == '/';
}

vector<string> splitWords(string_view line) {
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

        if (line[pos] == '\'') {
            const auto start = ++pos;
            const auto end = line.find('\'', start);
            if (end == string_view::npos) {
                throw runtime_error("unterminated single quote");
            }
            words.emplace_back(line.substr(start, end - start));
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

    vector<string> words;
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
            if (!words.empty()) {
                throw runtime_error("expected exactly one command");
            }
            words = splitWords(line);
            if (words.front().empty()) {
                throw runtime_error("expected an executable name");
            }
        }
        if (!input.eof()) {
            throw runtime_error("could not read input");
        }
        if (words.empty()) {
            throw runtime_error("expected one command");
        }
    } catch (const runtime_error& error) {
        cerr << argv[1] << ':' << lineNumber << ": " << error.what() << '\n';
        return 2;
    }

    cout << "$ErrorActionPreference = 'Stop'\n"
                 "$PSNativeCommandUseErrorActionPreference = $false\n"
                 "$PSNativeCommandArgumentPassing = 'Standard'\n"
                 "&";
    for (const auto& word : words) {
        cout << ' ' << quotePowerShell(word);
    }
    cout << "\nexit $LASTEXITCODE\n";
    return 0;
}
