#include "../src/protocol.h"
#include <iostream>
#include <string>
int main() {
    std::string line;
    std::getline(std::cin, line);
    auto n = check_frame(line.c_str());
    if (n == 0) return 1;
    std::cout << n << '\n';
}
