
#include "execution/adaptive_vwap.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using execution::MarketSnapshot;
using execution::ParentOrder;
using execution::Side;
using execution::generate_adaptive_vwap_schedule;

int main() {
    int passed = 0;

    const ParentOrder parent{"AAPL", Side::Buy, 1000, 0, 4};
    const std::vector<double> profile{1.0, 1.0, 1.0, 1.0};

    const std::vector<MarketSnapshot> market{
        {0, 100.0, 100.04, 1000, 100, 0.01},
        {1, 100.0, 100.04, 1000, 400, 0.01},
        {2, 100.0, 100.04, 1000, 100, 0.01},
        {3, 100.0, 100.04, 1000, 400, 0.01}
    };

    auto expect_invalid = [&](const auto& operation) {
        try {
            operation();
        } catch (const std::invalid_argument&) {
            ++passed;
            return true;
        }

        std::cerr << "FAIL: Expected invalid_argument\n";
        return false;
    };

    // 1. Reject zero total liquidity.
    auto no_liquidity = market;
    for (auto& snapshot : no_liquidity) {
        snapshot.available_liquidity = 0;
    }

    if (!expect_invalid([&] {
        generate_adaptive_vwap_schedule(
            parent, profile, no_liquidity);
    })) return 1;

    // 2. Skip a zero-liquidity interval and conserve quantity.
    auto partial_liquidity = market;
    partial_liquidity[1].available_liquidity = 0;

    const auto partial_schedule = generate_adaptive_vwap_schedule(
        parent, profile, partial_liquidity
    );

    int partial_total = 0;
    bool scheduled_at_zero_liquidity = false;

    for (const auto& child : partial_schedule) {
        if (child.quantity <= 0) {
            std::cerr << "FAIL: Nonpositive child quantity\n";
            return 1;
        }

        if (child.scheduled_minute == 1) {
            scheduled_at_zero_liquidity = true;
        }

        partial_total += child.quantity;
    }

    if (scheduled_at_zero_liquidity ||
        partial_schedule.size() != 3 ||
        partial_total != parent.quantity) {
        std::cerr << "FAIL: Zero-liquidity interval handling\n";
        return 1;
    }

    ++passed;

    // 3. Accept zero volatility and conserve quantity.
    auto zero_volatility = market;
    for (auto& snapshot : zero_volatility) {
        snapshot.volatility = 0.0;
    }

    const auto zero_vol_schedule =
        generate_adaptive_vwap_schedule(
            parent, profile, zero_volatility);

    int total = 0;
    for (const auto& child : zero_vol_schedule) {
        if (child.quantity <= 0) {
            std::cerr << "FAIL: Nonpositive child quantity\n";
            return 1;
        }
        total += child.quantity;
    }

    if (zero_vol_schedule.size() != profile.size() ||
        total != parent.quantity) {
        std::cerr << "FAIL: Zero-volatility schedule invalid\n";
        return 1;
    }
    ++passed;

    // 4. Reject negative liquidity sensitivity.
    if (!expect_invalid([&] {
        generate_adaptive_vwap_schedule(
            parent, profile, market, -1.0, 1.0);
    })) return 1;

    // 5. Reject non-finite volatility sensitivity.
    if (!expect_invalid([&] {
        generate_adaptive_vwap_schedule(
            parent, profile, market, 1.0,
            std::numeric_limits<double>::infinity());
    })) return 1;

    // 6. Reject NaN volume weights.
    auto invalid_profile = profile;
    invalid_profile[0] =
        std::numeric_limits<double>::quiet_NaN();

    if (!expect_invalid([&] {
        generate_adaptive_vwap_schedule(
            parent, invalid_profile, market);
    })) return 1;

    // 7. Reject market snapshots with mismatched minutes.
    auto wrong_times = market;
    wrong_times[2].minute = 3;

    if (!expect_invalid([&] {
        generate_adaptive_vwap_schedule(
            parent, profile, wrong_times);
    })) return 1;

// 8. Allocate all shares to the only liquid interval.
auto single_liquid = no_liquidity;
single_liquid[2].available_liquidity = 400;

const auto single_schedule =
    generate_adaptive_vwap_schedule(
        parent, profile, single_liquid);

if (single_schedule.size() != 1 ||
    single_schedule[0].quantity != parent.quantity ||
    single_schedule[0].scheduled_minute != 2) {
    std::cerr << "FAIL: Single liquid interval\n";
    return 1;
}
++passed;

// 9. Preserve timestamps across sparse liquidity.
auto sparse_market = market;
sparse_market[0].available_liquidity = 0;
sparse_market[2].available_liquidity = 0;

const auto sparse_schedule =
    generate_adaptive_vwap_schedule(
        parent, profile, sparse_market);

if (sparse_schedule.size() != 2 ||
    sparse_schedule[0].scheduled_minute != 1 ||
    sparse_schedule[1].scheduled_minute != 3 ||
    sparse_schedule[0].quantity <= 0 ||
    sparse_schedule[1].quantity <= 0 ||
    sparse_schedule[0].quantity +
        sparse_schedule[1].quantity != parent.quantity) {
    std::cerr << "FAIL: Sparse liquidity timestamps\n";
    return 1;
}
++passed;

// 10. Zero sensitivity must not bypass liquidity checks.
const auto insensitive_schedule =
    generate_adaptive_vwap_schedule(
        parent, profile, sparse_market, 0.0, 0.0);

if (insensitive_schedule.size() != 2 ||
    insensitive_schedule[0].scheduled_minute != 1 ||
    insensitive_schedule[1].scheduled_minute != 3 ||
    insensitive_schedule[0].quantity <= 0 ||
    insensitive_schedule[1].quantity <= 0 ||
    insensitive_schedule[0].quantity +
        insensitive_schedule[1].quantity != parent.quantity) {
    std::cerr << "FAIL: Zero liquidity sensitivity\n";
    return 1;
}
++passed;

// 11. Handle normalized weight underflow safely.
const std::vector<double> extreme_profile{
    1e-300, 1e300, 1e-300, 1e-300
};

const auto extreme_schedule =
    generate_adaptive_vwap_schedule(
        parent, extreme_profile, market, 0.0, 0.0);

if (extreme_schedule.size() != 1 ||
    extreme_schedule[0].scheduled_minute != 1 ||
    extreme_schedule[0].quantity != parent.quantity) {
    std::cerr << "FAIL: Extreme weight normalization\n";
    return 1;
}
++passed;

    std::cout << "PASS: " << passed
              << " adaptive VWAP edge-case scenarios.\n";

    return 0;
}
