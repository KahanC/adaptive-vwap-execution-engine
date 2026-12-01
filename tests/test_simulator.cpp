#include "execution/simulator.hpp"
#include "execution/metrics.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace execution;

int main() {
    int passed = 0;

    const ParentOrder buy{
        "AAPL", Side::Buy, 1000, 0, 4
    };

    const ParentOrder sell{
        "AAPL", Side::Sell, 1000, 0, 4
    };

    const std::vector<MarketSnapshot> market{
        {0, 100.00, 100.04, 1000, 500, 0.01},
        {1, 100.10, 100.14, 1200, 600, 0.02},
        {2, 100.20, 100.24, 1100, 550, 0.01},
        {3, 100.30, 100.34, 1300, 650, 0.02}
    };

    const std::vector<ChildOrder> buy_schedule{
        {"AAPL", Side::Buy, 250, 0},
        {"AAPL", Side::Buy, 250, 1},
        {"AAPL", Side::Buy, 250, 2},
        {"AAPL", Side::Buy, 250, 3}
    };

    auto sell_schedule = buy_schedule;

    for (auto& child : sell_schedule) {
        child.side = Side::Sell;
    }

    const auto near = [](double a, double b) {
        return std::abs(a - b) < 1e-8;
    };

    const auto expect_invalid =
        [&](const auto& operation) {
            try {
                operation();
            } catch (const std::invalid_argument&) {
                ++passed;
                return true;
            }

            std::cerr
                << "FAIL: Expected invalid_argument\n";
            return false;
        };

    // 1. Buy orders execute at the ask.
    const auto buy_fills = simulate_execution(
        buy, buy_schedule, market, 0.005
    );

    if (buy_fills.size() != buy_schedule.size()) {
        std::cerr << "FAIL: Incorrect fill count\n";
        return 1;
    }

    for (std::size_t i = 0; i < buy_fills.size(); ++i) {
        if (!near(buy_fills[i].price,
                  market[i].ask_price)) {
            std::cerr << "FAIL: Buy execution price\n";
            return 1;
        }
    }
    ++passed;

    // 2. Sell orders execute at the bid.
    const auto sell_fills = simulate_execution(
        sell, sell_schedule, market, 0.005
    );

    if (sell_fills.size() != sell_schedule.size()) {
        std::cerr << "FAIL: Sell fill count\n";
        return 1;
    }

    for (std::size_t i = 0; i < sell_fills.size(); ++i) {
        if (!near(sell_fills[i].price,
                  market[i].bid_price)) {
            std::cerr << "FAIL: Sell execution price\n";
            return 1;
        }
    }
    ++passed;

    // 3. Quantity conservation and timestamps.
    int total_quantity = 0;

    for (std::size_t i = 0; i < buy_fills.size(); ++i) {
        const auto& fill = buy_fills[i];

        total_quantity += fill.quantity;

        if (fill.quantity != buy_schedule[i].quantity ||
            fill.minute != buy_schedule[i].scheduled_minute) {
            std::cerr << "FAIL: Fill quantity or time\n";
            return 1;
        }
    }

    if (total_quantity != buy.quantity) {
        std::cerr << "FAIL: Quantity conservation\n";
        return 1;
    }
    ++passed;

    // 4. Transaction fee calculation.
    double total_fees = 0.0;

    for (const auto& fill : buy_fills) {
        if (!near(fill.fee_per_share, 0.005)) {
            std::cerr << "FAIL: Fee per share\n";
            return 1;
        }

        total_fees += fill.total_fees();
    }

    if (!near(total_fees, 5.0)) {
        std::cerr << "FAIL: Total transaction fees\n";
        return 1;
    }
    ++passed;

    // 5. Integration with execution metrics.
    const auto buy_metrics = calculate_metrics(
        buy, buy_fills, 100.00
    );

    if (buy_metrics.filled_quantity != 1000 ||
        !near(buy_metrics.average_price, 100.19) ||
        !near(buy_metrics.total_fees, 5.0) ||
        !near(buy_metrics.slippage_bps, 19.0) ||
        !near(buy_metrics.executed_shortfall, 195.0)) {
        std::cerr << "FAIL: Buy execution metrics\n";
        return 1;
    }
    ++passed;

    // 6. Sell-side slippage direction.
    const auto sell_metrics = calculate_metrics(
        sell, sell_fills, 100.00
    );

    if (!near(sell_metrics.average_price, 100.15) ||
        !near(sell_metrics.slippage_bps, -15.0) ||
        !near(sell_metrics.executed_shortfall, -145.0)) {
        std::cerr << "FAIL: Sell execution metrics\n";
        return 1;
    }
    ++passed;

    // 7. Reject missing market snapshots.
    auto missing_market = market;
    missing_market.pop_back();

    if (!expect_invalid([&] {
        simulate_execution(
            buy, buy_schedule, missing_market
        );
    })) return 1;

    // 8. Reject negative transaction fees.
    if (!expect_invalid([&] {
        simulate_execution(
            buy, buy_schedule, market, -0.01
        );
    })) return 1;

    // 9. Reject non-finite transaction fees.
    if (!expect_invalid([&] {
        simulate_execution(
            buy, buy_schedule, market,
            std::numeric_limits<double>::infinity()
        );
    })) return 1;

    // 10. Reject empty schedules.
    if (!expect_invalid([&] {
        simulate_execution(buy, {}, market);
    })) return 1;

    // 11. Reject schedules exceeding parent quantity.
    auto excessive_schedule = buy_schedule;
    excessive_schedule[0].quantity = 500;

    if (!expect_invalid([&] {
        simulate_execution(
            buy, excessive_schedule, market
        );
    })) return 1;

    // 12. Reject mismatched order sides.
    if (!expect_invalid([&] {
        simulate_execution(
            buy, sell_schedule, market
        );
    })) return 1;

    std::cout << "PASS: " << passed
              << " execution simulator scenarios.\n";

    return 0;
}
