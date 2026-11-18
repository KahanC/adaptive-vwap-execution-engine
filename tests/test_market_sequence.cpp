#include "execution/market_sequence.hpp"

#include <iostream>
#include <stdexcept>
#include <vector>

using execution::MarketSnapshot;
using execution::validate_market_sequence;

int main() {
    int passed = 0;

    auto expect_valid = [&](const std::vector<MarketSnapshot>& data) {
        try {
            validate_market_sequence(data);
            ++passed;
            return true;
        } catch (const std::invalid_argument& e) {
            std::cerr << "FAIL: Valid sequence rejected: "
                      << e.what() << '\n';
            return false;
        }
    };

    auto expect_invalid = [&](const std::vector<MarketSnapshot>& data) {
        try {
            validate_market_sequence(data);
        } catch (const std::invalid_argument&) {
            ++passed;
            return true;
        }

        std::cerr << "FAIL: Invalid sequence accepted.\n";
        return false;
    };

    const MarketSnapshot m0{0, 100.00, 100.04, 10000, 2000, 0.001};
    const MarketSnapshot m1{1, 100.01, 100.05, 12000, 2500, 0.001};
    const MarketSnapshot m3{3, 100.03, 100.07, 9000, 1800, 0.002};

    if (!expect_valid({m0, m1, m3})) return 1;
    if (!expect_valid({m0, m3})) return 1;
    if (!expect_valid({})) return 1;

    if (!expect_invalid({m0, m1, m1})) return 1;
    if (!expect_invalid({m3, m1, m0})) return 1;

    const MarketSnapshot bad{
        2, 101.00, 100.00, 10000, 2000, 0.001
    };

    if (!expect_invalid({m0, bad, m3})) return 1;

    std::cout << "PASS: " << passed
              << " market sequence validation scenarios.\n";

    return 0;
}
