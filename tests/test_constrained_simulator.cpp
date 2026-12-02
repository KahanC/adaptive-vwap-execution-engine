#include "execution/constrained_simulator.hpp"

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
    return std::abs(a - b) < 1e-9;
}

template <typename Operation>
void expect_invalid(Operation operation) {
    try {
        operation();
    } catch (const std::invalid_argument&) {
        return;
    }

    throw std::runtime_error(
        "Expected std::invalid_argument"
    );
}

int main() {
    int passed = 0;

    const ParentOrder parent{
        "AAPL", Side::Buy, 1000, 0, 4
    };

    const std::vector<ChildOrder> schedule{
        {"AAPL", Side::Buy, 250, 0},
        {"AAPL", Side::Buy, 250, 1},
        {"AAPL", Side::Buy, 250, 2},
        {"AAPL", Side::Buy, 250, 3}
    };

    const std::vector<MarketSnapshot> market{
        {0, 100.00, 100.04, 1000, 500, 0.01},
        {1, 100.10, 100.14, 1000, 500, 0.01},
        {2, 100.20, 100.24, 1000, 500, 0.01},
        {3, 100.30, 100.34, 1000, 500, 0.01}
    };

    auto run = [&](const std::string& name,
                   const auto& operation) {
        try {
            operation();
            ++passed;
            std::cout << "PASS: " << name << '\n';
        } catch (const std::exception& error) {
            std::cerr << "FAIL: " << name
                      << " - " << error.what() << '\n';
            throw;
        }
    };

    try {

        // 1. Unrestricted full execution.
        run("Full execution", [&] {
            const auto result =
                simulate_constrained_execution(
                    parent, schedule, market
                );

            require(result.fills.size() == 4,
                    "Incorrect fill count");

            require(result.filled_quantity == 1000,
                    "Incorrect filled quantity");

            require(result.remaining_quantity == 0,
                    "Unexpected remaining quantity");

            require(near(result.completion_rate(), 1.0),
                    "Incorrect completion rate");
        });

        // 2. Liquidity-constrained partial fills.
        run("Liquidity constraint", [&] {
            auto limited = market;

            for (auto& snapshot : limited) {
                snapshot.available_liquidity = 100;
            }

            const auto result =
                simulate_constrained_execution(
                    parent, schedule, limited
                );

            require(result.filled_quantity == 400,
                    "Liquidity limit violated");

            require(result.unfilled_quantity == 600,
                    "Incorrect unfilled quantity");
        });

        // 3. Participation-constrained partial fills.
        run("Participation constraint", [&] {
            const auto result =
                simulate_constrained_execution(
                    parent, schedule, market,
                    {0.10, 0.0}
                );

            require(result.filled_quantity == 400,
                    "Participation limit violated");
        });

        // 4. Shared capacity in the same minute.
        run("Shared interval capacity", [&] {
            const std::vector<ChildOrder> orders{
                {"AAPL", Side::Buy, 400, 0},
                {"AAPL", Side::Buy, 400, 0}
            };

            const auto result =
                simulate_constrained_execution(
                    parent, orders, market
                );

            require(result.fills.size() == 2,
                    "Incorrect fill count");

            require(result.fills[0].quantity == 400,
                    "Incorrect first fill");

            require(result.fills[1].quantity == 100,
                    "Shared capacity violated");

            require(result.filled_quantity == 500,
                    "Incorrect total execution");
        });

        // 5. Capacity resets across intervals.
        run("Interval capacity reset", [&] {
            const std::vector<ChildOrder> orders{
                {"AAPL", Side::Buy, 500, 0},
                {"AAPL", Side::Buy, 500, 1}
            };

            const auto result =
                simulate_constrained_execution(
                    parent, orders, market
                );

            require(result.filled_quantity == 1000,
                    "Capacity did not reset");
        });

        // 6. Zero available liquidity.
        run("Zero liquidity", [&] {
            auto limited = market;

            for (auto& snapshot : limited) {
                snapshot.available_liquidity = 0;
            }

            const auto result =
                simulate_constrained_execution(
                    parent, schedule, limited
                );

            require(result.fills.empty(),
                    "Unexpected positive fills");

            require(result.remaining_quantity == 1000,
                    "Incorrect remaining quantity");

            require(near(result.completion_rate(), 0.0),
                    "Incorrect completion rate");
        });

        // 7. Zero traded volume.
        run("Zero traded volume", [&] {
            auto limited = market;

            for (auto& snapshot : limited) {
                snapshot.traded_volume = 0;
            }

            const auto result =
                simulate_constrained_execution(
                    parent, schedule, limited
                );

            require(result.fills.empty(),
                    "Executed against zero volume");

            require(result.unfilled_quantity == 1000,
                    "Incorrect unfilled quantity");
        });

        // 8. Participation rounding.
        run("Participation rounding", [&] {
            auto limited = market;
            limited[0].traded_volume = 103;

            const std::vector<ChildOrder> orders{
                {"AAPL", Side::Buy, 250, 0}
            };

            const auto result =
                simulate_constrained_execution(
                    parent, orders, limited,
                    {0.10, 0.0}
                );

            require(result.filled_quantity == 10,
                    "Incorrect participation rounding");
        });

        // 9. Buy-side ask pricing.
        run("Buy-side pricing", [&] {
            const auto result =
                simulate_constrained_execution(
                    parent, schedule, market
                );

            for (std::size_t i = 0;
                 i < result.fills.size(); ++i) {
                require(
                    near(result.fills[i].price,
                         market[i].ask_price),
                    "Buy did not execute at ask"
                );
            }
        });

        // 10. Sell-side bid pricing.
        run("Sell-side pricing", [&] {
            auto sell_parent = parent;
            sell_parent.side = Side::Sell;

            auto sell_schedule = schedule;

            for (auto& child : sell_schedule) {
                child.side = Side::Sell;
            }

            const auto result =
                simulate_constrained_execution(
                    sell_parent, sell_schedule, market
                );

            require(result.fills.size() == 4,
                    "Incorrect sell fill count");

            for (std::size_t i = 0;
                 i < result.fills.size(); ++i) {
                require(
                    near(result.fills[i].price,
                         market[i].bid_price),
                    "Sell did not execute at bid"
                );
            }
        });

        // 11. Transaction fee preservation.
        run("Transaction fees", [&] {
            const auto result =
                simulate_constrained_execution(
                    parent, schedule, market,
                    {1.0, 0.005}
                );

            double total_fees = 0.0;

            for (const auto& fill : result.fills) {
                require(near(fill.fee_per_share, 0.005),
                        "Incorrect fee per share");

                total_fees += fill.total_fees();
            }

            require(near(total_fees, 5.0),
                    "Incorrect total fees");
        });

        // 12. Chronological execution ordering.
        run("Chronological ordering", [&] {
            auto reversed = schedule;

            std::reverse(
                reversed.begin(), reversed.end()
            );

            const auto result =
                simulate_constrained_execution(
                    parent, reversed, market
                );

            require(result.fills.size() == 4,
                    "Incorrect fill count");

            for (std::size_t i = 1;
                 i < result.fills.size(); ++i) {
                require(
                    result.fills[i - 1].minute <
                    result.fills[i].minute,
                    "Fills not chronological"
                );
            }
        });

        // 13. Incomplete parent schedule.
        run("Incomplete parent schedule", [&] {
            const std::vector<ChildOrder> orders{
                {"AAPL", Side::Buy, 400, 0},
                {"AAPL", Side::Buy, 400, 1}
            };

            auto limited = market;
            limited[0].available_liquidity = 300;
            limited[1].available_liquidity = 300;

            const auto result =
                simulate_constrained_execution(
                    parent, orders, limited
                );

            require(result.parent_quantity == 1000,
                    "Incorrect parent quantity");

            require(result.scheduled_quantity == 800,
                    "Incorrect scheduled quantity");

            require(result.filled_quantity == 600,
                    "Incorrect filled quantity");

            require(result.unfilled_quantity == 200,
                    "Incorrect unfilled quantity");

            require(result.unscheduled_quantity == 200,
                    "Incorrect unscheduled quantity");

            require(result.remaining_quantity == 400,
                    "Incorrect remaining quantity");

            require(near(result.completion_rate(), 0.60),
                    "Incorrect completion rate");

            require(
                near(result.scheduled_fill_rate(), 0.75),
                "Incorrect scheduled fill rate"
            );
        });

        // 14. Invalid participation parameters.
        run("Invalid participation parameters", [&] {
            const std::vector<double> invalid_rates{
                -0.1,
                0.0,
                1.01,
                std::numeric_limits<double>::infinity(),
                std::numeric_limits<double>::quiet_NaN()
            };

            for (double rate : invalid_rates) {
                expect_invalid([&] {
                    simulate_constrained_execution(
                        parent, schedule, market,
                        {rate, 0.0}
                    );
                });
            }
        });

        // 15. Invalid transaction fees.
        run("Invalid transaction fees", [&] {
            const std::vector<double> invalid_fees{
                -0.01,
                std::numeric_limits<double>::infinity(),
                std::numeric_limits<double>::quiet_NaN()
            };

            for (double fee : invalid_fees) {
                expect_invalid([&] {
                    simulate_constrained_execution(
                        parent, schedule, market,
                        {1.0, fee}
                    );
                });
            }
        });

        // 16. Missing market snapshots.
        run("Missing market snapshot", [&] {
            auto incomplete = market;

            incomplete.erase(incomplete.begin() + 1);

            expect_invalid([&] {
                simulate_constrained_execution(
                    parent, schedule, incomplete
                );
            });
        });

        // 17. Quantity conservation.
        run("Quantity conservation", [&] {
            auto limited = market;

            limited[0].available_liquidity = 0;
            limited[1].available_liquidity = 75;
            limited[2].available_liquidity = 150;
            limited[3].available_liquidity = 500;

            const auto result =
                simulate_constrained_execution(
                    parent, schedule, limited,
                    {0.20, 0.005}
                );

            std::int64_t total = 0;

            for (const auto& fill : result.fills) {
                require(fill.quantity > 0,
                        "Nonpositive fill quantity");

                total += fill.quantity;
            }

            require(total == 425,
                    "Incorrect executed quantity");

            require(total == result.filled_quantity,
                    "Fill aggregation mismatch");

            require(
                result.filled_quantity +
                result.unfilled_quantity ==
                result.scheduled_quantity,
                "Scheduled quantity not conserved"
            );

            require(
                result.scheduled_quantity +
                result.unscheduled_quantity ==
                result.parent_quantity,
                "Parent quantity not conserved"
            );

            require(
                result.filled_quantity +
                result.remaining_quantity ==
                result.parent_quantity,
                "Remaining quantity mismatch"
            );

            require(
                result.unfilled_quantity +
                result.unscheduled_quantity ==
                result.remaining_quantity,
                "Residual quantity mismatch"
            );
        });

    } catch (const std::exception&) {
        return 1;
    }

    std::cout << "\nPASS: " << passed
              << " constrained execution scenarios.\n";

    return 0;
}
