#include "b2ps.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace std;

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

    try {
        const auto script = b2ps::parseScript(input);
        b2ps::writePowerShell(script, cout);
    } catch (const runtime_error& error) {
        cerr << argv[1] << ':' << error.what() << '\n';
        return 2;
    }

    cout.flush();
    if (!cout) {
        cerr << "b2ps: could not write output\n";
        return 2;
    }
    return 0;
}
