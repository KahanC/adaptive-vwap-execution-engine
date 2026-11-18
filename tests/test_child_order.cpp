#include "execution/order.hpp"

#include <iostream>
#include <stdexcept>

using execution::ChildOrder;
using execution::ParentOrder;
using execution::Side;

int main() {
    const ParentOrder parent{"AAPL", Side::Buy, 100000, 0, 60};
    int passed = 0;

    auto expect_valid = [&](const ChildOrder& child) {
        try {
            child.validate_against(parent);
            ++passed;
        } catch (const std::invalid_argument& e) {
            std::cerr << "FAIL: Valid order rejected: "
                      << e.what() << '\n';
            return false;
        }
        return true;
    };

    auto expect_invalid = [&](const ChildOrder& child) {
        try {
            child.validate_against(parent);
        } catch (const std::invalid_argument&) {
            ++passed;
            return true;
        }

        std::cerr << "FAIL: Invalid order accepted.\n";
        return false;
    };

    if (!expect_valid({"AAPL", Side::Buy, 25000, 15})) return 1;
    if (!expect_invalid({"MSFT", Side::Buy, 25000, 15})) return 1;
    if (!expect_invalid({"AAPL", Side::Sell, 25000, 15})) return 1;
    if (!expect_invalid({"AAPL", Side::Buy, 0, 15})) return 1;
    if (!expect_invalid({"AAPL", Side::Buy, 150000, 15})) return 1;
    if (!expect_invalid({"AAPL", Side::Buy, 25000, 60})) return 1;

    std::cout << "PASS: " << passed
              << " ChildOrder validation scenarios.\n";

    return 0;
}
