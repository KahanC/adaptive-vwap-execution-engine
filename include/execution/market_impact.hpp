
#pragma once

#include "execution/market.hpp"
#include "execution/order.hpp"

#include <cmath>
#include <stdexcept>

namespace execution {

// Configurable square-root temporary market impact model.
// Volatility is expressed as a decimal (0.01 = 1%).
struct MarketImpactConfig {
    double coefficient = 0.0;

    void validate() const {
        if (!std::isfinite(coefficient) ||
            coefficient < 0.0) {
            throw std::invalid_argument(
                "Market impact coefficient must be finite "
                "and nonnegative"
            );
        }
    }
};

// Dimensionless relative market impact:
// I = eta * sigma * sqrt(Q / V)
inline double calculate_relative_market_impact(
    const MarketSnapshot& market,
    int executed_quantity,
    const MarketImpactConfig& config = {}
) {
    market.validate();
    config.validate();

    if (executed_quantity < 0) {
        throw std::invalid_argument(
            "Executed quantity cannot be negative"
        );
    }

    if (executed_quantity == 0) {
        return 0.0;
    }

    if (market.traded_volume <= 0) {
        throw std::invalid_argument(
            "Positive execution requires positive market volume"
        );
    }

    if (executed_quantity > market.traded_volume) {
        throw std::invalid_argument(
            "Executed quantity exceeds market traded volume"
        );
    }

    if (config.coefficient == 0.0 ||
        market.volatility == 0.0) {
        return 0.0;
    }

    const double participation =
        static_cast<double>(executed_quantity) /
        static_cast<double>(market.traded_volume);

    const double impact =
        config.coefficient *
        (market.volatility * std::sqrt(participation));

    if (!std::isfinite(impact)) {
        throw std::overflow_error(
            "Non-finite relative market impact"
        );
    }

    return impact;
}

// Convert relative impact into currency units per share.
inline double calculate_market_impact_per_share(
    const MarketSnapshot& market,
    int executed_quantity,
    const MarketImpactConfig& config = {}
) {
    const double relative_impact =
        calculate_relative_market_impact(
            market,
            executed_quantity,
            config
        );

    const double impact_per_share =
        market.mid_price() * relative_impact;

    if (!std::isfinite(impact_per_share)) {
        throw std::overflow_error(
            "Non-finite market impact per share"
        );
    }

    return impact_per_share;
}

// Apply adverse temporary impact to the executable quote.
inline double calculate_impact_adjusted_price(
    Side side,
    const MarketSnapshot& market,
    int executed_quantity,
    const MarketImpactConfig& config = {}
) {
    if (side != Side::Buy && side != Side::Sell) {
        throw std::invalid_argument(
            "Invalid execution side"
        );
    }

    const double impact_per_share =
        calculate_market_impact_per_share(
            market,
            executed_quantity,
            config
        );

    const double adjusted_price =
        side == Side::Buy
            ? market.ask_price + impact_per_share
            : market.bid_price - impact_per_share;

    if (!std::isfinite(adjusted_price) ||
        adjusted_price <= 0.0) {
        throw std::domain_error(
            "Invalid impact-adjusted execution price"
        );
    }

    return adjusted_price;
}

} // namespace execution

