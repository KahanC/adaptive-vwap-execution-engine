#include "execution/synthetic_market.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

using namespace execution;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void close(
    double actual,
    double expected,
    double tolerance = 1e-9
) {
    require(
        std::isfinite(actual) &&
        std::abs(actual - expected) <= tolerance,
        "Numerical mismatch: " +
        std::to_string(actual) + " vs " +
        std::to_string(expected)
    );
}

template <typename Function>
void require_invalid(Function function) {
    bool rejected = false;

    try {
        function();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    require(rejected, "Invalid input was accepted");
}

BenchmarkConfig make_benchmark_config() {
    BenchmarkConfig config;

    config.execution_constraints
        .max_participation_rate = 0.20;

    config.execution_constraints
        .fee_per_share = 0.005;

    config.execution_constraints
        .market_impact.coefficient = 0.5;

    config.causal_config
        .reference_liquidity = 400.0;

    return config;
}

const StrategyBenchmarkResult& find_strategy(
    const BenchmarkResult& result,
    BenchmarkStrategy strategy
) {
    for (const auto& entry : result.strategies) {
        if (entry.strategy == strategy) {
            return entry;
        }
    }

    throw std::runtime_error(
        "Missing benchmark strategy"
    );
}

void validate_execution_capacity(
    const BenchmarkScenario& scenario,
    const BenchmarkResult& result,
    const BenchmarkConfig& config
) {
    std::int64_t total_capacity = 0;

    std::map<int, int> capacity_by_minute;

    for (const auto& interval : scenario.intervals) {
        const auto& market = interval.realized;

        const int participation_capacity =
            static_cast<int>(
                std::floor(
                    config.execution_constraints
                        .max_participation_rate *
                    static_cast<double>(
                        market.traded_volume
                    )
                )
            );

        const int capacity = std::min(
            market.available_liquidity,
            participation_capacity
        );

        capacity_by_minute[market.minute] = capacity;

        total_capacity += capacity;
    }

    for (const auto& strategy : result.strategies) {
        std::map<int, std::int64_t> fills_by_minute;

        std::int64_t filled = 0;

        for (const auto& fill : strategy.fills) {
            fill.validate();

            require(
                capacity_by_minute.count(fill.minute) == 1,
                "Fill outside market horizon"
            );

            fills_by_minute[fill.minute] +=
                fill.quantity;

            filled += fill.quantity;
        }

        for (const auto& entry : fills_by_minute) {
            require(
                entry.second <=
                    capacity_by_minute.at(entry.first),
                "Aggregate interval capacity exceeded"
            );
        }

        require(
            filled <= total_capacity,
            "Aggregate market capacity exceeded"
        );

        require(
            filled == strategy.metrics.filled_quantity,
            "Filled quantity reconciliation failed"
        );

        require(
            filled + strategy.metrics.remaining_quantity ==
                scenario.parent.quantity,
            "Parent inventory conservation failed"
        );

        require(
            strategy.metrics.completion_rate >= 0.0 &&
            strategy.metrics.completion_rate <= 1.0,
            "Invalid completion rate"
        );

        require(
            std::isfinite(
                strategy.metrics
                    .implementation_shortfall_bps
            ),
            "Invalid implementation shortfall"
        );
    }
}

int main() {
    int passed = 0;

    const auto run = [&](const std::string& name,
                         auto test) {
        test();
        ++passed;
        std::cout << "PASS: " << name << '\n';
    };

    const auto benchmark_config =
        make_benchmark_config();

    const ParentOrder parent{
        "AAPL", Side::Buy, 50000, 60, 330
    };

    std::cout << std::fixed << std::setprecision(6);

    // 1. Multi-seed market validation.

    run("Multi-seed market invariants", [&] {
        constexpr std::uint64_t seeds = 100;

        std::int64_t intervals_checked = 0;

        for (std::uint64_t seed = 0;
             seed < seeds;
             ++seed) {

            SyntheticMarketConfig config;
            config.seed = seed;

            const auto path =
                generate_synthetic_market(config);

            require(
                path.intervals.size() == 390,
                "Invalid market session length"
            );

            for (const auto& interval :
                 path.intervals) {

                interval.validate();

                require(
                    interval.realized.available_liquidity
                        <= interval.realized.traded_volume,
                    "Invalid realized liquidity"
                );

                ++intervals_checked;
            }
        }

        std::cout
            << "  Seeds validated: " << seeds
            << "\n  Intervals validated: "
            << intervals_checked << '\n';
    });

    // 2. Benchmark every regime across multiple seeds.

    run("All-regime multi-seed benchmarking", [&] {
        int experiments = 0;
        int strategy_runs = 0;

        for (auto regime : {
            MarketRegime::Normal,
            MarketRegime::Volatile,
            MarketRegime::Illiquid,
            MarketRegime::Stressed
        }) {
            for (std::uint64_t seed = 0;
                 seed < 25;
                 ++seed) {

                SyntheticMarketConfig config;

                config.seed = seed;
                config.regime = regime;

                const auto path =
                    generate_synthetic_market(config);

                const auto scenario =
                    make_synthetic_benchmark_scenario(
                        parent, path
                    );

                const auto result =
                    run_benchmark(
                        scenario,
                        benchmark_config
                    );

                require(
                    result.strategies.size() == 4,
                    "Incorrect strategy count"
                );

                validate_execution_capacity(
                    scenario,
                    result,
                    benchmark_config
                );

                ++experiments;

                strategy_runs += static_cast<int>(
                    result.strategies.size()
                );
            }
        }

        std::cout
            << "  Market experiments: "
            << experiments
            << "\n  Strategy executions: "
            << strategy_runs << '\n';
    });

    // 3. Buy/sell symmetry in a constant-price market.

    run("Constant-price buy/sell symmetry", [&] {
        SyntheticMarketConfig config;

        config.annual_drift = 0.0;
        config.annual_volatility = 0.0;

        const auto path =
            generate_synthetic_market(config);

        auto sell = parent;
        sell.side = Side::Sell;

        const auto buy_result =
            run_benchmark(
                make_synthetic_benchmark_scenario(
                    parent, path
                ),
                benchmark_config
            );

        const auto sell_result =
            run_benchmark(
                make_synthetic_benchmark_scenario(
                    sell, path
                ),
                benchmark_config
            );

        for (std::size_t i = 0;
             i < buy_result.strategies.size();
             ++i) {

            const auto& a =
                buy_result.strategies[i].metrics;

            const auto& b =
                sell_result.strategies[i].metrics;

            require(
                a.filled_quantity == b.filled_quantity,
                "Directional fill mismatch"
            );

            close(
                a.total_implementation_shortfall,
                b.total_implementation_shortfall,
                1e-6
            );

            close(
                a.implementation_shortfall_bps,
                b.implementation_shortfall_bps
            );
        }
    });

    // 4. Entirely inaccessible liquidity.

    run("Full-session zero-liquidity market", [&] {
        SyntheticMarketConfig config;

        config.baseline_liquidity_fraction = 0.0;

        const auto path =
            generate_synthetic_market(config);

        const auto result =
            run_benchmark(
                make_synthetic_benchmark_scenario(
                    parent, path
                ),
                benchmark_config
            );

        for (const auto& strategy : result.strategies) {
            const auto& m = strategy.metrics;

            require(
                m.filled_quantity == 0 &&
                m.remaining_quantity == parent.quantity,
                "Unexpected zero-liquidity execution"
            );

            require(
                !m.average_execution_price.has_value(),
                "Execution price exists without fills"
            );

            close(m.total_fees, 0.0);
            close(m.executed_shortfall, 0.0);

            close(
                m.total_implementation_shortfall,
                m.residual_opportunity_cost
            );
        }
    });

    // 5. Strict participation limits.

    run("Strict aggregate participation constraints", [&] {
        const auto path =
            generate_synthetic_market();

        const auto scenario =
            make_synthetic_benchmark_scenario(
                parent, path
            );

        auto strict = benchmark_config;

        strict.execution_constraints
            .max_participation_rate = 0.01;

        const auto result =
            run_benchmark(scenario, strict);

        validate_execution_capacity(
            scenario,
            result,
            strict
        );
    });

    // 6. End-to-end causal isolation.

    run("End-to-end causal future-event isolation", [&] {
        const SyntheticMarketConfig config;

        const MarketEventSchedule events{
            {{150, MarketRegime::Stressed}},
            {{150, 180, 0.0}}
        };

        const auto baseline =
            generate_synthetic_market(config);

        const auto modified =
            generate_synthetic_market(config, events);

        const auto first =
            run_benchmark(
                make_synthetic_benchmark_scenario(
                    parent, baseline
                ),
                benchmark_config
            );

        const auto second =
            run_benchmark(
                make_synthetic_benchmark_scenario(
                    parent, modified
                ),
                benchmark_config
            );

        const auto& a = find_strategy(
            first,
            BenchmarkStrategy::CausalAdaptiveVWAP
        ).causal_decisions;

        const auto& b = find_strategy(
            second,
            BenchmarkStrategy::CausalAdaptiveVWAP
        ).causal_decisions;

        require(
            a.size() == b.size(),
            "Causal decision count mismatch"
        );

        bool event_checked = false;

        for (std::size_t i = 0; i < a.size(); ++i) {
            require(
                a[i].minute == b[i].minute,
                "Causal timestamp mismatch"
            );

            if (a[i].minute <= 150) {
                require(
                    a[i].remaining_before ==
                        b[i].remaining_before,
                    "Future event altered prior inventory"
                );

                require(
                    a[i].requested_quantity ==
                        b[i].requested_quantity,
                    "Future event altered causal request"
                );
            }

            if (a[i].minute < 150) {
                require(
                    a[i].filled_quantity ==
                        b[i].filled_quantity,
                    "Future event altered historical fills"
                );

                require(
                    a[i].remaining_after ==
                        b[i].remaining_after,
                    "Future event altered prior feedback"
                );
            }

            if (a[i].minute == 150) {
                require(
                    b[i].filled_quantity == 0,
                    "Shock interval produced a fill"
                );

                event_checked = true;
            }
        }

        require(
            event_checked,
            "Event-minute isolation was not tested"
        );
    });

    // 7. Deterministic full-session price evolution.

    run("Analytical full-session GBM drift", [&] {
        SyntheticMarketConfig config;

        config.annual_volatility = 0.0;
        config.annual_drift = 0.10;

        const auto path =
            generate_synthetic_market(config);

        const double expected =
            config.initial_price *
            std::exp(
                config.annual_drift *
                config.minute_time_step() *
                static_cast<double>(
                    config.trading_minutes_per_day
                )
            );

        close(
            path.intervals.back().realized.mid_price(),
            expected,
            1e-9
        );
    });

    // 8. Complete experiment reproducibility.

    run("Benchmark-level seeded reproducibility", [&] {
        const SyntheticMarketConfig config;

        const auto first =
            run_benchmark(
                make_synthetic_benchmark_scenario(
                    parent,
                    generate_synthetic_market(config)
                ),
                benchmark_config
            );

        const auto second =
            run_benchmark(
                make_synthetic_benchmark_scenario(
                    parent,
                    generate_synthetic_market(config)
                ),
                benchmark_config
            );

        for (std::size_t i = 0;
             i < first.strategies.size();
             ++i) {

            const auto& a = first.strategies[i];
            const auto& b = second.strategies[i];

            require(
                a.strategy == b.strategy &&
                a.fills.size() == b.fills.size(),
                "Benchmark structure mismatch"
            );

            require(
                a.metrics.filled_quantity ==
                    b.metrics.filled_quantity,
                "Benchmark quantity mismatch"
            );

            require(
                a.metrics.total_implementation_shortfall ==
                    b.metrics.total_implementation_shortfall,
                "Benchmark cost mismatch"
            );

            for (std::size_t j = 0;
                 j < a.fills.size();
                 ++j) {

                require(
                    a.fills[j].minute == b.fills[j].minute &&
                    a.fills[j].quantity == b.fills[j].quantity &&
                    a.fills[j].price == b.fills[j].price &&
                    a.fills[j].fee_per_share ==
                        b.fills[j].fee_per_share,
                    "Benchmark fill mismatch"
                );
            }
        }
    });

    // 9. Invalid event configurations.

    run("Invalid market event rejection", [&] {
        require_invalid([] {
            const MarketEventSchedule events{
                {{390, MarketRegime::Stressed}},
                {}
            };

            generate_synthetic_market({}, events);
        });

        require_invalid([] {
            const MarketEventSchedule events{
                {},
                {{100, 150, -0.5}}
            };

            generate_synthetic_market({}, events);
        });

        require_invalid([] {
            const MarketEventSchedule events{
                {
                    {100, MarketRegime::Volatile},
                    {100, MarketRegime::Stressed}
                },
                {}
            };

            generate_synthetic_market({}, events);
        });
    });

    // 10. Capacity-constrained completion bounds.

    run("Oversized parent-order capacity bounds", [&] {
        const ParentOrder oversized{
            "AAPL", Side::Buy, 1000000, 0, 390
        };

        const auto path =
            generate_synthetic_market();

        const auto scenario =
            make_synthetic_benchmark_scenario(
                oversized, path
            );

        const auto result =
            run_benchmark(
                scenario,
                benchmark_config
            );

        validate_execution_capacity(
            scenario,
            result,
            benchmark_config
        );

        for (const auto& strategy : result.strategies) {
            require(
                strategy.metrics.remaining_quantity > 0,
                "Oversized order unexpectedly completed"
            );
        }
    });

    std::cout
        << "\nAll " << passed
        << " advanced synthetic market checks passed.\n";

    return 0;
}
