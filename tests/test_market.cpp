#include "execution/market.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using execution::MarketSnapshot;

int main() {
    const MarketSnapshot valid{
        15, 184.98, 185.02, 50000, 8000, 0.002
    };

    int passed = 0;

    auto expect_valid = [&](const MarketSnapshot& snapshot) {
        try {
            snapshot.validate();
            ++passed;
            return true;
        } catch (const std::invalid_argument& e) {
            std::cerr << "FAIL: Valid snapshot rejected: "
                      << e.what() << '\n';
            return false;
        }
    };

    auto expect_invalid = [&](const MarketSnapshot& snapshot) {
        try {
            snapshot.validate();
        } catch (const std::invalid_argument&) {
            ++passed;
            return true;
        }

        std::cerr << "FAIL: Invalid snapshot accepted.\n";
        return false;
    };

    if (!expect_valid(valid)) return 1;

    if (std::abs(valid.mid_price() - 185.00) > 1e-9) {
        std::cerr << "FAIL: Incorrect mid-price.\n";
        return 1;
    }
    ++passed;

    if (std::abs(valid.spread() - 0.04) > 1e-9) {
        std::cerr << "FAIL: Incorrect spread.\n";
        return 1;
    }
    ++passed;

    if (!expect_invalid({15, 185.02, 184.98, 50000, 8000, 0.002}))
        return 1;

    if (!expect_invalid({15, 184.98, 185.02, -1, 8000, 0.002}))
        return 1;

    if (!expect_invalid({15, 184.98, 185.02, 50000, -1, 0.002}))
        return 1;

    if (!expect_invalid({15, 184.98, 185.02, 50000, 8000, -0.01}))
        return 1;

    if (!expect_invalid({
        15,
        std::numeric_limits<double>::quiet_NaN(),
        185.02,
        50000,
        8000,
        0.002
    })) return 1;

    std::cout << "PASS: " << passed
              << " market data validation scenarios.\n";

    return 0;
}
