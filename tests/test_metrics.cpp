#include "execution/metrics.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace execution;

void check_close(double actual, double expected) {
    if (std::abs(actual - expected) > 1e-8) {
        throw std::runtime_error("Numerical assertion failed");
    }
}

int main() {
    int scenarios = 0;

    // Scenario 1: Buy-side execution
    ParentOrder buy{"AAPL", Side::Buy, 10000, 0, 60};

    std::vector<ExecutionFill> buy_fills{
        {10, 4000, 100.10, 0.005},
        {20, 6000, 100.20, 0.005}
    };

    const auto buy_metrics =
        calculate_metrics(buy, buy_fills, 100.00);

    if (buy_metrics.filled_quantity != 10000) {
        throw std::runtime_error("Incorrect filled quantity");
    }

    check_close(buy_metrics.average_price, 100.16);
    check_close(buy_metrics.total_notional, 1001600.0);
    check_close(buy_metrics.total_fees, 50.0);
    check_close(buy_metrics.slippage_bps, 16.0);
    check_close(buy_metrics.executed_shortfall, 1650.0);
    ++scenarios;

    // Scenario 2: Sell-side execution
    ParentOrder sell{"AAPL", Side::Sell, 10000, 0, 60};

    std::vector<ExecutionFill> sell_fills{
        {10, 4000, 99.90, 0.005},
        {20, 6000, 99.80, 0.005}
    };

    const auto sell_metrics =
        calculate_metrics(sell, sell_fills, 100.00);

    check_close(sell_metrics.average_price, 99.84);
    check_close(sell_metrics.slippage_bps, 16.0);
    check_close(sell_metrics.executed_shortfall, 1650.0);
    ++scenarios;

    // Scenario 3: Favorable execution
    std::vector<ExecutionFill> favorable{
        {10, 10000, 99.90, 0.005}
    };

    const auto favorable_metrics =
        calculate_metrics(buy, favorable, 100.00);

    check_close(favorable_metrics.slippage_bps, -10.0);
    check_close(favorable_metrics.executed_shortfall, -950.0);
    ++scenarios;

    // Scenario 4: Partial execution
    std::vector<ExecutionFill> partial{
        {10, 4000, 100.10, 0.005}
    };

    const auto partial_metrics =
        calculate_metrics(buy, partial, 100.00);

    if (partial_metrics.filled_quantity != 4000) {
        throw std::runtime_error("Incorrect partial fill quantity");
    }

    check_close(partial_metrics.executed_shortfall, 420.0);
    ++scenarios;

    // Scenario 5: Reject overfills
    bool rejected = false;

    try {
        std::vector<ExecutionFill> overfill{
            {10, 11000, 100.10, 0.005}
        };
        calculate_metrics(buy, overfill, 100.00);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    if (!rejected) {
        throw std::runtime_error("Overfill was not rejected");
    }
    ++scenarios;

    // Scenario 6: Reject invalid benchmark
    rejected = false;

    try {
        calculate_metrics(buy, buy_fills, 0.0);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    if (!rejected) {
        throw std::runtime_error("Invalid benchmark was accepted");
    }
    ++scenarios;

    std::cout << "PASS: " << scenarios
              << " execution metrics scenarios.\n";

    return 0;
}
