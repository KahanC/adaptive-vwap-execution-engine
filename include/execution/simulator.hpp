#pragma once

#include "execution/fill.hpp"
#include "execution/market_sequence.hpp"
#include "execution/schedule.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace execution {

inline std::vector<ExecutionFill> simulate_execution(
    const ParentOrder& parent,
    const std::vector<ChildOrder>& schedule,
    const std::vector<MarketSnapshot>& snapshots,
    double fee_per_share = 0.0
) {
    parent.validate();
    validate_schedule(parent, schedule);
    validate_market_sequence(snapshots);

    if (parent.side != Side::Buy &&
        parent.side != Side::Sell) {
        throw std::invalid_argument(
            "Invalid execution side"
        );
    }

    if (!std::isfinite(fee_per_share) ||
        fee_per_share < 0.0) {
        throw std::invalid_argument(
            "Execution fee must be finite and nonnegative"
        );
    }

    if (schedule.empty() || snapshots.empty()) {
        throw std::invalid_argument(
            "Execution requires orders and market snapshots"
        );
    }

    std::vector<ExecutionFill> fills;
    fills.reserve(schedule.size());

    for (const auto& child : schedule) {
        const auto snapshot = std::lower_bound(
            snapshots.begin(),
            snapshots.end(),
            child.scheduled_minute,
            [](const MarketSnapshot& market, int minute) {
                return market.minute < minute;
            }
        );

        if (snapshot == snapshots.end() ||
            snapshot->minute != child.scheduled_minute) {
            throw std::invalid_argument(
                "Missing market snapshot for scheduled order"
            );
        }

        const double execution_price =
            parent.side == Side::Buy
                ? snapshot->ask_price
                : snapshot->bid_price;

        const ExecutionFill fill{
            child.scheduled_minute,
            child.quantity,
            execution_price,
            fee_per_share
        };

        fill.validate();
        fills.push_back(fill);
    }

    std::stable_sort(
        fills.begin(),
        fills.end(),
        [](const ExecutionFill& a, const ExecutionFill& b) {
            return a.minute < b.minute;
        }
    );

    return fills;
}

} // namespace execution
