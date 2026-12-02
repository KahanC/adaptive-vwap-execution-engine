#include "execution/random_engine.hpp"
#include "execution/price_dynamics.hpp"
#include "execution/ewma_volatility.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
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
    double tolerance
) {
    require(
        std::isfinite(actual) &&
        std::abs(actual - expected) <= tolerance,
        "Numerical mismatch: " +
        std::to_string(actual) + " vs " +
        std::to_string(expected)
    );
}

struct RunningMoments {
    int count = 0;
    double mean = 0.0;
    double m2 = 0.0;

    void add(double value) {
        ++count;

        const double delta = value - mean;

        mean += delta / static_cast<double>(count);

        m2 += delta * (value - mean);
    }

    double variance() const {
        return m2 / static_cast<double>(count - 1);
    }

    double standard_deviation() const {
        return std::sqrt(variance());
    }
};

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
    constexpr int samples = 100000;

    const SyntheticMarketConfig config;

    std::cout << std::fixed << std::setprecision(8);

    // 1. Seeded reproducibility.

    RandomEngine first(42);
    RandomEngine second(42);
    RandomEngine different(43);

    bool found_difference = false;

    for (int i = 0; i < 1000; ++i) {
        const double a = first.standard_normal();
        const double b = second.standard_normal();
        const double c = different.standard_normal();

        require(a == b, "Same-seed reproducibility failed");

        if (a != c) {
            found_difference = true;
        }
    }

    require(found_difference,
            "Different seeds produced identical streams");

    std::cout << "PASS: Seeded reproducibility\n";

    // 2. Gaussian statistical properties.

    RandomEngine gaussian_random(1001);
    RunningMoments gaussian;

    for (int i = 0; i < samples; ++i) {
        gaussian.add(
            gaussian_random.standard_normal()
        );
    }

    close(gaussian.mean, 0.0, 0.02);
    close(gaussian.variance(), 1.0, 0.03);

    std::cout
        << "\nGaussian samples: " << samples
        << "\nGaussian mean: " << gaussian.mean
        << "\nGaussian variance: "
        << gaussian.variance()
        << "\nPASS: Gaussian moments\n";

    // 3. Mean-corrected lognormal innovations.

    RandomEngine lognormal_random(1002);
    RunningMoments lognormal;

    constexpr double noise = 0.35;

    for (int i = 0; i < samples; ++i) {
        const double value =
            lognormal_random.mean_one_lognormal(noise);

        require(value > 0.0,
                "Nonpositive lognormal innovation");

        lognormal.add(value);
    }

    const double theoretical_variance =
        std::expm1(noise * noise);

    close(lognormal.mean, 1.0, 0.015);

    close(
        lognormal.variance(),
        theoretical_variance,
        0.015
    );

    require(
        lognormal_random.mean_one_lognormal(0.0) == 1.0,
        "Zero-noise innovation must equal one"
    );

    std::cout
        << "\nLognormal mean: " << lognormal.mean
        << "\nLognormal variance: "
        << lognormal.variance()
        << "\nTheoretical variance: "
        << theoretical_variance
        << "\nPASS: Mean-corrected lognormal moments\n";

    // 4. Exact analytical GBM transition.

    const auto exact = evolve_price(
        100.0, 0.05, 0.25, 1.0, 0.0
    );

    const double expected_return =
        0.05 - 0.5 * 0.25 * 0.25;

    close(exact.log_return, expected_return, 1e-12);

    close(
        exact.next_price,
        100.0 * std::exp(expected_return),
        1e-12
    );

    std::cout << "\nPASS: Analytical GBM transition\n";

    // 5. Zero-volatility deterministic drift.

    const auto deterministic = evolve_price(
        100.0, 0.05, 0.0, 1.0, 999.0
    );

    close(
        deterministic.next_price,
        100.0 * std::exp(0.05),
        1e-12
    );

    std::cout << "PASS: Zero-volatility price dynamics\n";

    // 6. Statistical GBM log-return distribution.

    RandomEngine price_random(1003);
    RunningMoments price_returns;

    for (int i = 0; i < samples; ++i) {
        const auto transition =
            simulate_price_step(
                100.0, config, price_random
            );

        require(transition.next_price > 0.0,
                "Nonpositive simulated price");

        price_returns.add(transition.log_return);
    }

    const double expected_mean =
        (config.annual_drift -
         0.5 * config.annual_volatility *
             config.annual_volatility) *
        config.minute_time_step();

    const double expected_std =
        config.minute_volatility();

    close(
        price_returns.mean,
        expected_mean,
        5.0 * expected_std /
            std::sqrt(static_cast<double>(samples))
    );

    close(
        price_returns.standard_deviation(),
        expected_std,
        0.02 * expected_std
    );

    std::cout
        << "\nGBM return mean: "
        << price_returns.mean
        << "\nTheoretical return mean: "
        << expected_mean
        << "\nGBM volatility (bps): "
        << price_returns.standard_deviation() * 10000.0
        << "\nTheoretical volatility (bps): "
        << expected_std * 10000.0
        << "\nPASS: GBM return distribution\n";

    // 7. Regime-dependent volatility.

    std::cout << "\nRegime volatility:\n";

    for (auto regime : {
        MarketRegime::Normal,
        MarketRegime::Volatile,
        MarketRegime::Illiquid,
        MarketRegime::Stressed
    }) {
        auto regime_config = config;
        regime_config.regime = regime;

        RandomEngine random(42);

        const auto transition =
            simulate_price_step(
                100.0, regime_config, random
            );

        const auto parameters =
            regime_parameters(regime);

        close(
            transition.interval_volatility,
            config.minute_volatility() *
                parameters.volatility_multiplier,
            1e-12
        );

        std::cout
            << regime_name(regime)
            << ": "
            << transition.interval_volatility * 10000.0
            << " bps\n";
    }

    std::cout << "PASS: Regime volatility scaling\n";

    // 8. Exact EWMA recursion.

    EWMAVolatility ewma(0.001, 0.94);

    close(ewma.variance(), 0.000001, 1e-15);

    const double before_shock = ewma.volatility();

    ewma.update(0.01);

    const double expected_variance =
        0.94 * 0.000001 +
        0.06 * 0.0001;

    close(ewma.variance(), expected_variance, 1e-15);

    require(
        ewma.volatility() > before_shock,
        "EWMA failed to respond to shock"
    );

    const double peak = ewma.volatility();

    for (int i = 0; i < 50; ++i) {
        ewma.update(0.0);
    }

    close(
        ewma.variance(),
        expected_variance * std::pow(0.94, 50),
        1e-15
    );

    require(ewma.observations() == 51,
            "Incorrect EWMA observation count");

    std::cout
        << "\nEWMA initial volatility (bps): "
        << before_shock * 10000.0
        << "\nEWMA post-shock volatility (bps): "
        << peak * 10000.0
        << "\nEWMA after 50 quiet minutes (bps): "
        << ewma.volatility() * 10000.0
        << "\nPASS: EWMA recursion and shock decay\n";

    // 9. Invalid input rejection.

    require_invalid([] {
        evolve_price(-100.0, 0.05, 0.25, 1.0, 0.0);
    });

    require_invalid([] {
        evolve_price(100.0, 0.05, -0.25, 1.0, 0.0);
    });

    require_invalid([] {
        evolve_price(100.0, 0.05, 0.25, 0.0, 0.0);
    });

    require_invalid([] {
        EWMAVolatility invalid(0.01, 1.0);
    });

    require_invalid([] {
        RandomEngine random(42);
        random.mean_one_lognormal(-0.5);
    });

    require_invalid([] {
        EWMAVolatility estimator(0.01);

        estimator.update(
            std::numeric_limits<double>::infinity()
        );
    });

    std::cout
        << "\nPASS: Invalid parameter rejection"
        << "\nAll 9 stochastic dynamics checks passed.\n";

    return 0;
}
