#pragma once

#include "execution/synthetic_market_config.hpp"

#include <cmath>
#include <stdexcept>
#include <vector>

namespace execution {

struct RegimeTransition {
    int minute;
    MarketRegime regime;
};

struct LiquidityShock {
    int start_minute;
    int end_minute;
    double multiplier;
};

struct MarketEventSchedule {
    std::vector<RegimeTransition> regime_transitions;
    std::vector<LiquidityShock> liquidity_shocks;

    void validate(int session_minutes) const {
        if (session_minutes <= 0) {
            throw std::invalid_argument(
                "Invalid market event horizon"
            );
        }

        int previous_minute = -1;

        for (const auto& transition :
             regime_transitions) {

            if (transition.minute < 0 ||
                transition.minute >= session_minutes ||
                transition.minute <= previous_minute) {
                throw std::invalid_argument(
                    "Invalid regime transition sequence"
                );
            }

            regime_parameters(transition.regime);

            previous_minute = transition.minute;
        }

        for (const auto& shock : liquidity_shocks) {
            if (shock.start_minute < 0 ||
                shock.end_minute <= shock.start_minute ||
                shock.end_minute > session_minutes ||
                !std::isfinite(shock.multiplier) ||
                shock.multiplier < 0.0 ||
                shock.multiplier > 1.0) {
                throw std::invalid_argument(
                    "Invalid liquidity shock"
                );
            }
        }
    }

    MarketRegime regime_at(
        int minute,
        MarketRegime initial_regime
    ) const {
        if (minute < 0) {
            throw std::invalid_argument(
                "Invalid market event minute"
            );
        }

        regime_parameters(initial_regime);

        MarketRegime current = initial_regime;

        for (const auto& transition :
             regime_transitions) {
            if (transition.minute > minute) {
                break;
            }

            current = transition.regime;
        }

        return current;
    }

    double liquidity_multiplier_at(int minute) const {
        if (minute < 0) {
            throw std::invalid_argument(
                "Invalid market event minute"
            );
        }

        double multiplier = 1.0;

        for (const auto& shock : liquidity_shocks) {
            if (minute >= shock.start_minute &&
                minute < shock.end_minute) {
                multiplier *= shock.multiplier;
            }
        }

        return multiplier;
    }
};

} // namespace execution
