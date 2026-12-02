#include "execution/benchmark.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace execution;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

int main() {
    const BenchmarkScenario scenario{
        {"AAPL", Side::Buy, 1000, 0, 4},

        {1.0, 2.0, 3.0, 2.0},

        {
            {{0, 99.98, 100.02, 100, 0.01},
             {0, 99.98, 100.02, 1000, 100, 0.01}},

            {{1, 100.08, 100.12, 300, 0.02},
             {1, 100.08, 100.12, 1600, 300, 0.02}},

            {{2, 100.18, 100.22, 500, 0.01},
             {2, 100.18, 100.22, 2400, 500, 0.01}},

            {{3, 100.38, 100.42, 200, 0.03},
             {3, 100.38, 100.42, 1200, 200, 0.03}}
        }
    };

    BenchmarkConfig config;

    config.execution_constraints = {
        0.25,
        0.005,
        MarketImpactConfig{0.5},
        false
    };

    const auto result =
        run_benchmark(scenario, config);

    require(result.strategies.size() == 4,
            "Expected four benchmark strategies");

    require(
        std::abs(result.prices.arrival_price - 100.0) < 1e-8,
        "Incorrect arrival benchmark"
    );

    require(
        std::abs(result.prices.terminal_price - 100.4) < 1e-8,
        "Incorrect terminal benchmark"
    );

    require(
        result.prices.market_vwap.has_value(),
        "Missing market VWAP proxy"
    );

    const double expected_vwap =
        (100.0 * 1000.0 +
         100.1 * 1600.0 +
         100.2 * 2400.0 +
         100.4 * 1200.0) / 6200.0;

    require(
        std::abs(
            result.prices.market_vwap.value() -
            expected_vwap
        ) < 1e-8,
        "Incorrect market VWAP proxy"
    );

    std::cout << std::fixed << std::setprecision(4);

    std::cout
        << "Arrival midpoint: "
        << result.prices.arrival_price
        << "\nTerminal midpoint: "
        << result.prices.terminal_price
        << "\nMarket VWAP proxy: "
        << result.prices.market_vwap.value()
        << "\n\n";

    std::cout
        << std::left
        << std::setw(25) << "Strategy"
        << std::right
        << std::setw(9) << "Filled"
        << std::setw(10) << "Residual"
        << std::setw(13) << "Completion%"
        << std::setw(13) << "IS (bps)"
        << std::setw(13) << "Fees"
        << '\n';

    int offline_count = 0;

    for (const auto& entry : result.strategies) {
        const auto& m = entry.metrics;

        require(
            m.filled_quantity + m.remaining_quantity ==
                scenario.parent.quantity,
            "Quantity conservation failed"
        );

        require(
            m.completion_rate >= 0.0 &&
            m.completion_rate <= 1.0,
            "Invalid completion rate"
        );

        require(
            std::isfinite(m.implementation_shortfall_bps),
            "Invalid implementation shortfall"
        );

        if (entry.uses_future_information) {
            ++offline_count;

            require(
                entry.strategy ==
                BenchmarkStrategy::OfflineAdaptiveVWAP,
                "Incorrect hindsight classification"
            );
        }

        std::cout
            << std::left
            << std::setw(25) << strategy_name(entry.strategy)
            << std::right
            << std::setw(9) << m.filled_quantity
            << std::setw(10) << m.remaining_quantity
            << std::setw(13) << m.completion_rate * 100.0
            << std::setw(13) << m.implementation_shortfall_bps
            << std::setw(13) << m.total_fees
            << '\n';
    }

    require(offline_count == 1,
            "Expected exactly one hindsight strategy");

    require(
        result.strategies.back().causal_decisions.size() == 4,
        "Missing causal decision trace"
    );

    // Entirely illiquid market.
    auto illiquid = scenario;

    for (auto& interval : illiquid.intervals) {
        interval.decision.observable_liquidity = 0;
        interval.realized.available_liquidity = 0;
        interval.realized.traded_volume = 0;
    }

    const auto empty_result =
        run_benchmark(illiquid, config);

    require(
        !empty_result.prices.market_vwap.has_value(),
        "Zero-volume VWAP must be undefined"
    );

    for (const auto& entry : empty_result.strategies) {
        require(entry.metrics.filled_quantity == 0,
                "Unexpected fill in illiquid market");

        require(entry.metrics.remaining_quantity == 1000,
                "Incorrect illiquid residual inventory");

        require(
            !entry.metrics.average_execution_price.has_value(),
            "Zero-fill average price must be undefined"
        );

        require(
            std::abs(
                entry.metrics.implementation_shortfall_bps -
                40.0
            ) < 1e-8,
            "Incorrect zero-fill implementation shortfall"
        );
    }

    std::cout
        << "\nPASS: Four-strategy integration"
        << "\nPASS: Common benchmark prices"
        << "\nPASS: Quantity conservation"
        << "\nPASS: Hindsight classification"
        << "\nPASS: Entirely illiquid market"
        << "\nUnified benchmark smoke test passed.\n";
}
