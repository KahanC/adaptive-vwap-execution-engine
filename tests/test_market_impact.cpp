
#include "execution/market_impact.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace execution;

namespace {

int passed = 0;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void require_close(
    double actual,
    double expected,
    const std::string& message
) {
    const double scale = std::max(
        1.0,
        std::abs(expected)
    );

    require(
        std::isfinite(actual) &&
        std::abs(actual - expected) <= 1e-10 * scale,
        message
    );
}

template <typename Exception, typename Function>
void require_throws(Function function) {
    try {
        function();
    } catch (const Exception&) {
        return;
    }

    throw std::runtime_error(
        "Expected exception was not thrown"
    );
}

template <typename Function>
void run_test(
    const std::string& name,
    Function function
) {
    function();
    ++passed;
    std::cout << "PASS: " << name << '\n';
}

} // namespace

int main() {
    const MarketSnapshot market{
        0,       // Minute
        99.95,   // Bid
        100.05,  // Ask
        10000,   // Traded volume
        5000,    // Available liquidity
        0.01     // Volatility
    };

    const MarketImpactConfig config{0.5};

    try {
        run_test("Known analytical relative impact", [&] {
            require_close(
                calculate_relative_market_impact(
                    market, 1000, config
                ),
                0.00158113883008419,
                "Incorrect relative impact"
            );
        });

        run_test("Absolute impact per share", [&] {
            require_close(
                calculate_market_impact_per_share(
                    market, 1000, config
                ),
                0.158113883008419,
                "Incorrect absolute impact"
            );
        });

        run_test("Square-root quantity scaling", [&] {
            const double small =
                calculate_relative_market_impact(
                    market, 1000, config
                );

            const double large =
                calculate_relative_market_impact(
                    market, 4000, config
                );

            require_close(
                large, 2.0 * small,
                "Impact must scale with square root"
            );
        });

        run_test("Linear volatility scaling", [&] {
            auto stressed = market;
            stressed.volatility *= 2.0;

            require_close(
                calculate_relative_market_impact(
                    stressed, 1000, config
                ),
                2.0 * calculate_relative_market_impact(
                    market, 1000, config
                ),
                "Incorrect volatility sensitivity"
            );
        });

        run_test("Linear coefficient scaling", [&] {
            require_close(
                calculate_relative_market_impact(
                    market, 1000, MarketImpactConfig{1.0}
                ),
                2.0 * calculate_relative_market_impact(
                    market, 1000, config
                ),
                "Incorrect coefficient sensitivity"
            );
        });

        run_test("Inverse square-root volume scaling", [&] {
            auto liquid = market;
            liquid.traded_volume *= 4;

            require_close(
                calculate_relative_market_impact(
                    liquid, 1000, config
                ),
                0.5 * calculate_relative_market_impact(
                    market, 1000, config
                ),
                "Incorrect volume sensitivity"
            );
        });

        run_test("Buy-side execution impact", [&] {
            require_close(
                calculate_impact_adjusted_price(
                    Side::Buy, market, 1000, config
                ),
                100.208113883008419,
                "Incorrect buy execution price"
            );
        });

        run_test("Sell-side execution impact", [&] {
            require_close(
                calculate_impact_adjusted_price(
                    Side::Sell, market, 1000, config
                ),
                99.791886116991581,
                "Incorrect sell execution price"
            );
        });

        run_test("Buy-sell impact symmetry", [&] {
            const double buy =
                calculate_impact_adjusted_price(
                    Side::Buy, market, 1000, config
                );

            const double sell =
                calculate_impact_adjusted_price(
                    Side::Sell, market, 1000, config
                );

            require_close(
                buy - market.ask_price,
                market.bid_price - sell,
                "Asymmetric execution impact"
            );
        });

        run_test("Zero impact coefficient", [&] {
            require_close(
                calculate_impact_adjusted_price(
                    Side::Buy, market, 1000
                ),
                market.ask_price,
                "Zero coefficient changed buy price"
            );

            require_close(
                calculate_impact_adjusted_price(
                    Side::Sell, market, 1000
                ),
                market.bid_price,
                "Zero coefficient changed sell price"
            );
        });

        run_test("Zero volatility", [&] {
            auto calm = market;
            calm.volatility = 0.0;

            require_close(
                calculate_relative_market_impact(
                    calm, 1000, config
                ),
                0.0,
                "Zero volatility produced impact"
            );
        });

        run_test("Zero executed quantity", [&] {
            require_close(
                calculate_relative_market_impact(
                    market, 0, config
                ),
                0.0,
                "Zero quantity produced impact"
            );
        });

        run_test("Zero quantity and zero market volume", [&] {
            auto empty = market;
            empty.traded_volume = 0;

            require_close(
                calculate_relative_market_impact(
                    empty, 0, config
                ),
                0.0,
                "Zero execution should produce zero impact"
            );
        });

        run_test("Full market participation", [&] {
            require_close(
                calculate_relative_market_impact(
                    market, 10000, config
                ),
                0.005,
                "Incorrect full-participation impact"
            );
        });

        run_test("Negative executed quantity rejected", [&] {
            require_throws<std::invalid_argument>([&] {
                calculate_relative_market_impact(
                    market, -1, config
                );
            });
        });

        run_test("Excessive executed quantity rejected", [&] {
            require_throws<std::invalid_argument>([&] {
                calculate_relative_market_impact(
                    market, 10001, config
                );
            });
        });

        run_test("Positive execution with zero volume rejected", [&] {
            auto empty = market;
            empty.traded_volume = 0;

            require_throws<std::invalid_argument>([&] {
                calculate_relative_market_impact(
                    empty, 1000, config
                );
            });
        });

        run_test("Negative coefficient rejected", [&] {
            require_throws<std::invalid_argument>([&] {
                calculate_relative_market_impact(
                    market, 1000, MarketImpactConfig{-0.5}
                );
            });
        });

        run_test("NaN coefficient rejected", [&] {
            require_throws<std::invalid_argument>([&] {
                calculate_relative_market_impact(
                    market,
                    1000,
                    MarketImpactConfig{
                        std::numeric_limits<double>::quiet_NaN()
                    }
                );
            });
        });

        run_test("Infinite coefficient rejected", [&] {
            require_throws<std::invalid_argument>([&] {
                calculate_relative_market_impact(
                    market,
                    1000,
                    MarketImpactConfig{
                        std::numeric_limits<double>::infinity()
                    }
                );
            });
        });

        run_test("Invalid market volatility rejected", [&] {
            auto invalid = market;
            invalid.volatility = -0.01;

            require_throws<std::invalid_argument>([&] {
                calculate_relative_market_impact(
                    invalid, 1000, config
                );
            });
        });

        run_test("Relative impact overflow rejected", [&] {
            auto extreme = market;
            extreme.volatility = 2.0;

            require_throws<std::overflow_error>([&] {
                calculate_relative_market_impact(
                    extreme,
                    10000,
                    MarketImpactConfig{
                        std::numeric_limits<double>::max()
                    }
                );
            });
        });

        run_test("Absolute impact overflow rejected", [&] {
            auto extreme = market;
            extreme.volatility = 0.1;

            require_throws<std::overflow_error>([&] {
                calculate_market_impact_per_share(
                    extreme,
                    10000,
                    MarketImpactConfig{
                        std::numeric_limits<double>::max()
                    }
                );
            });
        });

        run_test("Non-positive sell price rejected", [&] {
            require_throws<std::domain_error>([&] {
                calculate_impact_adjusted_price(
                    Side::Sell,
                    market,
                    10000,
                    MarketImpactConfig{200.0}
                );
            });
        });

    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }

    std::cout << "\nPASS: "
              << passed
              << " market impact scenarios.\n";

    return 0;
}

