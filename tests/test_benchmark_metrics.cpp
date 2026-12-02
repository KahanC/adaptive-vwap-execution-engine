#include "execution/benchmark_metrics.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace execution;

void check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void close(double actual, double expected) {
    if (!std::isfinite(actual) ||
        std::abs(actual - expected) > 1e-8) {
        throw std::runtime_error(
            "Expected " + std::to_string(expected) +
            ", received " + std::to_string(actual)
        );
    }
}

void print_result(
    const std::string& name,
    const BenchmarkMetrics& result
) {
    std::cout
        << name
        << " | Filled: " << result.filled_quantity
        << " | Remaining: " << result.remaining_quantity
        << " | Executed IS: " << result.executed_shortfall
        << " | Residual IS: "
        << result.residual_opportunity_cost
        << " | Total IS: "
        << result.total_implementation_shortfall
        << " | IS bps: "
        << result.implementation_shortfall_bps
        << '\n';
}

int main() {
    const ParentOrder buy{
        "AAPL", Side::Buy, 1000, 0, 4
    };

    const ParentOrder sell{
        "AAPL", Side::Sell, 1000, 0, 4
    };

    const BenchmarkPrices buy_prices{
        100.0, 100.2, 100.1
    };

    const BenchmarkPrices sell_prices{
        100.0, 99.8, 99.9
    };

    const auto full = calculate_benchmark_metrics(
        buy,
        {
            {0, 400, 100.10, 0.005},
            {1, 600, 100.20, 0.005}
        },
        buy_prices
    );

    close(full.executed_shortfall, 165.0);
    close(full.residual_opportunity_cost, 0.0);
    close(full.total_implementation_shortfall, 165.0);
    close(full.implementation_shortfall_bps, 16.5);
    close(full.completion_rate, 1.0);
    close(full.average_execution_price.value(), 100.16);

    close(
        full.vwap_slippage_bps.value(),
        (100.16 - 100.1) / 100.1 * 10000.0
    );

    print_result("Full buy", full);

    const auto partial = calculate_benchmark_metrics(
        buy,
        {{0, 400, 100.10, 0.005}},
        buy_prices
    );

    close(partial.executed_shortfall, 42.0);
    close(partial.residual_opportunity_cost, 120.0);
    close(partial.total_implementation_shortfall, 162.0);
    close(partial.implementation_shortfall_bps, 16.2);
    close(partial.completion_rate, 0.4);

    print_result("Partial buy", partial);

    const auto partial_sell = calculate_benchmark_metrics(
        sell,
        {{0, 400, 99.90, 0.005}},
        sell_prices
    );

    close(partial_sell.executed_shortfall, 42.0);
    close(partial_sell.residual_opportunity_cost, 120.0);
    close(partial_sell.total_implementation_shortfall, 162.0);
    close(partial_sell.implementation_shortfall_bps, 16.2);

    print_result("Partial sell", partial_sell);

    const auto empty = calculate_benchmark_metrics(
        buy, {}, buy_prices
    );

    close(empty.completion_rate, 0.0);
    close(empty.executed_shortfall, 0.0);
    close(empty.residual_opportunity_cost, 200.0);
    close(empty.total_implementation_shortfall, 200.0);
    close(empty.implementation_shortfall_bps, 20.0);

    check(
        !empty.average_execution_price.has_value() &&
        !empty.arrival_slippage_bps.has_value() &&
        !empty.vwap_slippage_bps.has_value(),
        "Zero-fill metrics must remain undefined"
    );

    print_result("Zero fills", empty);

    const std::vector<MarketSnapshot> market{
        {0, 99.99, 100.01, 1000, 200, 0.01},
        {1, 100.99, 101.01, 3000, 200, 0.01},
        {2, 199.99, 200.01, 0, 0, 0.01},
        {4, 499.99, 500.01, 1000, 200, 0.01}
    };

    const auto vwap =
        calculate_market_vwap_proxy(buy, market);

    check(vwap.has_value(), "Missing market VWAP");
    close(vwap.value(), 100.75);

    std::cout
        << "Market VWAP proxy: " << vwap.value()
        << '\n';

    const std::vector<MarketSnapshot> zero_volume{
        {0, 99.99, 100.01, 0, 0, 0.01}
    };

    check(
        !calculate_market_vwap_proxy(
            buy, zero_volume
        ).has_value(),
        "Zero-volume VWAP must remain undefined"
    );

    std::cout
        << "Zero-volume VWAP: correctly undefined\n"
        << "Benchmark metrics smoke test passed.\n";
}
