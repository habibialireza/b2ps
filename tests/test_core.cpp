#include "b2ps.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace std;

namespace {

b2ps::Script parse(string_view source) {
    istringstream input{string(source)};
    return b2ps::parseScript(input);
}

string render(const b2ps::Script& script) {
    ostringstream output;
    b2ps::writePowerShell(script, output);
    return output.str();
}

size_t countExitGuards(string_view output) {
    const string_view guard = "if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }";
    size_t count = 0;
    for (size_t pos = output.find(guard); pos != string_view::npos;
         pos = output.find(guard, pos + guard.size())) {
        ++count;
    }
    return count;
}

bool endsWith(string_view text, string_view suffix) {
    return text.size() >= suffix.size() && text.substr(text.size() - suffix.size()) == suffix;
}

} // namespace

TEST_CASE("Quoted Bash words preserve argument boundaries", "[words]") {
    const vector<string> expected = {"python3", "two words", "", "a|b", "three words"};
    CHECK(b2ps::splitWords("\tpython3  'two words' '' 'a|b' \"three words\"  ", nullptr) == expected);
}

TEST_CASE("Word splitting handles blank input and the final word", "[words]") {
    CHECK(b2ps::splitWords("", nullptr).empty());
    CHECK(b2ps::splitWords(" \t ", nullptr).empty());

    const vector<string> expected = {"python3", "last"};
    CHECK(b2ps::splitWords("python3 last", nullptr) == expected);
}

TEST_CASE("Unsupported operators and malformed quotes are rejected", "[words]") {
    CHECK_THROWS_WITH(b2ps::splitWords("python3 | other", nullptr), "unsupported token");
    CHECK_THROWS_WITH(b2ps::splitWords("python3 'unfinished", nullptr), "unterminated single quote");
    CHECK_THROWS_WITH(b2ps::splitWords("python3 \"unfinished", nullptr), "unterminated double quote");
    CHECK_THROWS_WITH(b2ps::splitWords("python3 'left'right", nullptr),
                      "expected a space or tab after the word");
}

TEST_CASE("Invalid bytes are rejected inside quoted words", "[words]") {
    const string withNul = string("python3 'left") + '\0' + "right'";
    CHECK_THROWS_WITH(b2ps::splitWords(withNul, nullptr), "expected printable ASCII or a tab");
    CHECK_THROWS_WITH(b2ps::splitWords("python3 'left\rright'", nullptr),
                      "expected printable ASCII or a tab");
    CHECK_THROWS_WITH(b2ps::splitWords("python3 'caf\xC3\xA9'", nullptr),
                      "expected printable ASCII or a tab");
}

TEST_CASE("A long quoted value stays one argument", "[words]") {
    const string argument(64 * 1024, 'x');
    const vector<string> expected = {"python3", argument};
    CHECK(b2ps::splitWords("python3 '" + argument + "'", nullptr) == expected);
}

TEST_CASE("Standalone assignments store literal values", "[assignments]") {
    b2ps::Variables variables;
    CHECK_FALSE(b2ps::readAssignment("python3 script.py", variables));
    REQUIRE(b2ps::readAssignment("LABEL='first kit'", variables));
    REQUIRE(b2ps::readAssignment("EMPTY=", variables));

    const b2ps::Variables expected = {{"LABEL", "first kit"}, {"EMPTY", ""}};
    CHECK(variables == expected);
}

TEST_CASE("An environment-prefix assignment is rejected", "[assignments]") {
    b2ps::Variables variables;
    CHECK_THROWS_WITH(b2ps::readAssignment("LABEL=value python3", variables),
                      "assignment must stand alone on its line");
}

TEST_CASE("Quoted variable references use the value at each command", "[variables]") {
    b2ps::Variables variables{{"LABEL", "first kit"}, {"label", "third"}, {"EMPTY", ""}};
    const auto firstCall = b2ps::splitWords("python3 \"$LABEL\"", &variables);
    REQUIRE(b2ps::readAssignment("LABEL=second", variables));
    const auto secondCall =
        b2ps::splitWords("python3 \"${LABEL}\" \"$label\" \"$EMPTY\" '$LABEL'", &variables);

    const vector<string> expectedFirst = {"python3", "first kit"};
    const vector<string> expectedSecond = {"python3", "second", "third", "", "$LABEL"};
    CHECK(firstCall == expectedFirst);
    CHECK(secondCall == expectedSecond);
}

TEST_CASE("Variables must be defined and occupy a whole argument", "[variables]") {
    const b2ps::Variables variables{{"LABEL", "kit"}};
    CHECK_THROWS_WITH(b2ps::splitWords("python3 \"$MISSING\"", &variables),
                      "variable used before assignment: MISSING");
    CHECK_THROWS_WITH(b2ps::splitWords("python3 \"$LABEL/path\"", &variables),
                      "expected a whole quoted variable argument");
}

TEST_CASE("Executable names and assignment values must be literal", "[variables]") {
    b2ps::Variables variables{{"PROGRAM", "python3"}};
    CHECK_THROWS_WITH(b2ps::splitWords("\"$PROGRAM\" first", &variables),
                      "expected a literal or a whole quoted variable argument");
    CHECK_THROWS_WITH(b2ps::readAssignment("COPY=\"$PROGRAM\"", variables),
                      "expected a literal or a whole quoted variable argument");
}

TEST_CASE("Executable validation allows native names and paths", "[executables]") {
    CHECK_NOTHROW(b2ps::validateExecutable("python3"));
    CHECK_NOTHROW(b2ps::validateExecutable("/usr/bin/echo"));
}

TEST_CASE("Executable validation rejects shell words and ambiguous names", "[executables]") {
    CHECK_THROWS_WITH(b2ps::validateExecutable("echo"), "unsupported Bash keyword or builtin: echo");
    CHECK_THROWS_WITH(b2ps::validateExecutable("if"), "unsupported Bash keyword or builtin: if");
    CHECK_THROWS_WITH(b2ps::validateExecutable(""), "expected an executable name");
    CHECK_THROWS_WITH(b2ps::validateExecutable("tool*"), "unsupported character in executable name or path");
}

TEST_CASE("A leading set -e keeps commands in source order", "[parser]") {
    const auto script = parse("# wrapper\n\nset -e\npython3 first\n/usr/bin/echo 'second call'");
    const vector<vector<string>> expected = {{"python3", "first"}, {"/usr/bin/echo", "second call"}};
    CHECK(script.stopOnError);
    CHECK_FALSE(script.endsWithAssignment);
    CHECK(script.commands == expected);
}

TEST_CASE("Only one initial set -e directive is supported", "[parser]") {
    CHECK_THROWS_WITH(parse("set -u\npython3 first\n"), "1: only an initial 'set -e' is supported");
    CHECK_THROWS_WITH(parse("# wrapper\npython3 first\nset -e\n"),
                      "3: only an initial 'set -e' is supported");
    CHECK_THROWS_WITH(parse("set -e\n\n# another directive follows\nset -e\npython3 first\n"),
                      "4: only an initial 'set -e' is supported");
}

TEST_CASE("The parser reports physical lines for invalid tokens", "[parser]") {
    CHECK_THROWS_WITH(parse("# wrapper\npython3 | other\n"), "2: unsupported token");
}

TEST_CASE("Only an exact resolved stop-parsing argument is rejected", "[parser]") {
    CHECK_THROWS_WITH(parse("python3 '--%' 'a b' end\n"),
                      "1: unsupported PowerShell stop-parsing argument: --%");
    CHECK_THROWS_WITH(parse("FLAG='--%'\npython3 before \"$FLAG\"\n"),
                      "2: unsupported PowerShell stop-parsing argument: --%");

    const auto script = parse("UNUSED='--%'\npython3 'x--%' '--%x'\n");
    const vector<vector<string>> expected = {{"python3", "x--%", "--%x"}};
    CHECK(script.commands == expected);
}

TEST_CASE("The script retains every assigned name for the runtime environment check", "[variables]") {
    const auto script = parse("FIRST=one\npython3 run\nLAST=\nFIRST=two\n");
    const b2ps::Variables expected = {{"FIRST", "two"}, {"LAST", ""}};
    CHECK(script.localVariables == expected);
}

TEST_CASE("CRLF input preserves commands and the final assignment", "[parser]") {
    const auto script = parse("python3 first\r\nLABEL=done\r\n# trailing comment\r\n");
    const vector<vector<string>> expected = {{"python3", "first"}};
    CHECK(script.commands == expected);
    CHECK(script.endsWithAssignment);
}

TEST_CASE("A script needs at least one native command", "[parser]") {
    CHECK_THROWS_WITH(parse(""), "0: expected at least one command");
    CHECK_THROWS_WITH(parse("# wrapper\n"), "1: expected at least one command");
    CHECK_THROWS_WITH(parse("# wrapper\nLABEL=kit"), "2: expected at least one command");
}

TEST_CASE("A failed input stream is reported as a read error", "[parser]") {
    istringstream input;
    input.setstate(ios::badbit | ios::eofbit);
    CHECK_THROWS_WITH(b2ps::parseScript(input), "0: could not read input");
}

TEST_CASE("PowerShell literals preserve apostrophes and empty arguments", "[emitter]") {
    CHECK(b2ps::quotePowerShell("It's $literal") == "'It''s $literal'");
    CHECK(b2ps::quotePowerShell("") == "''");
}

TEST_CASE("PowerShell emits a guard per command only in fail-fast mode", "[emitter]") {
    b2ps::Script script;
    script.commands = {{"python3", "first"}, {"python3", "second"}};
    CHECK(countExitGuards(render(script)) == 0);

    script.stopOnError = true;
    CHECK(countExitGuards(render(script)) == script.commands.size());
}

TEST_CASE("PowerShell emits the status of the final Bash statement", "[emitter]") {
    b2ps::Script script;
    script.commands = {{"python3", "first"}};
    CHECK(endsWith(render(script), "\nexit $LASTEXITCODE\n"));

    script.endsWithAssignment = true;
    CHECK(endsWith(render(script), "\nexit 0\n"));
}
