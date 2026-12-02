#pragma once

#include "execution/market.hpp"

#include <cmath>
#include <stdexcept>

namespace execution {

// Information observable before an execution decision.
// Deliberately excludes realized interval volume.
struct DecisionMarketSnapshot {
    int minute;
    double bid_price;
    double ask_price;
    int observable_liquidity;
    double trailing_volatility;

    double mid_price() const {
        return bid_price + (ask_price - bid_price) / 2.0;
    }

    double spread() const {
        return ask_price - bid_price;
    }

    void validate() const {
        if (minute < 0) {
            throw std::invalid_argument(
                "Decision minute cannot be negative"
            );
        }

        if (!std::isfinite(bid_price) ||
            !std::isfinite(ask_price) ||
            bid_price <= 0.0 ||
            ask_price < bid_price) {
            throw std::invalid_argument(
                "Invalid decision-time quotes"
            );
        }

        if (observable_liquidity < 0) {
            throw std::invalid_argument(
                "Observable liquidity cannot be negative"
            );
        }

        if (!std::isfinite(trailing_volatility) ||
            trailing_volatility < 0.0) {
            throw std::invalid_argument(
                "Invalid trailing volatility"
            );
        }
    }
};

// Complete interval information.
// Only the simulator receives this structure.
struct CausalMarketInterval {
    DecisionMarketSnapshot decision;
    MarketSnapshot realized;

    void validate() const {
        decision.validate();
        realized.validate();

        if (decision.minute != realized.minute) {
            throw std::invalid_argument(
                "Decision and execution timestamps must match"
            );
        }
    }
};

} // namespace execution
