#include "execution/synthetic_market.hpp"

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

void close(
    double actual,
    double expected,
    double tolerance = 1e-10
) {
    require(
        std::isfinite(actual) &&
        std::abs(actual - expected) <= tolerance,
        "Numerical mismatch: " +
        std::to_string(actual) + " vs " +
        std::to_string(expected)
    );
}

void compare_decisions(
    const DecisionMarketSnapshot& a,
    const DecisionMarketSnapshot& b
) {
    require(a.minute == b.minute,
            "Decision timestamp mismatch");

    close(a.bid_price, b.bid_price);
    close(a.ask_price, b.ask_price);

    require(
        a.observable_liquidity ==
        b.observable_liquidity,
        "Observable liquidity mismatch"
    );

    close(
        a.trailing_volatility,
        b.trailing_volatility
    );
}

void compare_realizations(
    const MarketSnapshot& a,
    const MarketSnapshot& b
) {
    require(a.minute == b.minute,
            "Realized timestamp mismatch");

    close(a.bid_price, b.bid_price);
    close(a.ask_price, b.ask_price);
    close(a.volatility, b.volatility);

    require(a.traded_volume == b.traded_volume,
            "Realized volume mismatch");

    require(
        a.available_liquidity ==
        b.available_liquidity,
        "Realized liquidity mismatch"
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

int main() {
    int passed = 0;

    const auto run = [&](const std::string& name,
                         auto test) {
        test();
        ++passed;
        std::cout << "PASS: " << name << '\n';
    };

    const SyntheticMarketConfig config;

    const MarketEventSchedule events{
        {
            {120, MarketRegime::Volatile},
            {180, MarketRegime::Stressed},
            {240, MarketRegime::Illiquid},
            {300, MarketRegime::Normal}
        },
        {
            {190, 220, 0.0},
            {260, 280, 0.2}
        }
    };

    const auto path =
        generate_synthetic_market(config, events);

    std::cout << std::fixed << std::setprecision(6);

    run("Full-session market generation", [&] {
        require(path.intervals.size() == 390,
                "Incorrect market path length");

        require(path.records.size() == 390,
                "Incorrect diagnostic record count");

        require(
            path.historical_volume_profile.size() == 390,
            "Incorrect historical profile length"
        );

        close(
            path.intervals.front().decision.mid_price(),
            config.initial_price
        );

        require(path.seed == config.seed,
                "Incorrect recorded random seed");
    });

    run("Market invariants and timestamps", [&] {
        for (std::size_t i = 0;
             i < path.intervals.size(); ++i) {

            const auto& interval = path.intervals[i];

            interval.validate();

            require(
                interval.decision.minute ==
                    static_cast<int>(i),
                "Invalid decision timestamp"
            );

            require(
                interval.realized.minute ==
                    static_cast<int>(i),
                "Invalid realization timestamp"
            );

            require(
                interval.realized.available_liquidity <=
                    interval.realized.traded_volume,
                "Liquidity exceeds market volume"
            );
        }
    });

    run("Full-path seeded reproducibility", [&] {
        const auto repeated =
            generate_synthetic_market(config, events);

        for (std::size_t i = 0;
             i < path.intervals.size(); ++i) {

            compare_decisions(
                path.intervals[i].decision,
                repeated.intervals[i].decision
            );

            compare_realizations(
                path.intervals[i].realized,
                repeated.intervals[i].realized
            );
        }
    });

    run("Different-seed path diversity", [&] {
        auto different_config = config;
        different_config.seed = 43;

        const auto different =
            generate_synthetic_market(
                different_config, events
            );

        bool found_difference = false;

        for (std::size_t i = 0;
             i < path.intervals.size(); ++i) {

            if (path.intervals[i].realized.mid_price() !=
                different.intervals[i].realized.mid_price()) {
                found_difference = true;
                break;
            }
        }

        require(found_difference,
                "Different seeds produced identical paths");
    });

    run("Sequential observable state propagation", [&] {
        for (std::size_t i = 1;
             i < path.intervals.size(); ++i) {

            const auto& previous =
                path.intervals[i - 1].realized;

            const auto& current =
                path.intervals[i].decision;

            close(current.bid_price, previous.bid_price);
            close(current.ask_price, previous.ask_price);

            require(
                current.observable_liquidity ==
                    previous.available_liquidity,
                "Observable liquidity is not lagged"
            );
        }
    });

    run("Causal EWMA reconstruction", [&] {
        EWMAVolatility estimator(
            config.minute_volatility(),
            config.volatility_ewma_decay
        );

        for (std::size_t i = 0;
             i < path.intervals.size(); ++i) {

            close(
                path.intervals[i].decision
                    .trailing_volatility,
                estimator.volatility()
            );

            estimator.update(
                path.records[i].realized_log_return
            );
        }
    });

    run("Price path return reconciliation", [&] {
        for (std::size_t i = 0;
             i < path.intervals.size(); ++i) {

            const auto& interval = path.intervals[i];

            const double reconstructed_return =
                std::log(
                    interval.realized.mid_price() /
                    interval.decision.mid_price()
                );

            close(
                reconstructed_return,
                path.records[i].realized_log_return,
                1e-12
            );
        }
    });

    run("Future-event isolation and causal prefix", [&] {
        const MarketEventSchedule future_events{
            {
                {150, MarketRegime::Stressed}
            },
            {
                {150, 180, 0.0}
            }
        };

        const auto baseline =
            generate_synthetic_market(config);

        const auto modified =
            generate_synthetic_market(
                config, future_events
            );

        for (std::size_t i = 0; i < 150; ++i) {
            compare_decisions(
                baseline.intervals[i].decision,
                modified.intervals[i].decision
            );

            compare_realizations(
                baseline.intervals[i].realized,
                modified.intervals[i].realized
            );
        }

        // Even the decision at the event minute
        // must be unaffected by the unexpected event.

        compare_decisions(
            baseline.intervals[150].decision,
            modified.intervals[150].decision
        );

        require(
            modified.intervals[150].realized
                .available_liquidity == 0,
            "Liquidity shock did not take effect"
        );

        require(
            modified.intervals[151].decision
                .observable_liquidity == 0,
            "Shock was not propagated after realization"
        );
    });

    run("Regime transitions and shock realization", [&] {
        require(
            path.records[119].realized_regime ==
                MarketRegime::Normal,
            "Premature regime transition"
        );

        require(
            path.records[120].realized_regime ==
                MarketRegime::Volatile,
            "Missing regime transition"
        );

        require(
            path.records[180].realized_regime ==
                MarketRegime::Stressed,
            "Missing stressed regime"
        );

        require(
            path.records[300].realized_regime ==
                MarketRegime::Normal,
            "Missing market recovery"
        );

        for (std::size_t i = 190; i < 220; ++i) {
            require(
                path.intervals[i].realized
                    .available_liquidity == 0,
                "Liquidity shock failed"
            );
        }

        close(
            path.records[220].liquidity_shock_multiplier,
            1.0
        );
    });

    run("Execution-window slicing", [&] {
        const ParentOrder parent{
            "AAPL", Side::Buy, 50000, 60, 330
        };

        const auto scenario =
            make_synthetic_benchmark_scenario(
                parent, path
            );

        require(scenario.intervals.size() == 270,
                "Incorrect execution window length");

        require(
            scenario.intervals.front().decision.minute
                == 60,
            "Incorrect execution start"
        );

        require(
            scenario.intervals.back().realized.minute
                == 329,
            "Incorrect execution end"
        );

        compare_decisions(
            scenario.intervals.front().decision,
            path.intervals[60].decision
        );

        for (std::size_t i = 0;
             i < scenario.intervals.size(); ++i) {

            close(
                scenario.historical_volume_profile[i],
                path.historical_volume_profile[i + 60]
            );
        }
    });

    run("Four-strategy stochastic benchmark", [&] {
        const ParentOrder parent{
            "AAPL", Side::Buy, 50000, 60, 330
        };

        const auto scenario =
            make_synthetic_benchmark_scenario(
                parent, path
            );

        BenchmarkConfig benchmark_config;

        benchmark_config.execution_constraints
            .max_participation_rate = 0.20;

        benchmark_config.execution_constraints
            .fee_per_share = 0.005;

        benchmark_config.execution_constraints
            .market_impact.coefficient = 0.5;

        benchmark_config.causal_config
            .reference_liquidity = 400.0;

        const auto result =
            run_benchmark(
                scenario,
                benchmark_config
            );

        require(result.strategies.size() == 4,
                "Missing benchmark strategies");

        std::cout
            << "\nArrival midpoint: "
            << result.prices.arrival_price
            << "\nTerminal midpoint: "
            << result.prices.terminal_price
            << "\n\n";

        std::cout
            << std::left
            << std::setw(25) << "Strategy"
            << std::right
            << std::setw(10) << "Filled"
            << std::setw(10) << "Residual"
            << std::setw(13) << "Completion%"
            << std::setw(13) << "IS (bps)"
            << '\n';

        for (const auto& strategy :
             result.strategies) {

            const auto& m = strategy.metrics;

            require(
                m.filled_quantity +
                m.remaining_quantity ==
                    parent.quantity,
                "Inventory conservation failed"
            );

            require(
                std::isfinite(
                    m.implementation_shortfall_bps
                ),
                "Invalid implementation shortfall"
            );

            for (const auto& fill : strategy.fills) {
                require(
                    fill.minute >= parent.start_minute &&
                    fill.minute < parent.end_minute,
                    "Fill outside execution window"
                );

                require(
                    fill.minute < 190 ||
                    fill.minute >= 220,
                    "Fill during zero-liquidity shock"
                );
            }

            std::cout
                << std::left
                << std::setw(25)
                << strategy_name(strategy.strategy)
                << std::right
                << std::setw(10) << m.filled_quantity
                << std::setw(10) << m.remaining_quantity
                << std::setw(13)
                << m.completion_rate * 100.0
                << std::setw(13)
                << m.implementation_shortfall_bps
                << '\n';
        }

        std::cout << '\n';
    });

    run("Invalid execution window rejection", [&] {
        require_invalid([&] {
            const ParentOrder parent{
                "AAPL", Side::Buy, 50000, 60, 400
            };

            make_synthetic_benchmark_scenario(
                parent, path
            );
        });

        require_invalid([&] {
            const ParentOrder parent{
                "AAPL", Side::Buy, 10, 60, 330
            };

            make_synthetic_benchmark_scenario(
                parent, path
            );
        });

        require_invalid([] {
            const ParentOrder parent{
                "AAPL", Side::Buy, 50000, 0, 390
            };

            const SyntheticMarketPath empty;

            make_synthetic_benchmark_scenario(
                parent, empty
            );
        });
    });

    std::cout
        << "\nAll " << passed
        << " synthetic market integration checks passed.\n";

    return 0;
}
