#include "execution/causal_simulator.hpp"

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

bool near(double a, double b) {
    return std::abs(a - b) < 1e-8;
}

template <typename Exception, typename Operation>
void require_throws(const Operation& operation) {
    bool threw = false;

    try {
        operation();
    } catch (const Exception&) {
        threw = true;
    }

    require(threw, "Expected exception was not thrown");
}

CausalMarketInterval make_interval(
    int minute,
    int observable = 200,
    int volume = 1000,
    int liquidity = 200,
    double trailing_volatility = 0.0
) {
    return {
        {minute, 100.00, 100.04,
         observable, trailing_volatility},
        {minute, 100.00, 100.04,
         volume, liquidity, 0.01}
    };
}

void check_accounting(const CausalExecutionResult& result) {
    require(
        result.filled_quantity + result.remaining_quantity
            == result.parent_quantity,
        "Parent quantity conservation failed"
    );

    int remaining = result.parent_quantity;
    int total_filled = 0;
    std::int64_t total_requested = 0;

    for (const auto& record : result.decisions) {
        require(record.remaining_before == remaining,
                "Inventory continuity failed");

        require(record.requested_quantity >= 0,
                "Negative requested quantity");

        require(record.requested_quantity <= remaining,
                "Request exceeds remaining inventory");

        require(record.filled_quantity >= 0,
                "Negative fill quantity");

        require(record.filled_quantity <= record.requested_quantity,
                "Fill exceeds requested quantity");

        require(record.filled_quantity <= record.available_capacity,
                "Fill exceeds execution capacity");

        remaining -= record.filled_quantity;
        total_filled += record.filled_quantity;
        total_requested += record.requested_quantity;

        require(record.remaining_after == remaining,
                "Incorrect post-execution inventory");
    }

    require(remaining == result.remaining_quantity,
            "Remaining inventory mismatch");

    require(total_filled == result.filled_quantity,
            "Filled quantity mismatch");

    require(total_requested == result.total_requested_quantity,
            "Requested quantity mismatch");

    int fill_sum = 0;

    for (const auto& fill : result.fills) {
        fill.validate();
        fill_sum += fill.quantity;
    }

    require(fill_sum == total_filled,
            "Execution fills do not reconcile");

    require(
        near(result.completion_rate(),
             static_cast<double>(total_filled) /
             static_cast<double>(result.parent_quantity)),
        "Incorrect completion rate"
    );
}

void compare_records(
    const CausalExecutionRecord& a,
    const CausalExecutionRecord& b
) {
    require(a.minute == b.minute, "Minute changed");
    require(a.remaining_before == b.remaining_before,
            "Prior inventory changed");
    require(a.requested_quantity == b.requested_quantity,
            "Requested quantity changed");
    require(a.available_capacity == b.available_capacity,
            "Execution capacity changed");
    require(a.filled_quantity == b.filled_quantity,
            "Filled quantity changed");
    require(a.remaining_after == b.remaining_after,
            "Remaining inventory changed");
}

int main() {
    int passed = 0;
    std::string current_test;

    const ParentOrder buy{
        "AAPL", Side::Buy, 1000, 0, 4
    };

    const ParentOrder sell{
        "AAPL", Side::Sell, 1000, 0, 4
    };

    const std::vector<double> profile{
        1.0, 1.0, 1.0, 1.0
    };

    const std::vector<CausalMarketInterval> market{
        make_interval(0),
        make_interval(1),
        make_interval(2),
        make_interval(3)
    };

    auto run = [&](const std::string& name,
                   const auto& operation) {
        current_test = name;
        operation();
        ++passed;
        std::cout << "PASS: " << name << '\n';
    };

    try {
        // 1. Future market perturbations.
        run("Future market prefix invariance", [&] {
            auto changed = market;

            changed[2] = make_interval(
                2, 800, 5000, 900, 0.5
            );

            changed[3] = make_interval(
                3, 10, 100, 5, 0.9
            );

            const auto a = simulate_causal_execution(
                buy, profile, market
            );

            const auto b = simulate_causal_execution(
                buy, profile, changed
            );

            for (std::size_t i = 0; i < 2; ++i) {
                compare_records(a.decisions[i], b.decisions[i]);

                require(a.fills[i].quantity == b.fills[i].quantity,
                        "Historical fill quantity changed");

                require(near(a.fills[i].price, b.fills[i].price),
                        "Historical fill price changed");
            }

            check_accounting(a);
            check_accounting(b);
        });

        // 2. Same-interval information isolation.
        run("Realized information isolation", [&] {
            auto changed = market;

            changed[0].realized.traded_volume = 50;
            changed[0].realized.available_liquidity = 50;
            changed[0].realized.bid_price = 90.0;
            changed[0].realized.ask_price = 90.04;
            changed[0].realized.volatility = 0.5;

            const auto a = simulate_causal_execution(
                buy, profile, market
            );

            const auto b = simulate_causal_execution(
                buy, profile, changed
            );

            require(a.decisions[0].requested_quantity == 250,
                    "Incorrect initial request");

            require(a.decisions[0].requested_quantity ==
                    b.decisions[0].requested_quantity,
                    "Realized information leaked into decision");

            require(b.decisions[0].filled_quantity == 50,
                    "Realized capacity was not applied");
        });

        // 3. Feedback responsiveness.
        run("Execution shortfall feedback", [&] {
            auto changed = market;
            changed[0].realized.available_liquidity = 50;

            const auto a = simulate_causal_execution(
                buy, profile, market
            );

            const auto b = simulate_causal_execution(
                buy, profile, changed
            );

            require(b.decisions[1].requested_quantity >
                    a.decisions[1].requested_quantity,
                    "Strategy ignored execution shortfall");
        });

        // 4. Observable liquidity sensitivity.
        run("Observable liquidity responsiveness", [&] {
            CausalAdaptiveVWAP low(buy, profile);
            CausalAdaptiveVWAP high(buy, profile);

            require(
                high.request_quantity(
                    make_interval(0, 400).decision
                ) >
                low.request_quantity(
                    make_interval(0, 100).decision
                ),
                "Liquidity sensitivity failed"
            );
        });

        // 5. Trailing volatility sensitivity.
        run("Trailing volatility responsiveness", [&] {
            CausalAdaptiveVWAP low(buy, profile);
            CausalAdaptiveVWAP high(buy, profile);

            require(
                low.request_quantity(
                    make_interval(0, 200, 1000, 200, 0.0).decision
                ) >
                high.request_quantity(
                    make_interval(0, 200, 1000, 200, 0.5).decision
                ),
                "Volatility sensitivity failed"
            );
        });

        // 6. Zero observable liquidity.
        run("Zero observable liquidity", [&] {
            auto changed = market;
            changed[0].decision.observable_liquidity = 0;

            const auto r = simulate_causal_execution(
                buy, profile, changed
            );

            require(r.decisions[0].requested_quantity == 0,
                    "Requested against zero observable liquidity");

            require(r.decisions[0].filled_quantity == 0,
                    "Unexpected execution");

            check_accounting(r);
        });

        // 7. Zero realized volume.
        run("Zero realized volume", [&] {
            auto changed = market;
            changed[0].realized.traded_volume = 0;

            const auto r = simulate_causal_execution(
                buy, profile, changed
            );

            require(r.decisions[0].requested_quantity == 250,
                    "Realized volume leaked into decision");

            require(r.decisions[0].filled_quantity == 0,
                    "Executed against zero volume");

            check_accounting(r);
        });

        // 8. Zero realized liquidity.
        run("Zero realized liquidity", [&] {
            auto changed = market;
            changed[0].realized.available_liquidity = 0;

            const auto r = simulate_causal_execution(
                buy, profile, changed
            );

            require(r.decisions[0].requested_quantity == 250,
                    "Realized liquidity leaked into decision");

            require(r.decisions[0].filled_quantity == 0,
                    "Executed against zero realized liquidity");

            check_accounting(r);
        });

        // 9. Participation limits.
        run("Participation constraint enforcement", [&] {
            const ExecutionConstraints constraints{
                0.10, 0.0, MarketImpactConfig{0.0}, false
            };

            const auto r = simulate_causal_execution(
                buy, profile, market, {}, constraints
            );

            for (const auto& record : r.decisions) {
                require(record.available_capacity == 100,
                        "Incorrect participation capacity");

                require(record.filled_quantity <= 100,
                        "Participation limit violated");
            }

            require(r.filled_quantity == 400,
                    "Incorrect constrained execution quantity");

            check_accounting(r);
        });

        // 10. Full completion.
        run("Full completion accounting", [&] {
            auto changed = market;

            for (auto& interval : changed) {
                interval.realized.available_liquidity = 1000;
            }

            const auto r = simulate_causal_execution(
                buy, profile, changed
            );

            require(r.filled_quantity == 1000,
                    "Failed to complete executable order");

            require(r.remaining_quantity == 0,
                    "Unexpected residual inventory");

            check_accounting(r);
        });

        // 11. Residual inventory and repeated requests.
        run("Residual inventory and request accounting", [&] {
            const auto r = simulate_causal_execution(
                buy, profile, market
            );

            require(r.filled_quantity == 800,
                    "Incorrect filled quantity");

            require(r.remaining_quantity == 200,
                    "Incorrect residual inventory");

            require(r.total_requested_quantity > buy.quantity,
                    "Expected repeated inventory requests");

            check_accounting(r);
        });

        // 12. Terminal urgency.
        run("Terminal urgency behavior", [&] {
            auto changed = market;
            changed[3].decision.observable_liquidity = 100;

            CausalAdaptiveVWAPConfig enabled;
            CausalAdaptiveVWAPConfig disabled;
            disabled.terminal_urgency = false;

            const auto a = simulate_causal_execution(
                buy, profile, changed, enabled
            );

            const auto b = simulate_causal_execution(
                buy, profile, changed, disabled
            );

            require(
                a.decisions.back().requested_quantity ==
                a.decisions.back().remaining_before,
                "Terminal urgency failed"
            );

            require(
                b.decisions.back().requested_quantity <
                a.decisions.back().requested_quantity,
                "Terminal urgency configuration ignored"
            );
        });

        // 13. Buy-side pricing.
        run("Buy-side market impact and fees", [&] {
            const ExecutionConstraints constraints{
                1.0, 0.005, MarketImpactConfig{0.5}, false
            };

            const auto r = simulate_causal_execution(
                buy, profile, market, {}, constraints
            );

            double fees = 0.0;

            for (const auto& fill : r.fills) {
                const double expected =
                    100.04 + 100.02 * 0.5 * 0.01 *
                    std::sqrt(
                        static_cast<double>(fill.quantity) / 1000.0
                    );

                require(near(fill.price, expected),
                        "Incorrect buy-side execution price");

                fees += fill.total_fees();
            }

            require(near(fees, 4.0),
                    "Incorrect buy-side transaction fees");

            check_accounting(r);
        });

        // 14. Sell-side pricing.
        run("Sell-side market impact and fees", [&] {
            const ExecutionConstraints constraints{
                1.0, 0.005, MarketImpactConfig{0.5}, false
            };

            const auto r = simulate_causal_execution(
                sell, profile, market, {}, constraints
            );

            double fees = 0.0;

            for (const auto& fill : r.fills) {
                const double expected =
                    100.00 - 100.02 * 0.5 * 0.01 *
                    std::sqrt(
                        static_cast<double>(fill.quantity) / 1000.0
                    );

                require(near(fill.price, expected),
                        "Incorrect sell-side execution price");

                fees += fill.total_fees();
            }

            require(near(fees, 4.0),
                    "Incorrect sell-side transaction fees");

            check_accounting(r);
        });

        // 15. State machine sequencing.
        run("Strategy feedback sequencing", [&] {
            CausalAdaptiveVWAP strategy(buy, profile);

            require_throws<std::logic_error>([&] {
                strategy.apply_execution_feedback(0);
            });

            const int requested =
                strategy.request_quantity(market[0].decision);

            require(strategy.awaiting_feedback(),
                    "Missing pending feedback state");

            require_throws<std::logic_error>([&] {
                strategy.request_quantity(market[0].decision);
            });

            require_throws<std::invalid_argument>([&] {
                strategy.apply_execution_feedback(requested + 1);
            });

            require_throws<std::invalid_argument>([&] {
                strategy.apply_execution_feedback(-1);
            });

            strategy.apply_execution_feedback(100);

            require(strategy.remaining_quantity() == 900,
                    "Incorrect inventory update");

            require(strategy.next_interval() == 1,
                    "Incorrect interval advancement");

            require(!strategy.awaiting_feedback(),
                    "Pending feedback was not cleared");
        });

        // 16. Timestamp validation.
        run("Timestamp and horizon validation", [&] {
            auto changed = market;
            changed[1].realized.minute = 2;

            require_throws<std::invalid_argument>([&] {
                simulate_causal_execution(buy, profile, changed);
            });

            CausalAdaptiveVWAP strategy(buy, profile);

            require_throws<std::invalid_argument>([&] {
                strategy.request_quantity(market[1].decision);
            });

            for (const auto& interval : market) {
                strategy.request_quantity(interval.decision);
                strategy.apply_execution_feedback(0);
            }

            require(strategy.horizon_exhausted(),
                    "Horizon was not exhausted");

            require_throws<std::logic_error>([&] {
                strategy.request_quantity(market[3].decision);
            });
        });

        // 17. Configuration validation.
        run("Invalid strategy configuration rejection", [&] {
            CausalAdaptiveVWAPConfig config;
            config.reference_liquidity = 0.0;

            require_throws<std::invalid_argument>([&] {
                CausalAdaptiveVWAP strategy(buy, profile, config);
            });

            config = {};
            config.volatility_sensitivity =
                std::numeric_limits<double>::quiet_NaN();

            require_throws<std::invalid_argument>([&] {
                CausalAdaptiveVWAP strategy(buy, profile, config);
            });

            config = {};
            config.min_adjustment = 3.0;
            config.max_adjustment = 2.0;

            require_throws<std::invalid_argument>([&] {
                CausalAdaptiveVWAP strategy(buy, profile, config);
            });
        });

        // 18. Invalid market data.
        run("Invalid market information rejection", [&] {
            auto changed = market;
            changed[0].decision.observable_liquidity = -1;

            require_throws<std::invalid_argument>([&] {
                simulate_causal_execution(buy, profile, changed);
            });

            changed = market;
            changed[0].realized.traded_volume = -1;

            require_throws<std::invalid_argument>([&] {
                simulate_causal_execution(buy, profile, changed);
            });
        });

        // 19. Invalid profiles and conflicting execution modes.
        run("Invalid input and execution mode rejection", [&] {
            require_throws<std::invalid_argument>([&] {
                simulate_causal_execution(
                    buy, {1.0, 1.0}, market
                );
            });

            require_throws<std::invalid_argument>([&] {
                CausalAdaptiveVWAP strategy(
                    buy, {1.0, 0.0, 1.0, 1.0}
                );
            });

            ExecutionConstraints constraints;
            constraints.carry_forward_unfilled = true;

            require_throws<std::invalid_argument>([&] {
                simulate_causal_execution(
                    buy, profile, market, {}, constraints
                );
            });
        });

        // 20. Profile scale invariance.
        run("Historical volume profile scale invariance", [&] {
            const auto a = simulate_causal_execution(
                buy, {1.0, 2.0, 3.0, 4.0}, market
            );

            const auto b = simulate_causal_execution(
                buy, {10.0, 20.0, 30.0, 40.0}, market
            );

            for (std::size_t i = 0; i < market.size(); ++i) {
                compare_records(a.decisions[i], b.decisions[i]);
            }

            check_accounting(a);
            check_accounting(b);
        });

    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << current_test
                  << ": " << error.what() << '\n';
        return 1;
    }

    std::cout << "\nAll " << passed
              << " causal execution tests passed.\n";

    return 0;
}
