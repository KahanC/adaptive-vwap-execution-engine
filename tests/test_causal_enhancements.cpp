#include "execution/causal_simulator.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace execution;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

CausalMarketInterval interval(
    int minute,
    int observable = 200,
    int capacity = 1000
) {
    return {
        {minute, 100.00, 100.04, observable, 0.0},
        {minute, 100.00, 100.04, 1000, capacity, 0.01}
    };
}

void check_accounting(const CausalExecutionResult& result) {
    int remaining = result.parent_quantity;
    int filled = 0;
    std::int64_t requested = 0;

    for (const auto& record : result.decisions) {
        require(
            record.remaining_before == remaining,
            "Inventory discontinuity"
        );

        require(
            record.requested_quantity >= 0 &&
            record.requested_quantity <= remaining,
            "Invalid request"
        );

        require(
            record.filled_quantity >= 0 &&
            record.filled_quantity <= record.requested_quantity &&
            record.filled_quantity <= record.available_capacity,
            "Execution constraint violation"
        );

        remaining -= record.filled_quantity;
        filled += record.filled_quantity;
        requested += record.requested_quantity;

        require(
            record.remaining_after == remaining,
            "Incorrect remaining inventory"
        );
    }

    require(
        remaining == result.remaining_quantity &&
        filled == result.filled_quantity &&
        filled + remaining == result.parent_quantity &&
        requested == result.total_requested_quantity,
        "Execution accounting mismatch"
    );
}

void compare(
    const CausalExecutionResult& a,
    const CausalExecutionResult& b
) {
    require(
        a.decisions.size() == b.decisions.size() &&
        a.fills.size() == b.fills.size(),
        "Result dimensions differ"
    );

    for (std::size_t i = 0; i < a.decisions.size(); ++i) {
        const auto& x = a.decisions[i];
        const auto& y = b.decisions[i];

        require(
            x.minute == y.minute &&
            x.remaining_before == y.remaining_before &&
            x.requested_quantity == y.requested_quantity &&
            x.available_capacity == y.available_capacity &&
            x.filled_quantity == y.filled_quantity &&
            x.remaining_after == y.remaining_after,
            "Execution decisions differ"
        );
    }

    for (std::size_t i = 0; i < a.fills.size(); ++i) {
        const auto& x = a.fills[i];
        const auto& y = b.fills[i];

        require(
            x.minute == y.minute &&
            x.quantity == y.quantity &&
            x.price == y.price &&
            x.fee_per_share == y.fee_per_share,
            "Execution fills differ"
        );
    }

    check_accounting(a);
    check_accounting(b);
}

} // namespace

int main() {
    const ParentOrder parent{
        "AAPL", Side::Buy, 1000, 0, 4
    };

    const std::vector<double> profile{
        1.0, 1.0, 1.0, 1.0
    };

    const std::vector<CausalMarketInterval> market{
        interval(0), interval(1),
        interval(2), interval(3)
    };

    CausalAdaptiveVWAPConfig enhanced;
    enhanced.inventory_feedback_strength = 2.0;
    enhanced.progressive_urgency_strength = 1.0;
    enhanced.progressive_urgency_power = 2.0;

    int passed = 0;
    std::string current;

    auto run = [&](const std::string& name,
                   const auto& operation) {
        current = name;
        operation();
        ++passed;
        std::cout << "PASS: " << name << '\n';
    };

    try {
        run("Disabled enhancement equivalence", [&] {
            CausalAdaptiveVWAPConfig disabled;
            disabled.progressive_urgency_power = 3.0;

            compare(
                simulate_causal_execution(
                    parent, profile, market
                ),
                simulate_causal_execution(
                    parent, profile, market, disabled
                )
            );
        });

        run("Exact inventory feedback calculation", [&] {
            CausalAdaptiveVWAPConfig config;
            config.inventory_feedback_strength = 2.0;

            CausalAdaptiveVWAP strategy(
                parent, profile, config
            );

            require(
                strategy.request_quantity(market[0].decision)
                    == 250,
                "Incorrect initial allocation"
            );

            strategy.apply_execution_feedback(100);

            // Baseline = 900/3 = 300.
            // Deficit = 250 - 100 = 150.
            // Recovery = 2 * 150/3 = 100.
            require(
                strategy.request_quantity(market[1].decision)
                    == 400,
                "Incorrect deficit recovery"
            );
        });

        run("No recovery when ahead of schedule", [&] {
            CausalAdaptiveVWAPConfig config;
            config.inventory_feedback_strength = 2.0;

            CausalAdaptiveVWAP strategy(
                parent, profile, config
            );

            require(
                strategy.request_quantity(
                    interval(0, 400).decision
                ) == 500,
                "Incorrect accelerated allocation"
            );

            strategy.apply_execution_feedback(500);

            require(
                strategy.request_quantity(market[1].decision)
                    == 166,
                "Unexpected recovery while ahead"
            );
        });

        run("Exact progressive urgency calculation", [&] {
            CausalAdaptiveVWAPConfig config;
            config.progressive_urgency_strength = 1.0;
            config.progressive_urgency_power = 2.0;

            CausalAdaptiveVWAP strategy(
                parent, profile, config
            );

            require(
                strategy.request_quantity(market[0].decision)
                    == 250,
                "Urgency altered initial request"
            );

            strategy.apply_execution_feedback(100);

            // Baseline = 300.
            // Urgency = 1 + (1/3)^2.
            // Requested = floor(333.333...).
            require(
                strategy.request_quantity(market[1].decision)
                    == 333,
                "Incorrect progressive urgency"
            );
        });

        run("Combined enhancement calculation", [&] {
            CausalAdaptiveVWAP strategy(
                parent, profile, enhanced
            );

            strategy.request_quantity(market[0].decision);
            strategy.apply_execution_feedback(100);

            require(
                strategy.request_quantity(market[1].decision)
                    == 433,
                "Incorrect combined enhancement"
            );
        });

        run("Future information isolation", [&] {
            auto changed = market;
            changed[2] = interval(2, 900, 100);
            changed[3] = interval(3, 10, 50);

            const auto a = simulate_causal_execution(
                parent, profile, market, enhanced
            );

            const auto b = simulate_causal_execution(
                parent, profile, changed, enhanced
            );

            for (std::size_t i = 0; i < 2; ++i) {
                require(
                    a.decisions[i].requested_quantity ==
                    b.decisions[i].requested_quantity &&
                    a.decisions[i].filled_quantity ==
                    b.decisions[i].filled_quantity,
                    "Future information leakage"
                );
            }
        });

        run("Same-interval information isolation", [&] {
            auto changed = market;
            changed[1].realized.available_liquidity = 20;
            changed[1].realized.volatility = 0.5;

            const auto a = simulate_causal_execution(
                parent, profile, market, enhanced
            );

            const auto b = simulate_causal_execution(
                parent, profile, changed, enhanced
            );

            require(
                a.decisions[1].requested_quantity ==
                b.decisions[1].requested_quantity,
                "Realized information leakage"
            );

            check_accounting(a);
            check_accounting(b);
        });

        run("Participation and inventory constraints", [&] {
            ExecutionConstraints constraints;
            constraints.max_participation_rate = 0.10;

            auto aggressive = enhanced;
            aggressive.inventory_feedback_strength = 100.0;
            aggressive.progressive_urgency_strength = 100.0;

            const auto result = simulate_causal_execution(
                parent, profile, market,
                aggressive, constraints
            );

            require(
                result.filled_quantity == 400,
                "Incorrect constrained completion"
            );

            check_accounting(result);
        });

        run("Zero observable liquidity protection", [&] {
            auto changed = market;
            changed[2].decision.observable_liquidity = 0;

            const auto result = simulate_causal_execution(
                parent, profile, changed, enhanced
            );

            require(
                result.decisions[2].requested_quantity == 0,
                "Enhancement bypassed liquidity protection"
            );

            check_accounting(result);
        });

        run("Single-interval horizon", [&] {
            const ParentOrder single{
                "AAPL", Side::Buy, 1000, 0, 1
            };

            auto config = enhanced;
            config.terminal_urgency = false;

            const auto result = simulate_causal_execution(
                single, {1.0}, {interval(0)}, config
            );

            require(
                result.filled_quantity == 1000,
                "Single-interval enhancement failed"
            );

            check_accounting(result);
        });

        run("Historical profile scale invariance", [&] {
            compare(
                simulate_causal_execution(
                    parent, {1, 2, 3, 4},
                    market, enhanced
                ),
                simulate_causal_execution(
                    parent, {10, 20, 30, 40},
                    market, enhanced
                )
            );
        });

        run("Invalid enhancement parameter rejection", [&] {
            auto reject = [](CausalAdaptiveVWAPConfig config) {
                bool threw = false;

                try {
                    config.validate();
                } catch (const std::invalid_argument&) {
                    threw = true;
                }

                require(threw, "Invalid parameter accepted");
            };

            auto config = enhanced;
            config.inventory_feedback_strength = -1.0;
            reject(config);

            config = enhanced;
            config.progressive_urgency_strength =
                std::numeric_limits<double>::infinity();
            reject(config);

            config = enhanced;
            config.progressive_urgency_power = 0.0;
            reject(config);

            config = enhanced;
            config.progressive_urgency_power =
                std::numeric_limits<double>::quiet_NaN();
            reject(config);
        });

        run("Buy and sell quantity symmetry", [&] {
            auto sell = parent;
            sell.side = Side::Sell;

            const auto a = simulate_causal_execution(
                parent, profile, market, enhanced
            );

            const auto b = simulate_causal_execution(
                sell, profile, market, enhanced
            );

            for (std::size_t i = 0; i < market.size(); ++i) {
                require(
                    a.decisions[i].requested_quantity ==
                    b.decisions[i].requested_quantity &&
                    a.decisions[i].filled_quantity ==
                    b.decisions[i].filled_quantity,
                    "Unexpected directional quantity asymmetry"
                );
            }

            check_accounting(a);
            check_accounting(b);
        });

    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << current
                  << ": " << error.what() << '\n';
        return 1;
    }

    std::cout << "\nAll " << passed
              << " enhancement tests passed.\n";

    return 0;
}
