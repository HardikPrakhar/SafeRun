#include <iostream>
#include <string>

int main() {
    const std::string block(4096, 'X');

    for (int i = 0; i < 1024; ++i) {
        std::cout << block;
    }

    return 0;
}
