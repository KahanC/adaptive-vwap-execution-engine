#pragma once

#include "execution/fill.hpp"
#include "execution/market_impact.hpp"
#include "execution/market_sequence.hpp"
#include "execution/schedule.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace execution {

struct ExecutionConstraints {
    double max_participation_rate = 1.0;
    double fee_per_share = 0.0;
    MarketImpactConfig market_impact{};
    bool carry_forward_unfilled = false;

    void validate() const {
        market_impact.validate();

        if (!std::isfinite(max_participation_rate) ||
            max_participation_rate <= 0.0 ||
            max_participation_rate > 1.0) {
            throw std::invalid_argument(
                "Participation rate must be in (0, 1]"
            );
        }

        if (!std::isfinite(fee_per_share) ||
            fee_per_share < 0.0) {
            throw std::invalid_argument(
                "Execution fee must be finite and nonnegative"
            );
        }
    }
};

struct ConstrainedExecutionResult {
    std::vector<ExecutionFill> fills;

    std::int64_t parent_quantity = 0;
    std::int64_t scheduled_quantity = 0;
    std::int64_t filled_quantity = 0;
    std::int64_t unfilled_quantity = 0;
    std::int64_t unscheduled_quantity = 0;
    std::int64_t remaining_quantity = 0;

    double completion_rate() const {
        return parent_quantity > 0
            ? static_cast<double>(filled_quantity) /
              static_cast<double>(parent_quantity)
            : 0.0;
    }

    double scheduled_fill_rate() const {
        return scheduled_quantity > 0
            ? static_cast<double>(filled_quantity) /
              static_cast<double>(scheduled_quantity)
            : 0.0;
    }
};

inline ConstrainedExecutionResult
simulate_constrained_execution(
    const ParentOrder& parent,
    const std::vector<ChildOrder>& schedule,
    const std::vector<MarketSnapshot>& snapshots,
    const ExecutionConstraints& constraints = {}
) {
    parent.validate();
    validate_schedule(parent, schedule);
    validate_market_sequence(snapshots);
    constraints.validate();

    if (parent.side != Side::Buy &&
        parent.side != Side::Sell) {
        throw std::invalid_argument(
            "Invalid execution side"
        );
    }

    if (schedule.empty() || snapshots.empty()) {
        throw std::invalid_argument(
            "Execution requires orders and market snapshots"
        );
    }

    auto ordered_schedule = schedule;

    std::stable_sort(
        ordered_schedule.begin(),
        ordered_schedule.end(),
        [](const ChildOrder& a, const ChildOrder& b) {
            return a.scheduled_minute < b.scheduled_minute;
        }
    );

    // Preserve the original scheduled quantity.
    std::int64_t original_scheduled_quantity = 0;

    for (const auto& child : ordered_schedule) {
        original_scheduled_quantity += child.quantity;
    }

    if (constraints.carry_forward_unfilled) {
        std::vector<ChildOrder> executable_schedule;
        executable_schedule.reserve(snapshots.size());

        std::int64_t backlog = 0;
        auto next_child = ordered_schedule.begin();

        for (const auto& market : snapshots) {
            if (market.minute < parent.start_minute) {
                continue;
            }

            if (market.minute >= parent.end_minute) {
                break;
            }

            if (next_child != ordered_schedule.end() &&
                next_child->scheduled_minute < market.minute) {
                throw std::invalid_argument(
                    "Missing market snapshot for scheduled order"
                );
            }

            // Release newly scheduled orders into the backlog.
            while (next_child != ordered_schedule.end() &&
                   next_child->scheduled_minute == market.minute) {
                backlog += next_child->quantity;
                ++next_child;
            }

            if (backlog == 0) {
                continue;
            }

            const int participation_capacity =
                static_cast<int>(std::floor(
                    constraints.max_participation_rate *
                    static_cast<double>(market.traded_volume)
                ));

            const int capacity = std::min(
                market.available_liquidity,
                participation_capacity
            );

            const int executable_quantity =
                static_cast<int>(std::min(
                    backlog,
                    static_cast<std::int64_t>(capacity)
                ));

            if (executable_quantity == 0) {
                continue;
            }

            executable_schedule.push_back(ChildOrder{
                parent.symbol,
                parent.side,
                executable_quantity,
                market.minute
            });

            backlog -= executable_quantity;
        }

        if (next_child != ordered_schedule.end()) {
            throw std::invalid_argument(
                "Missing market snapshot for scheduled order"
            );
        }

        ordered_schedule = std::move(executable_schedule);
    }

    ConstrainedExecutionResult result;
    result.parent_quantity = parent.quantity;
    result.fills.reserve(schedule.size());

    int active_minute = -1;
    int remaining_capacity = 0;
    int interval_filled_quantity = 0;

    auto snapshot = snapshots.begin();

    for (const auto& child : ordered_schedule) {
        result.scheduled_quantity += child.quantity;

        if (child.scheduled_minute != active_minute) {
            snapshot = std::lower_bound(
                snapshot,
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

            active_minute = child.scheduled_minute;
            interval_filled_quantity = 0;

            const int participation_capacity =
                static_cast<int>(std::floor(
                    constraints.max_participation_rate *
                    static_cast<double>(snapshot->traded_volume)
                ));

            remaining_capacity = std::min(
                snapshot->available_liquidity,
                participation_capacity
            );
        }

        const int filled = std::min(
            child.quantity,
            remaining_capacity
        );

        if (filled == 0) {
            continue;
        }

        // Cumulative temporary impact within this interval.
        const int cumulative_quantity =
            interval_filled_quantity + filled;

        const double previous_impact_per_share =
            calculate_market_impact_per_share(
                *snapshot,
                interval_filled_quantity,
                constraints.market_impact
            );

        const double cumulative_impact_per_share =
            calculate_market_impact_per_share(
                *snapshot,
                cumulative_quantity,
                constraints.market_impact
            );

        const double previous_impact_cost =
            previous_impact_per_share *
            static_cast<double>(interval_filled_quantity);

        const double cumulative_impact_cost =
            cumulative_impact_per_share *
            static_cast<double>(cumulative_quantity);

        const double incremental_impact_per_share =
            (cumulative_impact_cost - previous_impact_cost) /
            static_cast<double>(filled);

        if (!std::isfinite(incremental_impact_per_share) ||
            incremental_impact_per_share < 0.0) {
            throw std::overflow_error(
                "Invalid incremental market impact"
            );
        }

        const double execution_price =
            parent.side == Side::Buy
                ? snapshot->ask_price +
                    incremental_impact_per_share
                : snapshot->bid_price -
                    incremental_impact_per_share;

        if (!std::isfinite(execution_price) ||
            execution_price <= 0.0) {
            throw std::domain_error(
                "Invalid impact-adjusted execution price"
            );
        }

        const ExecutionFill fill{
            child.scheduled_minute,
            filled,
            execution_price,
            constraints.fee_per_share
        };

        fill.validate();

        result.fills.push_back(fill);
        result.filled_quantity += filled;
        remaining_capacity -= filled;
        interval_filled_quantity += filled;
    }

    // Retried quantities must not inflate scheduled quantity.
    result.scheduled_quantity = original_scheduled_quantity;

    result.unfilled_quantity =
        result.scheduled_quantity - result.filled_quantity;

    result.unscheduled_quantity =
        result.parent_quantity - result.scheduled_quantity;

    result.remaining_quantity =
        result.parent_quantity - result.filled_quantity;

    return result;
}

} // namespace execution
