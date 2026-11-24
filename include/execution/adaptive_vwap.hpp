
#pragma once

#include "execution/market_sequence.hpp"
#include "execution/vwap.hpp"

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace execution {

inline std::vector<ChildOrder> generate_adaptive_vwap_schedule(
    const ParentOrder& parent,
    const std::vector<double>& volume_profile,
    const std::vector<MarketSnapshot>& snapshots,
    double liquidity_sensitivity = 1.0,
    double volatility_sensitivity = 1.0
) {
    parent.validate();
    validate_market_sequence(snapshots);

    const int duration =
        parent.end_minute - parent.start_minute;

    const std::size_t n = volume_profile.size();

    if (n == 0 ||
        n > static_cast<std::size_t>(duration) ||
        n > static_cast<std::size_t>(parent.quantity) ||
        snapshots.size() != n) {
        throw std::invalid_argument(
            "Invalid adaptive VWAP input lengths"
        );
    }

    if (!std::isfinite(liquidity_sensitivity) ||
        !std::isfinite(volatility_sensitivity) ||
        liquidity_sensitivity < 0.0 ||
        volatility_sensitivity < 0.0) {
        throw std::invalid_argument(
            "Adaptive sensitivities must be finite and nonnegative"
        );
    }

    double total_liquidity = 0.0;

    for (std::size_t i = 0; i < n; ++i) {
        if (!std::isfinite(volume_profile[i]) ||
            volume_profile[i] <= 0.0) {
            throw std::invalid_argument(
                "Volume weights must be finite and positive"
            );
        }

        const int expected_minute =
            parent.start_minute +
            static_cast<int>(
                (static_cast<long long>(i) * duration) /
                static_cast<long long>(n)
            );

        if (snapshots[i].minute != expected_minute) {
            throw std::invalid_argument(
                "Market snapshots must match scheduled minutes"
            );
        }

        total_liquidity +=
            static_cast<double>(snapshots[i].available_liquidity);
    }

    if (!std::isfinite(total_liquidity) ||
        total_liquidity <= 0.0) {
        throw std::invalid_argument(
            "Total available liquidity must be positive"
        );
    }

    const double reference_liquidity =
        total_liquidity / static_cast<double>(n);

    std::vector<double> adjusted_weights;
    adjusted_weights.reserve(n);

    double maximum_weight = 0.0;

    for (std::size_t i = 0; i < n; ++i) {
       // Never schedule orders in zero-liquidity intervals,
// even when liquidity sensitivity is disabled.
if (snapshots[i].available_liquidity == 0) {
    adjusted_weights.push_back(0.0);
    continue;
}
	 const double liquidity_ratio =
            static_cast<double>(snapshots[i].available_liquidity) /
            reference_liquidity;

        const double liquidity_factor =
            std::pow(liquidity_ratio, liquidity_sensitivity);

        const double volatility_factor =
            1.0 /
            (1.0 +
             volatility_sensitivity * snapshots[i].volatility);

        const double weight =
            volume_profile[i] *
            liquidity_factor *
            volatility_factor;

        if (!std::isfinite(weight) || weight < 0.0) {
            throw std::invalid_argument(
                "Invalid adaptive VWAP weight"
            );
        }

        adjusted_weights.push_back(weight);

        if (weight > maximum_weight) {
            maximum_weight = weight;
        }
    }

    if (maximum_weight <= 0.0) {
        throw std::invalid_argument(
            "Adaptive VWAP requires positive adjusted weights"
        );
    }

    // Normalize weights and retain only executable intervals.
std::vector<double> active_weights;
std::vector<std::size_t> active_indices;

for (std::size_t i = 0; i < adjusted_weights.size(); ++i) {
    const double normalized = adjusted_weights[i] / maximum_weight;

    if (normalized > 0.0) {
        active_weights.push_back(normalized);
        active_indices.push_back(i);
    }
}

if (active_weights.empty()) {
    throw std::invalid_argument("No executable VWAP intervals");
}

// Every child order must contain at least one share.
if (active_weights.size() >
    static_cast<std::size_t>(parent.quantity)) {
    throw std::invalid_argument(
        "Insufficient quantity for active VWAP intervals"
    );
}

// Allocate using the existing validated VWAP algorithm.
auto schedule = generate_vwap_schedule(parent, active_weights);

// Restore each interval's original scheduled minute.
for (std::size_t i = 0; i < schedule.size(); ++i) {
    schedule[i].scheduled_minute = snapshots[active_indices[i]].minute;
}

validate_schedule(parent, schedule);
return schedule;
}

} // namespace execution
