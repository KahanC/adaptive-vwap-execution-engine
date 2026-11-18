#include "execution/fill.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using execution::ExecutionFill;

int main() {
    int passed = 0;

    auto expect_valid = [&](const ExecutionFill& fill) {
        try {
            fill.validate();
            ++passed;
            return true;
        } catch (const std::invalid_argument& e) {
            std::cerr << "FAIL: Valid fill rejected: "
                      << e.what() << '\n';
            return false;
        }
    };

    auto expect_invalid = [&](const ExecutionFill& fill) {
        try {
            fill.validate();
        } catch (const std::invalid_argument&) {
            ++passed;
            return true;
        }

        std::cerr << "FAIL: Invalid fill accepted.\n";
        return false;
    };

    const ExecutionFill valid{15, 8000, 185.02, 0.005};

    if (!expect_valid(valid)) return 1;

    if (std::abs(valid.notional() - 1480160.0) > 1e-6) {
        std::cerr << "FAIL: Incorrect execution notional.\n";
        return 1;
    }
    ++passed;

    if (std::abs(valid.total_fees() - 40.0) > 1e-9) {
        std::cerr << "FAIL: Incorrect transaction fees.\n";
        return 1;
    }
    ++passed;

    if (!expect_invalid({-1, 8000, 185.02, 0.005}))
        return 1;

    if (!expect_invalid({15, 0, 185.02, 0.005}))
        return 1;

    if (!expect_invalid({15, 8000, -185.02, 0.005}))
        return 1;

    if (!expect_invalid({15, 8000, 185.02, -0.005}))
        return 1;

    if (!expect_invalid({
        15, 8000,
        std::numeric_limits<double>::quiet_NaN(),
        0.005
    })) return 1;

    std::cout << "PASS: " << passed
              << " execution fill scenarios.\n";

    return 0;
}
