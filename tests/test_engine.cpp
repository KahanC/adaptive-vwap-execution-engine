#include <iostream>

int main() {
    constexpr int parent_quantity = 100000;
    constexpr int child_quantity = 25000;

    if (parent_quantity <= 0) {
        std::cerr << "FAIL: Parent quantity must be positive.\n";
        return 1;
    }

    if (child_quantity <= 0 || child_quantity > parent_quantity) {
        std::cerr << "FAIL: Invalid child order quantity.\n";
        return 1;
    }

    std::cout << "PASS: Basic order quantity invariants.\n";
    return 0;
}
