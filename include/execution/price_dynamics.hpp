#pragma once

#include "execution/synthetic_market_config.hpp"
#include "execution/random_engine.hpp"

#include <cmath>
#include <stdexcept>

namespace execution {

struct PriceTransition {
    double previous_price;
    double next_price;
    double log_return;
    double annualized_volatility;
    double interval_volatility;
};

inline PriceTransition evolve_price(
    double current_price,
    double annual_drift,
    double annual_volatility,
    double time_step,
    double standard_normal
) {
    if (!std::isfinite(current_price) ||
        current_price <= 0.0 ||
        !std::isfinite(annual_drift) ||
        !std::isfinite(annual_volatility) ||
        annual_volatility < 0.0 ||
        !std::isfinite(time_step) ||
        time_step <= 0.0 ||
        !std::isfinite(standard_normal)) {
        throw std::invalid_argument(
            "Invalid stochastic price parameters"
        );
    }

    const double interval_volatility =
        annual_volatility * std::sqrt(time_step);

    const double log_return =
        annual_drift * time_step -
        0.5 * interval_volatility *
            interval_volatility +
        interval_volatility * standard_normal;

    const double next_price =
        current_price * std::exp(log_return);

    if (!std::isfinite(interval_volatility) ||
        !std::isfinite(log_return) ||
        !std::isfinite(next_price) ||
        next_price <= 0.0) {
        throw std::overflow_error(
            "Invalid stochastic price transition"
        );
    }

    return {
        current_price,
        next_price,
        log_return,
        annual_volatility,
        interval_volatility
    };
}

inline PriceTransition simulate_price_step(
    double current_price,
    const SyntheticMarketConfig& config,
    RandomEngine& random
) {
    config.validate();

    const auto regime =
        regime_parameters(config.regime);

    const double annualized_volatility =
        config.annual_volatility *
        regime.volatility_multiplier;

    return evolve_price(
        current_price,
        config.annual_drift,
        annualized_volatility,
        config.minute_time_step(),
        random.standard_normal()
    );
}

} // namespace execution
