#pragma once

#include "execution/synthetic_market_config.hpp"
#include "execution/random_engine.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace execution {

struct MarketQuotes {
    double bid;
    double ask;
    double spread_bps;
};

struct MicrostructureState {
    int traded_volume;
    int available_liquidity;
    MarketQuotes quotes;
};

inline int checked_share_quantity(double quantity) {
    if (!std::isfinite(quantity) ||
        quantity < 0.0 ||
        quantity >
            static_cast<double>(
                std::numeric_limits<int>::max()
            )) {
        throw std::overflow_error(
            "Invalid simulated share quantity"
        );
    }

    return static_cast<int>(std::floor(quantity));
}

inline double expected_trading_volume(
    double volume_weight,
    const SyntheticMarketConfig& config
) {
    config.validate();

    if (!std::isfinite(volume_weight) ||
        volume_weight <= 0.0) {
        throw std::invalid_argument(
            "Invalid historical volume weight"
        );
    }

    const auto regime =
        regime_parameters(config.regime);

    const double expected =
        config.average_volume_per_minute *
        volume_weight *
        regime.volume_multiplier;

    if (!std::isfinite(expected) ||
        expected <= 0.0) {
        throw std::overflow_error(
            "Invalid expected trading volume"
        );
    }

    return expected;
}

inline int simulate_trading_volume(
    double volume_weight,
    const SyntheticMarketConfig& config,
    RandomEngine& random
) {
    const double expected =
        expected_trading_volume(volume_weight, config);

    const double realized =
        expected *
        random.mean_one_lognormal(config.volume_noise);

    return checked_share_quantity(realized);
}

inline int simulate_available_liquidity(
    int traded_volume,
    const SyntheticMarketConfig& config,
    RandomEngine& random,
    double liquidity_shock = 1.0
) {
    config.validate();

    if (traded_volume < 0 ||
        !std::isfinite(liquidity_shock) ||
        liquidity_shock < 0.0) {
        throw std::invalid_argument(
            "Invalid liquidity parameters"
        );
    }

    const auto regime =
        regime_parameters(config.regime);

    const double innovation =
        random.mean_one_lognormal(
            config.liquidity_noise
        );

    const double fraction =
        config.baseline_liquidity_fraction *
        regime.liquidity_multiplier *
        innovation *
        liquidity_shock;

    if (!std::isfinite(fraction)) {
        throw std::overflow_error(
            "Invalid simulated liquidity fraction"
        );
    }

    const double bounded_fraction =
        std::clamp(fraction, 0.0, 1.0);

    return checked_share_quantity(
        static_cast<double>(traded_volume) *
        bounded_fraction
    );
}

inline double calculate_dynamic_spread_bps(
    double minute_volatility,
    int available_liquidity,
    const SyntheticMarketConfig& config
) {
    config.validate();

    if (!std::isfinite(minute_volatility) ||
        minute_volatility < 0.0 ||
        available_liquidity < 0) {
        throw std::invalid_argument(
            "Invalid spread model parameters"
        );
    }

    const auto regime =
        regime_parameters(config.regime);

    const double reference_volatility =
        config.minute_volatility();

    const double reference_liquidity =
        config.average_volume_per_minute *
        config.baseline_liquidity_fraction;

    double volatility_adjustment = 1.0;

    if (reference_volatility > 0.0) {
        volatility_adjustment = std::clamp(
            std::sqrt(
                minute_volatility /
                reference_volatility
            ),
            0.5,
            4.0
        );
    }

    double liquidity_adjustment = 1.0;

    if (reference_liquidity > 0.0) {
        liquidity_adjustment = std::clamp(
            std::sqrt(
                reference_liquidity /
                static_cast<double>(
                    std::max(available_liquidity, 1)
                )
            ),
            0.5,
            4.0
        );
    }

    const double spread =
        config.baseline_spread_bps *
        regime.spread_multiplier *
        volatility_adjustment *
        liquidity_adjustment;

    if (!std::isfinite(spread) || spread < 0.0) {
        throw std::overflow_error(
            "Invalid simulated bid-ask spread"
        );
    }

    // Synthetic numerical safeguard: 5% maximum spread.
    return std::min(spread, 500.0);
}

inline MarketQuotes construct_market_quotes(
    double midpoint,
    double spread_bps
) {
    if (!std::isfinite(midpoint) ||
        midpoint <= 0.0 ||
        !std::isfinite(spread_bps) ||
        spread_bps < 0.0 ||
        spread_bps >= 20000.0) {
        throw std::invalid_argument(
            "Invalid market quote parameters"
        );
    }

    const double half_spread =
        spread_bps / 20000.0;

    const double bid =
        midpoint * (1.0 - half_spread);

    const double ask =
        midpoint * (1.0 + half_spread);

    if (!std::isfinite(bid) ||
        !std::isfinite(ask) ||
        bid <= 0.0 ||
        ask < bid) {
        throw std::overflow_error(
            "Invalid generated market quotes"
        );
    }

    return {bid, ask, spread_bps};
}

inline MicrostructureState simulate_microstructure(
    double midpoint,
    double minute_volatility,
    double volume_weight,
    const SyntheticMarketConfig& config,
    RandomEngine& random,
    double liquidity_shock = 1.0
) {
    const int volume =
        simulate_trading_volume(
            volume_weight,
            config,
            random
        );

    const int liquidity =
        simulate_available_liquidity(
            volume,
            config,
            random,
            liquidity_shock
        );

    const double spread =
        calculate_dynamic_spread_bps(
            minute_volatility,
            liquidity,
            config
        );

    return {
        volume,
        liquidity,
        construct_market_quotes(midpoint, spread)
    };
}

} // namespace execution
