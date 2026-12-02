#include "execution/market_microstructure.hpp"
#include "execution/market_events.hpp"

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
    double tolerance = 1e-8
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

int main() {
    int passed = 0;

    const auto run = [&](const std::string& name,
                         auto test) {
        test();
        ++passed;
        std::cout << "PASS: " << name << '\n';
    };

    SyntheticMarketConfig config;
    config.volume_noise = 0.0;
    config.liquidity_noise = 0.0;

    std::cout << std::fixed << std::setprecision(6);

    run("Deterministic baseline microstructure", [&] {
        RandomEngine random(42);

        const auto state = simulate_microstructure(
            100.0,
            config.minute_volatility(),
            1.0,
            config,
            random
        );

        require(state.traded_volume == 2000,
                "Incorrect baseline volume");

        require(state.available_liquidity == 400,
                "Incorrect baseline liquidity");

        close(state.quotes.spread_bps, 4.0);
        close(state.quotes.bid, 99.98);
        close(state.quotes.ask, 100.02);
    });

    run("Historical volume scaling", [&] {
        RandomEngine random(42);

        require(
            simulate_trading_volume(
                1.5, config, random
            ) == 3000,
            "Incorrect seasonal volume scaling"
        );

        require(
            simulate_trading_volume(
                0.6, config, random
            ) == 1200,
            "Incorrect midday volume scaling"
        );
    });

    run("Regime-dependent microstructure", [&] {
        std::cout
            << "\n"
            << std::left
            << std::setw(12) << "Regime"
            << std::right
            << std::setw(12) << "Volume"
            << std::setw(12) << "Liquidity"
            << std::setw(15) << "Spread (bps)"
            << '\n';

        for (auto regime : {
            MarketRegime::Normal,
            MarketRegime::Volatile,
            MarketRegime::Illiquid,
            MarketRegime::Stressed
        }) {
            auto current = config;
            current.regime = regime;

            const auto p = regime_parameters(regime);

            RandomEngine random(42);

            const auto state =
                simulate_microstructure(
                    100.0,
                    current.minute_volatility() *
                        p.volatility_multiplier,
                    1.0,
                    current,
                    random
                );

            close(
                static_cast<double>(state.traded_volume),
                2000.0 * p.volume_multiplier,
                1.0
            );

            close(
                static_cast<double>(
                    state.available_liquidity
                ),
                2000.0 * p.volume_multiplier *
                    0.2 * p.liquidity_multiplier,
                1.0
            );

            std::cout
                << std::left
                << std::setw(12) << regime_name(regime)
                << std::right
                << std::setw(12) << state.traded_volume
                << std::setw(12)
                << state.available_liquidity
                << std::setw(15)
                << state.quotes.spread_bps
                << '\n';
        }

        std::cout << '\n';
    });

    run("Spread volatility responsiveness", [&] {
        const double sigma =
            config.minute_volatility();

        const double normal =
            calculate_dynamic_spread_bps(
                sigma, 400, config
            );

        const double volatile_spread =
            calculate_dynamic_spread_bps(
                sigma * 4.0, 400, config
            );

        close(normal, 4.0);
        close(volatile_spread, 8.0);
    });

    run("Spread liquidity responsiveness", [&] {
        const double sigma =
            config.minute_volatility();

        close(
            calculate_dynamic_spread_bps(
                sigma, 100, config
            ),
            8.0
        );

        close(
            calculate_dynamic_spread_bps(
                sigma, 1600, config
            ),
            2.0
        );
    });

    run("Liquidity capacity bounds", [&] {
        RandomEngine random(42);

        require(
            simulate_available_liquidity(
                1000, config, random, 100.0
            ) == 1000,
            "Liquidity exceeded market volume"
        );

        require(
            simulate_available_liquidity(
                1000, config, random, 0.0
            ) == 0,
            "Zero liquidity shock failed"
        );

        require(
            simulate_available_liquidity(
                0, config, random
            ) == 0,
            "Liquidity generated without volume"
        );
    });

    run("Quote symmetry and spread reconciliation", [&] {
        const auto quotes =
            construct_market_quotes(125.0, 12.0);

        close(
            (quotes.bid + quotes.ask) / 2.0,
            125.0
        );

        close(
            (quotes.ask - quotes.bid) /
                125.0 * 10000.0,
            12.0
        );
    });

    run("Zero volatility and zero spread handling", [&] {
        auto zero = config;

        zero.annual_volatility = 0.0;
        zero.baseline_spread_bps = 0.0;

        RandomEngine random(42);

        const auto state =
            simulate_microstructure(
                100.0, 0.0, 1.0, zero, random
            );

        close(state.quotes.bid, 100.0);
        close(state.quotes.ask, 100.0);
        close(state.quotes.spread_bps, 0.0);
    });

    run("Stochastic volume moments", [&] {
        SyntheticMarketConfig stochastic;

        RandomEngine random(1004);

        constexpr int samples = 100000;

        double mean = 0.0;
        double m2 = 0.0;

        for (int i = 1; i <= samples; ++i) {
            const double volume =
                static_cast<double>(
                    simulate_trading_volume(
                        1.0, stochastic, random
                    )
                );

            const double delta = volume - mean;

            mean += delta / static_cast<double>(i);
            m2 += delta * (volume - mean);
        }

        const double variance =
            m2 / static_cast<double>(samples - 1);

        const double expected_variance =
            2000.0 * 2000.0 *
            std::expm1(
                stochastic.volume_noise *
                stochastic.volume_noise
            );

        close(mean, 2000.0, 15.0);

        close(
            variance,
            expected_variance,
            0.05 * expected_variance
        );

        std::cout
            << "\nSampled mean volume: " << mean
            << "\nTheoretical mean volume: 2000"
            << "\nSampled volume variance: "
            << variance
            << "\nTheoretical volume variance: "
            << expected_variance
            << "\n\n";
    });

    run("Stochastic microstructure reproducibility", [&] {
        SyntheticMarketConfig stochastic;

        RandomEngine first(42);
        RandomEngine second(42);

        for (int i = 0; i < 1000; ++i) {
            const auto a =
                simulate_microstructure(
                    100.0,
                    stochastic.minute_volatility(),
                    1.0,
                    stochastic,
                    first
                );

            const auto b =
                simulate_microstructure(
                    100.0,
                    stochastic.minute_volatility(),
                    1.0,
                    stochastic,
                    second
                );

            require(
                a.traded_volume == b.traded_volume &&
                a.available_liquidity ==
                    b.available_liquidity &&
                a.quotes.bid == b.quotes.bid &&
                a.quotes.ask == b.quotes.ask,
                "Microstructure reproducibility failed"
            );

            require(
                a.available_liquidity >= 0 &&
                a.available_liquidity <= a.traded_volume,
                "Stochastic capacity violation"
            );
        }
    });

    run("Regime transition timing", [&] {
        const MarketEventSchedule events{
            {
                {120, MarketRegime::Volatile},
                {180, MarketRegime::Stressed},
                {240, MarketRegime::Illiquid},
                {300, MarketRegime::Normal}
            },
            {}
        };

        events.validate(390);

        require(
            events.regime_at(
                119, MarketRegime::Normal
            ) == MarketRegime::Normal,
            "Premature regime transition"
        );

        require(
            events.regime_at(
                120, MarketRegime::Normal
            ) == MarketRegime::Volatile,
            "Missing regime transition"
        );

        require(
            events.regime_at(
                180, MarketRegime::Normal
            ) == MarketRegime::Stressed,
            "Missing stress regime"
        );

        require(
            events.regime_at(
                300, MarketRegime::Normal
            ) == MarketRegime::Normal,
            "Missing regime recovery"
        );
    });

    run("Liquidity shock boundaries and overlap", [&] {
        const MarketEventSchedule events{
            {},
            {
                {100, 150, 0.5},
                {125, 175, 0.2}
            }
        };

        events.validate(390);

        close(events.liquidity_multiplier_at(99), 1.0);
        close(events.liquidity_multiplier_at(100), 0.5);
        close(events.liquidity_multiplier_at(125), 0.1);
        close(events.liquidity_multiplier_at(150), 0.2);
        close(events.liquidity_multiplier_at(175), 1.0);
    });

    run("Spread numerical safeguard", [&] {
        auto extreme = config;
        extreme.regime = MarketRegime::Stressed;
        extreme.baseline_spread_bps = 100.0;

        close(
            calculate_dynamic_spread_bps(
                1.0, 0, extreme
            ),
            500.0
        );
    });

    run("Invalid input rejection", [&] {
        require_invalid([&] {
            expected_trading_volume(-1.0, config);
        });

        require_invalid([&] {
            RandomEngine random(42);

            simulate_available_liquidity(
                -100, config, random
            );
        });

        require_invalid([] {
            construct_market_quotes(-100.0, 4.0);
        });

        require_invalid([] {
            construct_market_quotes(100.0, 20000.0);
        });

        require_invalid([] {
            MarketEventSchedule events{
                {
                    {200, MarketRegime::Stressed},
                    {100, MarketRegime::Normal}
                },
                {}
            };

            events.validate(390);
        });

        require_invalid([] {
            MarketEventSchedule events{
                {},
                {{100, 400, 0.5}}
            };

            events.validate(390);
        });
    });

    std::cout
        << "\nAll " << passed
        << " market microstructure checks passed.\n";

    return 0;
}
