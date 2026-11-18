#include "execution/schedule.hpp"

#include <iostream>
#include <stdexcept>
#include <vector>

using execution::ChildOrder;
using execution::ParentOrder;
using execution::Side;
using execution::validate_schedule;

int main() {
    const ParentOrder parent{"AAPL", Side::Buy, 100000, 0, 60};

    const std::vector<ChildOrder> valid{
        {"AAPL", Side::Buy, 25000, 0},
        {"AAPL", Side::Buy, 30000, 15},
        {"AAPL", Side::Buy, 20000, 30},
        {"AAPL", Side::Buy, 25000, 45}
    };

    try {
        validate_schedule(parent, valid);
    } catch (const std::invalid_argument& e) {
        std::cerr << "FAIL: Valid schedule rejected: "
                  << e.what() << '\n';
        return 1;
    }

    auto excessive = valid;
    excessive.push_back({"AAPL", Side::Buy, 10000, 50});

    try {
        validate_schedule(parent, excessive);
        std::cerr << "FAIL: Over-allocated schedule accepted.\n";
        return 1;
    } catch (const std::invalid_argument&) {
        // Expected rejection.
    }

    const std::vector<ChildOrder> partial{
        {"AAPL", Side::Buy, 25000, 10}
    };

    try {
        validate_schedule(parent, partial);
        validate_schedule(parent, {});
    } catch (const std::invalid_argument& e) {
        std::cerr << "FAIL: Partial or empty schedule rejected: "
                  << e.what() << '\n';
        return 1;
    }

    std::cout << "PASS: 4 schedule validation scenarios.\n";
    return 0;
}
