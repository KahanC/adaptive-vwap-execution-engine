#pragma once

#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace execution {

enum class MarketRegime {
    Normal,
    Volatile,
    Illiquid,
    Stressed
};

inline const char* regime_name(MarketRegime regime) {
    switch (regime) {
        case MarketRegime::Normal:
            return "Normal";
        case MarketRegime::Volatile:
            return "Volatile";
        case MarketRegime::Illiquid:
            return "Illiquid";
        case MarketRegime::Stressed:
            return "Stressed";
    }

    throw std::invalid_argument("Unknown market regime");
}

struct RegimeParameters {
    double volatility_multiplier;
    double volume_multiplier;
    double liquidity_multiplier;
    double spread_multiplier;
};

inline RegimeParameters regime_parameters(
    MarketRegime regime
) {
    switch (regime) {
        case MarketRegime::Normal:
            return {1.0, 1.0, 1.0, 1.0};

        case MarketRegime::Volatile:
            return {2.0, 1.5, 0.8, 1.8};

        case MarketRegime::Illiquid:
            return {1.2, 0.5, 0.35, 2.5};

        case MarketRegime::Stressed:
            return {3.5, 1.8, 0.25, 4.0};
    }

    throw std::invalid_argument("Unknown market regime");
}

struct SyntheticMarketConfig {
    double initial_price = 100.0;

    double annual_drift = 0.05;
    double annual_volatility = 0.25;

    int trading_days_per_year = 252;
    int trading_minutes_per_day = 390;

    double average_volume_per_minute = 2000.0;
    double baseline_liquidity_fraction = 0.20;
    double baseline_spread_bps = 4.0;

    double volume_noise = 0.35;
    double liquidity_noise = 0.25;

    double volume_seasonality_strength = 2.0;
    double volume_seasonality_exponent = 2.0;

    double volatility_ewma_decay = 0.94;

    MarketRegime regime = MarketRegime::Normal;

    std::uint64_t seed = 42;

    void validate() const {
        const auto positive = [](double x) {
            return std::isfinite(x) && x > 0.0;
        };

        const auto nonnegative = [](double x) {
            return std::isfinite(x) && x >= 0.0;
        };

        if (!positive(initial_price) ||
            !std::isfinite(annual_drift) ||
            !nonnegative(annual_volatility)) {
            throw std::invalid_argument(
                "Invalid synthetic price parameters"
            );
        }

        if (trading_days_per_year <= 0 ||
            trading_minutes_per_day <= 0) {
            throw std::invalid_argument(
                "Invalid trading calendar"
            );
        }

        if (!positive(average_volume_per_minute) ||
            !nonnegative(baseline_liquidity_fraction) ||
            baseline_liquidity_fraction > 1.0 ||
            !nonnegative(baseline_spread_bps) ||
            baseline_spread_bps >= 20000.0) {
            throw std::invalid_argument(
                "Invalid market microstructure parameters"
            );
        }

        if (!nonnegative(volume_noise) ||
            !nonnegative(liquidity_noise)) {
            throw std::invalid_argument(
                "Invalid stochastic noise parameters"
            );
        }

        if (!nonnegative(volume_seasonality_strength) ||
            !positive(volume_seasonality_exponent)) {
            throw std::invalid_argument(
                "Invalid intraday volume seasonality"
            );
        }

        if (!std::isfinite(volatility_ewma_decay) ||
            volatility_ewma_decay < 0.0 ||
            volatility_ewma_decay >= 1.0) {
            throw std::invalid_argument(
                "Invalid EWMA decay parameter"
            );
        }

        const auto parameters = regime_parameters(regime);

        if (baseline_spread_bps *
                parameters.spread_multiplier >= 20000.0) {
            throw std::invalid_argument(
                "Regime-adjusted spread is too large"
            );
        }
    }

    double trading_minutes_per_year() const {
        return static_cast<double>(trading_days_per_year) *
               static_cast<double>(trading_minutes_per_day);
    }

    double minute_time_step() const {
        return 1.0 / trading_minutes_per_year();
    }

    double minute_volatility() const {
        return annual_volatility /
               std::sqrt(trading_minutes_per_year());
    }
};

} // namespace execution
