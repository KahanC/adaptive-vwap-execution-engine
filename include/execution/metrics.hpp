#pragma once

#include "execution/fill.hpp"
#include "execution/order.hpp"

#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace execution {

struct ExecutionMetrics {
    std::int64_t filled_quantity;
    double average_price;
    double total_notional;
    double total_fees;
    double slippage_bps;
    double executed_shortfall;
};

inline ExecutionMetrics calculate_metrics(
    const ParentOrder& parent,
    const std::vector<ExecutionFill>& fills,
    double benchmark_price
) {
    parent.validate();

    if (!std::isfinite(benchmark_price) ||
        benchmark_price <= 0.0) {
        throw std::invalid_argument("Invalid benchmark price");
    }

    if (fills.empty()) {
        throw std::invalid_argument("No execution fills provided");
    }

    std::int64_t total_quantity = 0;
    double total_notional = 0.0;
    double total_fees = 0.0;

    for (const auto& fill : fills) {
        fill.validate();

        if (fill.minute < parent.start_minute ||
            fill.minute >= parent.end_minute) {
            throw std::invalid_argument(
                "Fill outside parent execution window"
            );
        }

        total_quantity += fill.quantity;

        if (total_quantity > parent.quantity) {
            throw std::invalid_argument(
                "Filled quantity exceeds parent order"
            );
        }

        total_notional += fill.notional();
        total_fees += fill.total_fees();
    }

    const double average_price =
        total_notional / static_cast<double>(total_quantity);

    const double direction =
        parent.side == Side::Buy ? 1.0 : -1.0;

    const double price_difference =
        direction * (average_price - benchmark_price);

    const double slippage_bps =
        price_difference / benchmark_price * 10000.0;

    const double executed_shortfall =
        price_difference * static_cast<double>(total_quantity)
        + total_fees;

    if (!std::isfinite(total_notional) ||
        !std::isfinite(total_fees) ||
        !std::isfinite(slippage_bps) ||
        !std::isfinite(executed_shortfall)) {
        throw std::overflow_error(
            "Non-finite execution metrics"
        );
    }

    return {
        total_quantity,
        average_price,
        total_notional,
        total_fees,
        slippage_bps,
        executed_shortfall
    };
}

} // namespace execution
