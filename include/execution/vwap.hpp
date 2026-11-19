#pragma once

#include "execution/order.hpp"
#include "execution/schedule.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace execution {

inline std::vector<ChildOrder> generate_vwap_schedule(
    const ParentOrder& parent,
    const std::vector<double>& volume_profile
) {
    parent.validate();

    const int duration = parent.end_minute - parent.start_minute;

    if (volume_profile.empty() ||
        volume_profile.size() > static_cast<std::size_t>(duration) ||
        volume_profile.size() >
            static_cast<std::size_t>(parent.quantity)) {
        throw std::invalid_argument("Invalid VWAP profile length");
    }

    double total_weight = 0.0;

    for (double weight : volume_profile) {
        if (!std::isfinite(weight) || weight <= 0.0) {
            throw std::invalid_argument(
                "VWAP volume weights must be finite and positive"
            );
        }
        total_weight += weight;
    }

    if (!std::isfinite(total_weight)) {
        throw std::invalid_argument("VWAP weight total is not finite");
    }

    const std::size_t n = volume_profile.size();

    std::vector<int> quantities(n, 1);
    const int remaining = parent.quantity - static_cast<int>(n);

    std::vector<double> fractional(n, 0.0);
    int allocated = 0;

    for (std::size_t i = 0; i < n; ++i) {
        const double exact =
            static_cast<double>(remaining) *
            (volume_profile[i] / total_weight);

        const int whole = static_cast<int>(std::floor(exact));

        quantities[i] += whole;
        allocated += whole;
        fractional[i] = exact - whole;
    }

    const int leftover = remaining - allocated;

    std::vector<std::size_t> indices(n);

    for (std::size_t i = 0; i < n; ++i) {
        indices[i] = i;
    }

    std::stable_sort(
        indices.begin(),
        indices.end(),
        [&](std::size_t a, std::size_t b) {
            return fractional[a] > fractional[b];
        }
    );

    for (int i = 0; i < leftover; ++i) {
        ++quantities[indices[static_cast<std::size_t>(i)]];
    }

    std::vector<ChildOrder> schedule;
    schedule.reserve(n);

    for (std::size_t i = 0; i < n; ++i) {
        const int minute =
            parent.start_minute +
            static_cast<int>(
                (static_cast<long long>(i) * duration) /
                static_cast<long long>(n)
            );

        schedule.push_back({
            parent.symbol,
            parent.side,
            quantities[i],
            minute
        });
    }

    validate_schedule(parent, schedule);
    return schedule;
}

} // namespace execution
