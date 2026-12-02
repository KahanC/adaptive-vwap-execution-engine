#include "execution/benchmark.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace execution;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void close(double actual, double expected) {
    require(
        std::isfinite(actual) &&
        std::abs(actual - expected) < 1e-8,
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

BenchmarkScenario make_scenario() {
    return {
        {"AAPL", Side::Buy, 1000, 0, 4},
        {1.0, 1.0, 1.0, 1.0},
        {
            {{0, 99.98, 100.02, 200, 0.01},
             {0, 99.98, 100.02, 1000, 100, 0.01}},

            {{1, 99.98, 100.02, 200, 0.01},
             {1, 99.98, 100.02, 1000, 400, 0.01}},

            {{2, 99.98, 100.02, 200, 0.01},
             {2, 99.98, 100.02, 1000, 400, 0.01}},

            {{3, 99.98, 100.02, 200, 0.01},
             {3, 99.98, 100.02, 1000, 400, 0.01}}
        }
    };
}

void compare_fills(
    const std::vector<ExecutionFill>& a,
    const std::vector<ExecutionFill>& b
) {
    require(a.size() == b.size(),
            "Different fill counts");

    for (std::size_t i = 0; i < a.size(); ++i) {
        require(a[i].minute == b[i].minute,
                "Different fill timestamps");

        require(a[i].quantity == b[i].quantity,
                "Different fill quantities");

        close(a[i].price, b[i].price);
        close(a[i].fee_per_share, b[i].fee_per_share);
    }
}

int main() {
    int passed = 0;

    const auto run = [&](const std::string& name,
                         auto test) {
        try {
            test();
            ++passed;
            std::cout << "PASS: " << name << '\n';
        } catch (const std::exception& error) {
            std::cerr
                << "FAIL: " << name
                << ": " << error.what() << '\n';
            throw;
        }
    };

    BenchmarkConfig config;

    config.execution_constraints.max_participation_rate =
        0.5;

    config.execution_constraints.fee_per_share =
        0.005;

    config.execution_constraints.market_impact.coefficient =
        0.5;

    try {
        run("Buy-sell cost symmetry", [&] {
            auto buy = make_scenario();
            auto sell = buy;
            sell.parent.side = Side::Sell;

            const auto a = run_benchmark(buy, config);
            const auto b = run_benchmark(sell, config);

            for (std::size_t i = 0;
                 i < a.strategies.size(); ++i) {
                const auto& x = a.strategies[i].metrics;
                const auto& y = b.strategies[i].metrics;

                require(x.filled_quantity ==
                        y.filled_quantity,
                        "Asymmetric filled quantities");

                close(x.total_implementation_shortfall,
                      y.total_implementation_shortfall);

                close(x.implementation_shortfall_bps,
                      y.implementation_shortfall_bps);
            }
        });

        run("Deterministic reproducibility", [&] {
            const auto scenario = make_scenario();

            const auto a =
                run_benchmark(scenario, config);

            const auto b =
                run_benchmark(scenario, config);

            for (std::size_t i = 0;
                 i < a.strategies.size(); ++i) {
                compare_fills(
                    a.strategies[i].fills,
                    b.strategies[i].fills
                );

                close(
                    a.strategies[i].metrics
                        .implementation_shortfall_bps,
                    b.strategies[i].metrics
                        .implementation_shortfall_bps
                );
            }
        });

        run("Common execution constraints", [&] {
            const auto scenario = make_scenario();
            auto limited = config;

            limited.execution_constraints
                .max_participation_rate = 0.15;

            const auto result =
                run_benchmark(scenario, limited);

            for (const auto& strategy : result.strategies) {
                for (const auto& interval :
                     scenario.intervals) {
                    int filled = 0;

                    for (const auto& fill :
                         strategy.fills) {
                        if (fill.minute ==
                            interval.realized.minute) {
                            filled += fill.quantity;
                        }
                    }

                    const int capacity = std::min(
                        interval.realized.available_liquidity,
                        static_cast<int>(std::floor(
                            0.15 *
                            interval.realized.traded_volume
                        ))
                    );

                    require(filled <= capacity,
                            "Capacity violation");
                }

                require(
                    strategy.metrics.filled_quantity <= 550,
                    "Aggregate capacity violation"
                );
            }
        });

        run("Static backlog recovery", [&] {
            const auto scenario = make_scenario();

            auto enabled = config;
            auto disabled = config;

            enabled.static_carry_forward = true;
            disabled.static_carry_forward = false;

            const auto a =
                run_benchmark(scenario, enabled);

            const auto b =
                run_benchmark(scenario, disabled);

            require(
                a.strategies[0].metrics.filled_quantity ==
                    1000,
                "TWAP backlog recovery failed"
            );

            require(
                b.strategies[0].metrics.filled_quantity ==
                    850,
                "Unexpected TWAP fill without recovery"
            );

            compare_fills(
                a.strategies.back().fills,
                b.strategies.back().fills
            );
        });

        run("Benchmark-level causal prefix invariance", [&] {
            auto original = make_scenario();
            auto modified = original;

            modified.intervals[2].decision
                .observable_liquidity = 900;

            modified.intervals[2].realized
                .available_liquidity = 900;

            modified.intervals[3].decision
                .trailing_volatility = 0.5;

            modified.intervals[3].realized
                .volatility = 0.5;

            modified.intervals[3].realized
                .bid_price = 109.98;

            modified.intervals[3].realized
                .ask_price = 110.02;

            const auto a =
                run_benchmark(original, config);

            const auto b =
                run_benchmark(modified, config);

            const auto& x =
                a.strategies.back().causal_decisions;

            const auto& y =
                b.strategies.back().causal_decisions;

            for (std::size_t i = 0; i < 2; ++i) {
                require(
                    x[i].requested_quantity ==
                    y[i].requested_quantity,
                    "Future data changed prior requests"
                );

                require(
                    x[i].filled_quantity ==
                    y[i].filled_quantity,
                    "Future data changed prior fills"
                );

                require(
                    x[i].remaining_after ==
                    y[i].remaining_after,
                    "Future data changed prior inventory"
                );
            }
        });

        run("Invalid scenario rejection", [&] {
            auto scenario = make_scenario();

            scenario.historical_volume_profile.pop_back();

            require_invalid([&] {
                run_benchmark(scenario, config);
            });

            scenario = make_scenario();

            scenario.historical_volume_profile[0] = 0.0;

            require_invalid([&] {
                run_benchmark(scenario, config);
            });

            scenario = make_scenario();
            scenario.parent.quantity = 2;

            require_invalid([&] {
                run_benchmark(scenario, config);
            });

            scenario = make_scenario();
            scenario.intervals[1].decision.minute = 2;

            require_invalid([&] {
                run_benchmark(scenario, config);
            });
        });

        run("Invalid configuration rejection", [&] {
            const auto scenario = make_scenario();

            auto invalid = config;

            invalid.execution_constraints
                .max_participation_rate = 1.1;

            require_invalid([&] {
                run_benchmark(scenario, invalid);
            });

            invalid = config;
            invalid.offline_liquidity_sensitivity = -1.0;

            require_invalid([&] {
                run_benchmark(scenario, invalid);
            });

            invalid = config;

            invalid.execution_constraints
                .carry_forward_unfilled = true;

            require_invalid([&] {
                run_benchmark(scenario, invalid);
            });
        });

        run("Missing market VWAP with valid fills", [&] {
            const ParentOrder parent{
                "AAPL", Side::Buy, 1000, 0, 4
            };

            const auto result =
                calculate_benchmark_metrics(
                    parent,
                    {{0, 100, 100.1, 0.005}},
                    {100.0, 100.2, std::nullopt}
                );

            require(
                result.average_execution_price.has_value(),
                "Missing valid average execution price"
            );

            require(
                result.arrival_slippage_bps.has_value(),
                "Missing valid arrival slippage"
            );

            require(
                !result.vwap_slippage_bps.has_value(),
                "Undefined VWAP slippage was populated"
            );
        });

        run("Favorable residual inventory valuation", [&] {
            const ParentOrder parent{
                "AAPL", Side::Buy, 1000, 0, 4
            };

            const auto result =
                calculate_benchmark_metrics(
                    parent,
                    {},
                    {100.0, 99.0, std::nullopt}
                );

            close(result.residual_opportunity_cost,
                  -1000.0);

            close(result.implementation_shortfall_bps,
                  -100.0);

            close(result.completion_rate, 0.0);
        });

        run("Fee and shortfall reconciliation", [&] {
            const auto scenario = make_scenario();

            const auto result =
                run_benchmark(scenario, config);

            for (const auto& strategy :
                 result.strategies) {
                const auto& m = strategy.metrics;

                close(
                    m.total_fees,
                    static_cast<double>(
                        m.filled_quantity
                    ) * 0.005
                );

                close(
                    m.total_implementation_shortfall,
                    m.executed_shortfall +
                    m.residual_opportunity_cost
                );

                close(
                    m.implementation_shortfall_bps,
                    m.total_implementation_shortfall /
                    100000.0 * 10000.0
                );
            }
        });

        run("Nonconsecutive execution timestamps", [&] {
            auto scenario = make_scenario();

            scenario.parent.start_minute = 10;
            scenario.parent.end_minute = 30;

            for (std::size_t i = 0;
                 i < scenario.intervals.size(); ++i) {
                const int minute =
                    10 + static_cast<int>(i) * 5;

                scenario.intervals[i].decision.minute =
                    minute;

                scenario.intervals[i].realized.minute =
                    minute;
            }

            const auto result =
                run_benchmark(scenario, config);

            for (const auto& strategy :
                 result.strategies) {
                for (const auto& fill :
                     strategy.fills) {
                    require(
                        fill.minute >= 10 &&
                        fill.minute < 30 &&
                        (fill.minute - 10) % 5 == 0,
                        "Invalid execution timestamp"
                    );
                }
            }
        });

    } catch (const std::exception&) {
        return 1;
    }

    std::cout
        << "\nAll " << passed
        << " advanced benchmark tests passed.\n";

    return 0;
}
