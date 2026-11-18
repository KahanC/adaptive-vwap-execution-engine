#include "execution/order.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>

using execution::ParentOrder;
using execution::Side;

int main() {
    // Valid order should pass.
    ParentOrder valid{"AAPL", Side::Buy, 100000, 0, 60};
    valid.validate();

    // Empty symbol should fail.
    ParentOrder empty_symbol{"", Side::Buy, 100000, 0, 60};
    bool rejected = false;

    try {
        empty_symbol.validate();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    assert(rejected);

    // Zero quantity should fail.
    ParentOrder zero_quantity{"AAPL", Side::Sell, 0, 0, 60};
    rejected = false;

    try {
        zero_quantity.validate();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    assert(rejected);

    // Invalid execution window should fail.
    ParentOrder invalid_window{"AAPL", Side::Buy, 100000, 60, 30};
    rejected = false;

    try {
        invalid_window.validate();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    assert(rejected);

    std::cout << "PASS: ParentOrder validation tests.\n";
    return 0;
}
