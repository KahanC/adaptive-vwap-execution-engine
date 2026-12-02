#pragma once

#include "execution/causal_adaptive_vwap.hpp"
#include "execution/constrained_simulator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace execution {

struct CausalExecutionRecord {
    int minute;
    int remaining_before;
    int requested_quantity;
    int available_capacity;
    int filled_quantity;
    int remaining_after;
};

struct CausalExecutionResult {
    std::vector<ExecutionFill> fills;
    std::vector<CausalExecutionRecord> decisions;

    int parent_quantity = 0;
    int filled_quantity = 0;
    int remaining_quantity = 0;

    std::int64_t total_requested_quantity = 0;

    double completion_rate() const {
        return parent_quantity > 0
            ? static_cast<double>(filled_quantity) /
              static_cast<double>(parent_quantity)
            : 0.0;
    }
};

inline CausalExecutionResult simulate_causal_execution(
    const ParentOrder& parent,
    const std::vector<double>& volume_profile,
    const std::vector<CausalMarketInterval>& intervals,
    const CausalAdaptiveVWAPConfig& strategy_config = {},
    const ExecutionConstraints& constraints = {}
) {
    parent.validate();
    strategy_config.validate();
    constraints.validate();

    if (constraints.carry_forward_unfilled) {
        throw std::invalid_argument(
            "Causal strategy already manages residual inventory"
        );
    }

    if (intervals.size() != volume_profile.size()) {
        throw std::invalid_argument(
            "Causal interval and volume profile lengths must match"
        );
    }

    CausalAdaptiveVWAP strategy(
        parent,
        volume_profile,
        strategy_config
    );

    CausalExecutionResult result;

    result.parent_quantity = parent.quantity;
    result.remaining_quantity = parent.quantity;

    result.fills.reserve(intervals.size());
    result.decisions.reserve(intervals.size());

    for (const auto& interval : intervals) {
        interval.decision.validate();

        const int remaining_before =
            strategy.remaining_quantity();

        // Strategy receives only decision-time information.
        const int requested =
            strategy.request_quantity(interval.decision);

        // Realized market information is used only after
        // the execution decision has been made.
        interval.validate();

        const auto& market = interval.realized;

        const int participation_capacity =
            static_cast<int>(std::floor(
                constraints.max_participation_rate *
                static_cast<double>(market.traded_volume)
            ));

        const int capacity = std::min(
            market.available_liquidity,
            participation_capacity
        );

        const int filled = std::min(
            requested,
            capacity
        );

        if (filled > 0) {
            const double price =
                calculate_impact_adjusted_price(
                    parent.side,
                    market,
                    filled,
                    constraints.market_impact
                );

            const ExecutionFill fill{
                market.minute,
                filled,
                price,
                constraints.fee_per_share
            };

            fill.validate();
            result.fills.push_back(fill);
        }

        strategy.apply_execution_feedback(filled);

        result.total_requested_quantity += requested;

        result.decisions.push_back({
            market.minute,
            remaining_before,
            requested,
            capacity,
            filled,
            strategy.remaining_quantity()
        });
    }

    result.filled_quantity =
        strategy.filled_quantity();

    result.remaining_quantity =
        strategy.remaining_quantity();

    if (!strategy.horizon_exhausted() ||
        strategy.awaiting_feedback() ||
        result.filled_quantity +
            result.remaining_quantity != parent.quantity) {
        throw std::logic_error(
            "Causal execution accounting invariant violated"
        );
    }

    return result;
}

} // namespace execution
