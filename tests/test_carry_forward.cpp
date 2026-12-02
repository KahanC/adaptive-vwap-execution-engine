#include "execution/constrained_simulator.hpp"

#include <cmath>
#include <iostream>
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

MarketSnapshot snapshot(
    int minute,
    int volume = 1000,
    int liquidity = 200
) {
    return MarketSnapshot{
        minute, 100.00, 100.04,
        volume, liquidity, 0.01
    };
}

void check_accounting(
    const ConstrainedExecutionResult& result,
    int parent,
    int scheduled,
    int filled
) {
    require(result.parent_quantity == parent,
        "Incorrect parent quantity");

    require(result.scheduled_quantity == scheduled,
        "Incorrect scheduled quantity");

    require(result.filled_quantity == filled,
        "Incorrect filled quantity");

    require(result.unfilled_quantity == scheduled - filled,
        "Incorrect unfilled quantity");

    require(result.unscheduled_quantity == parent - scheduled,
        "Incorrect unscheduled quantity");

    require(result.remaining_quantity == parent - filled,
        "Incorrect remaining quantity");

    require(
        result.remaining_quantity ==
        result.unfilled_quantity + result.unscheduled_quantity,
        "Quantity conservation violated"
    );

    std::int64_t total = 0;

    for (const auto& fill : result.fills) {
        fill.validate();
        total += fill.quantity;
    }

    require(total == filled, "Fill quantities do not reconcile");

    require(near(
        result.completion_rate(),
        static_cast<double>(filled) / parent
    ), "Incorrect completion rate");

    require(near(
        result.scheduled_fill_rate(),
        scheduled > 0
            ? static_cast<double>(filled) / scheduled
            : 0.0
    ), "Incorrect scheduled fill rate");
}

void check_fill(
    const ConstrainedExecutionResult& result,
    std::size_t index,
    int minute,
    int quantity
) {
    require(index < result.fills.size(), "Missing expected fill");
    require(result.fills[index].minute == minute,
        "Incorrect fill minute");
    require(result.fills[index].quantity == quantity,
        "Incorrect fill quantity");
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

    const ExecutionConstraints enabled{
        1.0, 0.0, MarketImpactConfig{0.0}, true
    };

    const ExecutionConstraints disabled{
        1.0, 0.0, MarketImpactConfig{0.0}, false
    };

    const std::vector<MarketSnapshot> market{
        snapshot(0), snapshot(1),
        snapshot(2), snapshot(3)
    };

    auto run = [&](const std::string& name,
                   const auto& operation) {
        current_test = name;
        operation();
        ++passed;
        std::cout << "PASS: " << name << '\n';
    };

    try {
        // 1. Disabled carry-forward.
        run("Disabled carry-forward compatibility", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 400, 0}},
                market, disabled
            );

            check_accounting(r, 1000, 400, 200);
            require(r.fills.size() == 1, "Unexpected retry");
            check_fill(r, 0, 0, 200);
            require(near(r.fills[0].price, 100.04),
                "Baseline price changed");
            require(!ExecutionConstraints{}.carry_forward_unfilled,
                "Carry-forward must be opt-in");
        });

        // 2. Immediate execution.
        run("Full immediate execution", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 100, 0}},
                market, enabled
            );

            check_accounting(r, 1000, 100, 100);
            require(r.fills.size() == 1, "Unexpected extra fill");
            check_fill(r, 0, 0, 100);
        });

        // 3. Partial fill recovery.
        run("Partial fill carried forward", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 300, 0}},
                market, enabled
            );

            check_accounting(r, 1000, 300, 300);
            require(r.fills.size() == 2, "Incorrect fill count");
            check_fill(r, 0, 0, 200);
            check_fill(r, 1, 1, 100);
        });

        // 4. Multiple intervals.
        run("Multi-interval backlog recovery", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 700, 0}},
                market, enabled
            );

            check_accounting(r, 1000, 700, 700);
            require(r.fills.size() == 4, "Incorrect fill count");
            check_fill(r, 0, 0, 200);
            check_fill(r, 1, 1, 200);
            check_fill(r, 2, 2, 200);
            check_fill(r, 3, 3, 100);
        });

        // 5. Zero liquidity.
        run("Recovery after zero liquidity", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 150, 0}},
                {snapshot(0, 1000, 0), snapshot(1)},
                enabled
            );

            check_accounting(r, 1000, 150, 150);
            require(r.fills.size() == 1, "Unexpected fill count");
            check_fill(r, 0, 1, 150);
        });

        // 6. Zero traded volume.
        run("Recovery after zero traded volume", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 150, 0}},
                {snapshot(0, 0, 200), snapshot(1)},
                enabled
            );

            check_accounting(r, 1000, 150, 150);
            require(r.fills.size() == 1, "Unexpected fill count");
            check_fill(r, 0, 1, 150);
        });

        // 7. Backlog and newly released orders.
        run("Backlog combined with new orders", [&] {
            const auto r = simulate_constrained_execution(
                buy,
                {
                    {"AAPL", Side::Buy, 300, 0},
                    {"AAPL", Side::Buy, 250, 1}
                },
                market, enabled
            );

            check_accounting(r, 1000, 550, 550);
            require(r.fills.size() == 3, "Incorrect fill count");
            check_fill(r, 0, 0, 200);
            check_fill(r, 1, 1, 200);
            check_fill(r, 2, 2, 150);
        });

        // 8. Same-interval child orders.
        run("Multiple children in the same interval", [&] {
            const auto r = simulate_constrained_execution(
                buy,
                {
                    {"AAPL", Side::Buy, 150, 0},
                    {"AAPL", Side::Buy, 150, 0}
                },
                market, enabled
            );

            check_accounting(r, 1000, 300, 300);
            require(r.fills.size() == 2, "Incorrect fill count");
            check_fill(r, 0, 0, 200);
            check_fill(r, 1, 1, 100);
        });

        // 9. Participation constraint.
        run("Participation constraint enforcement", [&] {
            const ExecutionConstraints capped{
                0.10, 0.0, MarketImpactConfig{0.0}, true
            };

            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 250, 0}},
                market, capped
            );

            check_accounting(r, 1000, 250, 250);
            require(r.fills.size() == 3, "Incorrect fill count");
            check_fill(r, 0, 0, 100);
            check_fill(r, 1, 1, 100);
            check_fill(r, 2, 2, 50);
        });

        // 10. Liquidity constraint.
        run("Liquidity constraint enforcement", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 300, 0}},
                {
                    snapshot(0, 1000, 75),
                    snapshot(1, 1000, 125),
                    snapshot(2, 1000, 200)
                },
                enabled
            );

            check_accounting(r, 1000, 300, 300);
            require(r.fills.size() == 3, "Incorrect fill count");
            check_fill(r, 0, 0, 75);
            check_fill(r, 1, 1, 125);
            check_fill(r, 2, 2, 100);
        });

        // 11. Exclusive execution deadline.
        run("Exclusive execution deadline", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 400, 3}},
                {snapshot(3), snapshot(4), snapshot(5)},
                enabled
            );

            check_accounting(r, 1000, 400, 200);
            require(r.fills.size() == 1, "Executed after deadline");
            check_fill(r, 0, 3, 200);
        });

        // 12. No premature execution.
        run("No execution before scheduled release", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 300, 2}},
                market, enabled
            );

            check_accounting(r, 1000, 300, 300);
            require(r.fills.size() == 2, "Incorrect fill count");
            check_fill(r, 0, 2, 200);
            check_fill(r, 1, 3, 100);
        });

        // 13. Residual backlog.
        run("Residual backlog at deadline", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 1000, 0}},
                market, enabled
            );

            check_accounting(r, 1000, 1000, 800);
            require(r.fills.size() == 4, "Incorrect fill count");

            for (std::size_t i = 0; i < 4; ++i) {
                check_fill(r, i, static_cast<int>(i), 200);
            }
        });

        // 14. Unscheduled parent quantity.
        run("Unscheduled quantity preservation", [&] {
            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 250, 0}},
                market, enabled
            );

            check_accounting(r, 1000, 250, 250);
            require(r.fills.size() == 2, "Executed unscheduled shares");
            check_fill(r, 0, 0, 200);
            check_fill(r, 1, 1, 50);
        });

        // 15. Missing scheduled snapshot.
        run("Missing scheduled snapshot rejection", [&] {
            bool threw = false;

            try {
                simulate_constrained_execution(
                    buy, {{"AAPL", Side::Buy, 200, 1}},
                    {snapshot(0), snapshot(2), snapshot(3)},
                    enabled
                );
            } catch (const std::invalid_argument&) {
                threw = true;
            }

            require(threw, "Expected exception was not thrown");
        });

        // 16. Buy-side impact and fees.
        run("Buy-side impact and transaction fees", [&] {
            const ExecutionConstraints impacted{
                1.0, 0.005, MarketImpactConfig{0.5}, true
            };

            const auto r = simulate_constrained_execution(
                buy, {{"AAPL", Side::Buy, 300, 0}},
                market, impacted
            );

            check_accounting(r, 1000, 300, 300);
            require(r.fills.size() == 2, "Incorrect fill count");

            check_fill(r, 0, 0, 200);
            check_fill(r, 1, 1, 100);

            double fees = 0.0;

            for (const auto& fill : r.fills) {
                const double expected =
                    100.04 + 100.02 * 0.5 * 0.01 *
                    std::sqrt(
                        static_cast<double>(fill.quantity) / 1000.0
                    );

                require(near(fill.price, expected),
                    "Incorrect buy-side impact");

                fees += fill.total_fees();
            }

            require(near(fees, 1.50), "Incorrect total fees");
        });

        // 17. Sell-side impact and fees.
        run("Sell-side impact and transaction fees", [&] {
            const ExecutionConstraints impacted{
                1.0, 0.005, MarketImpactConfig{0.5}, true
            };

            const auto r = simulate_constrained_execution(
                sell, {{"AAPL", Side::Sell, 300, 0}},
                market, impacted
            );

            check_accounting(r, 1000, 300, 300);
            require(r.fills.size() == 2, "Incorrect fill count");

            check_fill(r, 0, 0, 200);
            check_fill(r, 1, 1, 100);

            double fees = 0.0;

            for (const auto& fill : r.fills) {
                const double expected =
                    100.00 - 100.02 * 0.5 * 0.01 *
                    std::sqrt(
                        static_cast<double>(fill.quantity) / 1000.0
                    );

                require(near(fill.price, expected),
                    "Incorrect sell-side impact");

                fees += fill.total_fees();
            }

            require(near(fees, 1.50), "Incorrect total fees");
        });

        // 18. Unsorted schedule and quantity conservation.
        run("Unsorted schedule and quantity conservation", [&] {
            const auto r = simulate_constrained_execution(
                buy,
                {
                    {"AAPL", Side::Buy, 400, 2},
                    {"AAPL", Side::Buy, 300, 0},
                    {"AAPL", Side::Buy, 200, 1}
                },
                market, enabled
            );

            check_accounting(r, 1000, 900, 800);
            require(r.fills.size() == 4, "Incorrect fill count");

            for (std::size_t i = 0; i < 4; ++i) {
                check_fill(r, i, static_cast<int>(i), 200);
            }
        });

    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << current_test
                  << ": " << error.what() << '\n';
        return 1;
    }

    std::cout << "\nAll " << passed
              << " carry-forward tests passed.\n";

    return 0;
}
