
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

double total_notional(
    const ConstrainedExecutionResult& result
) {
    double total = 0.0;

    for (const auto& fill : result.fills) {
        total += fill.notional();
    }

    return total;
}

int main() {
    int passed = 0;

    const ParentOrder buy{
        "AAPL", Side::Buy, 1000, 0, 4
    };

    const ParentOrder sell{
        "AAPL", Side::Sell, 1000, 0, 4
    };

    const std::vector<MarketSnapshot> market{
        {0, 100.00, 100.04, 1000, 500, 0.01},
        {1, 100.10, 100.14, 1000, 500, 0.01},
        {2, 100.20, 100.24, 1000, 500, 0.01},
        {3, 100.30, 100.34, 1000, 500, 0.01}
    };

    const std::vector<ChildOrder> single{
        {"AAPL", Side::Buy, 400, 0}
    };

    const std::vector<ChildOrder> split{
        {"AAPL", Side::Buy, 200, 0},
        {"AAPL", Side::Buy, 200, 0}
    };

    const ExecutionConstraints impacted{
        1.0, 0.0, MarketImpactConfig{0.5}
    };

    const ExecutionConstraints baseline{
        1.0, 0.0, MarketImpactConfig{0.0}
    };

    auto run = [&](const std::string& name,
                   const auto& operation) {
        operation();
        ++passed;
        std::cout << "PASS: " << name << '\n';
    };

    try {

        // 1. Zero-impact backward compatibility.
        run("Zero-impact backward compatibility", [&] {
            const auto result =
                simulate_constrained_execution(
                    buy, single, market, baseline
                );

            require(result.fills.size() == 1,
                    "Incorrect fill count");

            require(near(result.fills[0].price, 100.04),
                    "Baseline price changed");
        });

        // 2. Analytical buy-side impact.
        run("Analytical buy-side impact", [&] {
            const auto result =
                simulate_constrained_execution(
                    buy, single, market, impacted
                );

            const double expected =
                100.04 + 100.02 * 0.5 * 0.01 *
                std::sqrt(400.0 / 1000.0);

            require(result.fills.size() == 1,
                    "Incorrect fill count");

            require(near(result.fills[0].price, expected),
                    "Incorrect buy impact");
        });

        // 3. Analytical sell-side impact.
        run("Analytical sell-side impact", [&] {
            const std::vector<ChildOrder> orders{
                {"AAPL", Side::Sell, 400, 0}
            };

            const auto result =
                simulate_constrained_execution(
                    sell, orders, market, impacted
                );

            const double expected =
                100.00 - 100.02 * 0.5 * 0.01 *
                std::sqrt(400.0 / 1000.0);

            require(result.fills.size() == 1,
                    "Incorrect fill count");

            require(near(result.fills[0].price, expected),
                    "Incorrect sell impact");
        });

        // 4. Impact must increase with order size.
        run("Quantity-dependent execution impact", [&] {
            const std::vector<ChildOrder> smaller{
                {"AAPL", Side::Buy, 100, 0}
            };

            const auto small =
                simulate_constrained_execution(
                    buy, smaller, market, impacted
                );

            const auto large =
                simulate_constrained_execution(
                    buy, single, market, impacted
                );

            require(small.fills.size() == 1 &&
                    large.fills.size() == 1,
                    "Incorrect fill count");

            require(large.fills[0].price >
                    small.fills[0].price,
                    "Impact did not increase");
        });

        // 5. Splitting cannot reduce cumulative impact.
        run("Order-splitting invariance", [&] {
            const auto a =
                simulate_constrained_execution(
                    buy, single, market, impacted
                );

            const auto b =
                simulate_constrained_execution(
                    buy, split, market, impacted
                );

            require(a.filled_quantity == b.filled_quantity,
                    "Executed quantities differ");

            require(near(total_notional(a),
                         total_notional(b)),
                    "Order splitting changed total cost");
        });

        // 6. Later fills consume incremental impact.
        run("Cumulative interval impact", [&] {
            const auto result =
                simulate_constrained_execution(
                    buy, split, market, impacted
                );

            require(result.fills.size() == 2,
                    "Incorrect fill count");

            require(result.fills[1].price >
                    result.fills[0].price,
                    "Cumulative impact not applied");
        });

        // 7. Temporary impact resets each interval.
        run("Market impact interval reset", [&] {
            const std::vector<ChildOrder> orders{
                {"AAPL", Side::Buy, 200, 0},
                {"AAPL", Side::Buy, 200, 1}
            };

            const auto result =
                simulate_constrained_execution(
                    buy, orders, market, impacted
                );

            require(result.fills.size() == 2,
                    "Incorrect fill count");

            const double expected =
                market[1].ask_price +
                market[1].mid_price() * 0.5 * 0.01 *
                std::sqrt(200.0 / 1000.0);

            require(near(result.fills[1].price, expected),
                    "Impact leaked across intervals");
        });

        // 8. Impact uses actual executed quantity.
        run("Partial-fill impact calculation", [&] {
            auto limited = market;
            limited[0].available_liquidity = 100;

            const auto result =
                simulate_constrained_execution(
                    buy, single, limited, impacted
                );

            require(result.filled_quantity == 100,
                    "Liquidity constraint violated");

            require(result.fills.size() == 1,
                    "Incorrect fill count");

            const double expected =
                100.04 + 100.02 * 0.5 * 0.01 *
                std::sqrt(100.0 / 1000.0);

            require(near(result.fills[0].price, expected),
                    "Impact used scheduled quantity");
        });

        // 9. Participation limits remain enforced.
        run("Participation constraint preservation", [&] {
            const ExecutionConstraints capped{
                0.10, 0.0, MarketImpactConfig{0.5}
            };

            const auto result =
                simulate_constrained_execution(
                    buy, single, market, capped
                );

            require(result.filled_quantity == 100,
                    "Participation constraint violated");

            require(result.remaining_quantity == 900,
                    "Quantity conservation violated");
        });

        // 10. Fees remain separate from price impact.
        run("Transaction fee preservation", [&] {
            const ExecutionConstraints with_fees{
                1.0, 0.005, MarketImpactConfig{0.5}
            };

            const auto result =
                simulate_constrained_execution(
                    buy, single, market, with_fees
                );

            const auto reference =
                simulate_constrained_execution(
                    buy, single, market, impacted
                );

            require(result.fills.size() == 1 &&
                    reference.fills.size() == 1,
                    "Incorrect fill count");

            require(near(result.fills[0].total_fees(), 2.0),
                    "Incorrect transaction fees");

            require(near(result.fills[0].price,
                         reference.fills[0].price),
                    "Fees incorrectly embedded in price");
        });

        // 11. Zero liquidity produces no impact fills.
        run("Zero-liquidity impact handling", [&] {
            auto limited = market;
            limited[0].available_liquidity = 0;

            const auto result =
                simulate_constrained_execution(
                    buy, single, limited, impacted
                );

            require(result.fills.empty(),
                    "Unexpected execution");

            require(result.remaining_quantity == 1000,
                    "Incorrect remaining quantity");
        });

        // 12. Invalid impact configuration rejected.
        run("Invalid impact configuration rejected", [&] {
            const ExecutionConstraints invalid{
                1.0, 0.0, MarketImpactConfig{-0.5}
            };

            bool rejected = false;

            try {
                simulate_constrained_execution(
                    buy, single, market, invalid
                );
            } catch (const std::invalid_argument&) {
                rejected = true;
            }

            require(rejected,
                    "Invalid coefficient accepted");
        });

    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }

    std::cout << "\nPASS: " << passed
              << " market impact integration scenarios.\n";

    return 0;
}

