
#include "execution/adaptive_vwap.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using execution::ChildOrder;
using execution::MarketSnapshot;
using execution::ParentOrder;
using execution::Side;
using execution::generate_adaptive_vwap_schedule;

int main() {
    int passed = 0;

    const ParentOrder parent{
        "AAPL", Side::Buy, 1000, 0, 4
    };

    const std::vector<double> volume_profile{
        1.0, 1.0, 1.0, 1.0
    };

    const std::vector<MarketSnapshot> snapshots{
        {0, 100.00, 100.04, 1000, 100, 0.01},
        {1, 100.00, 100.04, 1000, 400, 0.01},
        {2, 100.00, 100.04, 1000, 100, 0.01},
        {3, 100.00, 100.04, 1000, 400, 0.01}
    };

    const auto schedule = generate_adaptive_vwap_schedule(
        parent, volume_profile, snapshots
    );

    if (schedule.size() != 4) {
        std::cerr << "FAIL: Incorrect schedule length\n";
        return 1;
    }
    ++passed;

    int total = 0;

    for (std::size_t i = 0; i < schedule.size(); ++i) {
        total += schedule[i].quantity;

        if (schedule[i].quantity <= 0 ||
            schedule[i].scheduled_minute != static_cast<int>(i)) {
            std::cerr << "FAIL: Invalid child order\n";
            return 1;
        }
    }

    if (total != parent.quantity) {
        std::cerr << "FAIL: Quantity not conserved\n";
        return 1;
    }
    ++passed;

    if (!(schedule[1].quantity > schedule[0].quantity &&
          schedule[3].quantity > schedule[2].quantity)) {
        std::cerr << "FAIL: Liquidity adjustment incorrect\n";
        return 1;
    }
    ++passed;

    auto volatile_snapshots = snapshots;
    volatile_snapshots[1].volatility = 10.0;

    const auto volatile_schedule =
        generate_adaptive_vwap_schedule(
            parent, volume_profile, volatile_snapshots
        );

    if (!(volatile_schedule[1].quantity < schedule[1].quantity)) {
        std::cerr << "FAIL: Volatility adjustment incorrect\n";
        return 1;
    }
    ++passed;

    auto invalid_snapshots = snapshots;
    invalid_snapshots[2].minute = 1;

    bool rejected = false;

    try {
        generate_adaptive_vwap_schedule(
            parent, volume_profile, invalid_snapshots
        );
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    if (!rejected) {
        std::cerr << "FAIL: Invalid timestamps accepted\n";
        return 1;
    }
    ++passed;

    std::cout << "PASS: " << passed
              << " adaptive VWAP scenarios.\n";

    return 0;
}
