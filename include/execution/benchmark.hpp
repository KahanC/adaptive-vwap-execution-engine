#pragma once

#include "execution/twap.hpp"
#include "execution/vwap.hpp"
#include "execution/adaptive_vwap.hpp"
#include "execution/causal_simulator.hpp"
#include "execution/benchmark_metrics.hpp"

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace execution {

enum class BenchmarkStrategy {
    TWAP,
    VWAP,
    OfflineAdaptiveVWAP,
    CausalAdaptiveVWAP
};

inline const char* strategy_name(BenchmarkStrategy strategy) {
    switch (strategy) {
        case BenchmarkStrategy::TWAP:
            return "TWAP";

        case BenchmarkStrategy::VWAP:
            return "VWAP";

        case BenchmarkStrategy::OfflineAdaptiveVWAP:
            return "Offline Adaptive VWAP";

        case BenchmarkStrategy::CausalAdaptiveVWAP:
            return "Causal Adaptive VWAP";
    }

    throw std::invalid_argument(
        "Unknown benchmark strategy"
    );
}

struct BenchmarkConfig {
    ExecutionConstraints execution_constraints{};

    CausalAdaptiveVWAPConfig causal_config{};

    double offline_liquidity_sensitivity = 1.0;
    double offline_volatility_sensitivity = 1.0;

    bool static_carry_forward = true;

    void validate() const {
        execution_constraints.validate();
        causal_config.validate();

        if (execution_constraints.carry_forward_unfilled) {
            throw std::invalid_argument(
                "Use benchmark static_carry_forward setting"
            );
        }

        if (!std::isfinite(offline_liquidity_sensitivity) ||
            offline_liquidity_sensitivity < 0.0 ||
            !std::isfinite(offline_volatility_sensitivity) ||
            offline_volatility_sensitivity < 0.0) {
            throw std::invalid_argument(
                "Invalid offline adaptive sensitivities"
            );
        }
    }
};

struct BenchmarkScenario {
    ParentOrder parent;

    std::vector<double> historical_volume_profile;

    std::vector<CausalMarketInterval> intervals;

    void validate() const {
        parent.validate();

        if (parent.side != Side::Buy &&
            parent.side != Side::Sell) {
            throw std::invalid_argument(
                "Invalid benchmark order side"
            );
        }

        const std::size_t n = intervals.size();

        const int duration =
            parent.end_minute - parent.start_minute;

        if (n == 0 ||
            n != historical_volume_profile.size() ||
            n > static_cast<std::size_t>(duration) ||
            n > static_cast<std::size_t>(parent.quantity)) {
            throw std::invalid_argument(
                "Invalid common benchmark horizon"
            );
        }

        for (std::size_t i = 0; i < n; ++i) {
            const double weight =
                historical_volume_profile[i];

            if (!std::isfinite(weight) || weight <= 0.0) {
                throw std::invalid_argument(
                    "Invalid historical volume weight"
                );
            }

            intervals[i].validate();

            const int expected_minute =
                parent.start_minute +
                static_cast<int>(
                    (static_cast<long long>(i) * duration) /
                    static_cast<long long>(n)
                );

            if (intervals[i].decision.minute !=
                expected_minute) {
                throw std::invalid_argument(
                    "Invalid benchmark interval timestamp"
                );
            }
        }
    }
};

struct StrategyBenchmarkResult {
    BenchmarkStrategy strategy;

    bool uses_future_information = false;

    std::vector<ExecutionFill> fills;

    BenchmarkMetrics metrics;

    std::vector<ChildOrder> static_schedule;

    std::vector<CausalExecutionRecord> causal_decisions;
};

struct BenchmarkResult {
    BenchmarkPrices prices;

    std::vector<StrategyBenchmarkResult> strategies;
};

inline BenchmarkResult run_benchmark(
    const BenchmarkScenario& scenario,
    const BenchmarkConfig& config = {}
) {
    scenario.validate();
    config.validate();

    const auto& parent = scenario.parent;
    const auto& profile =
        scenario.historical_volume_profile;

    std::vector<MarketSnapshot> realized;
    realized.reserve(scenario.intervals.size());

    bool has_realized_liquidity = false;

    for (const auto& interval : scenario.intervals) {
        realized.push_back(interval.realized);

        if (interval.realized.available_liquidity > 0) {
            has_realized_liquidity = true;
        }
    }

    // Arrival uses the first observable midpoint.
    // Terminal valuation uses the final realized midpoint.
    const BenchmarkPrices prices{
        scenario.intervals.front().decision.mid_price(),
        realized.back().mid_price(),
        calculate_market_vwap_proxy(parent, realized)
    };

    prices.validate();

    BenchmarkResult result{prices, {}};
    result.strategies.reserve(4);

    auto static_constraints =
        config.execution_constraints;

    static_constraints.carry_forward_unfilled =
        config.static_carry_forward;

    const auto add_static_strategy = [&](
        BenchmarkStrategy strategy,
        std::vector<ChildOrder> schedule
    ) {
        StrategyBenchmarkResult entry{};

        entry.strategy = strategy;

        entry.uses_future_information =
            strategy ==
            BenchmarkStrategy::OfflineAdaptiveVWAP;

        // An entirely illiquid market is a valid
        // zero-execution outcome for the offline strategy.
        if (!schedule.empty()) {
            auto simulation =
                simulate_constrained_execution(
                    parent,
                    schedule,
                    realized,
                    static_constraints
                );

            entry.fills = std::move(simulation.fills);
        }

        entry.metrics = calculate_benchmark_metrics(
            parent,
            entry.fills,
            prices
        );

        entry.static_schedule = std::move(schedule);

        result.strategies.push_back(std::move(entry));
    };

    add_static_strategy(
        BenchmarkStrategy::TWAP,
        generate_twap_schedule(
            parent,
            static_cast<int>(profile.size())
        )
    );

    add_static_strategy(
        BenchmarkStrategy::VWAP,
        generate_vwap_schedule(parent, profile)
    );

    std::vector<ChildOrder> offline_schedule;

    if (has_realized_liquidity) {
        offline_schedule =
            generate_adaptive_vwap_schedule(
                parent,
                profile,
                realized,
                config.offline_liquidity_sensitivity,
                config.offline_volatility_sensitivity
            );
    }

    add_static_strategy(
        BenchmarkStrategy::OfflineAdaptiveVWAP,
        std::move(offline_schedule)
    );

    auto causal_simulation =
        simulate_causal_execution(
            parent,
            profile,
            scenario.intervals,
            config.causal_config,
            config.execution_constraints
        );

    StrategyBenchmarkResult causal{};

    causal.strategy =
        BenchmarkStrategy::CausalAdaptiveVWAP;

    causal.uses_future_information = false;

    causal.fills = std::move(causal_simulation.fills);

    causal.causal_decisions =
        std::move(causal_simulation.decisions);

    causal.metrics = calculate_benchmark_metrics(
        parent,
        causal.fills,
        prices
    );

    result.strategies.push_back(std::move(causal));

    return result;
}

} // namespace execution
