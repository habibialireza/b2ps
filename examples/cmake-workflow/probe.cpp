#include <fstream>

using namespace std;

int main() {
    ofstream result("workflow-result.txt");
    result << "b2ps-cmake-probe-ok\n";
    result.close();
    return result ? 0 : 1;
}
