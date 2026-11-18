#pragma once

#include <cmath>
#include <stdexcept>

namespace execution {

struct MarketSnapshot {
    int minute;
    double bid_price;
    double ask_price;
    int traded_volume;
    int available_liquidity;
    double volatility;

    double mid_price() const {
        return bid_price + (ask_price - bid_price) / 2.0;
    }

    double spread() const {
        return ask_price - bid_price;
    }

    void validate() const {
        if (minute < 0) {
            throw std::invalid_argument(
                "Market minute cannot be negative"
            );
        }

        if (!std::isfinite(bid_price) ||
            !std::isfinite(ask_price) ||
            bid_price <= 0.0 ||
            ask_price < bid_price) {
            throw std::invalid_argument(
                "Invalid bid or ask price"
            );
        }

        if (traded_volume < 0 ||
            available_liquidity < 0) {
            throw std::invalid_argument(
                "Volume and liquidity cannot be negative"
            );
        }

        if (!std::isfinite(volatility) ||
            volatility < 0.0) {
            throw std::invalid_argument(
                "Invalid volatility estimate"
            );
        }
    }
};

} // namespace execution
