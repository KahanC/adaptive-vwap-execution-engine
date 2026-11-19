#pragma once

#include "execution/order.hpp"
#include "execution/schedule.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace execution {

inline std::vector<ChildOrder> generate_twap_schedule(
    const ParentOrder& parent,
    int intervals
) {
    parent.validate();

    if (intervals <= 0) {
        throw std::invalid_argument(
            "TWAP intervals must be positive"
        );
    }

    const int duration =
        parent.end_minute - parent.start_minute;

    if (intervals > duration) {
        throw std::invalid_argument(
            "TWAP intervals exceed available minutes"
        );
    }

    const int actual_intervals =
        std::min(intervals, parent.quantity);

    const int base_quantity =
        parent.quantity / actual_intervals;

    const int remainder =
        parent.quantity % actual_intervals;

    std::vector<ChildOrder> schedule;
    schedule.reserve(static_cast<std::size_t>(actual_intervals));

    for (int i = 0; i < actual_intervals; ++i) {
        const int minute =
            parent.start_minute +
            static_cast<int>(
                (static_cast<long long>(i) * duration)
                / actual_intervals
            );

        const int quantity =
            base_quantity + (i < remainder ? 1 : 0);

        schedule.push_back({
        parent.symbol,
        parent.side,
        quantity,
        minute       
        });
    }

    validate_schedule(parent, schedule);

    return schedule;
}

} // namespace execution
