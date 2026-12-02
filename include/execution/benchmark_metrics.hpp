#pragma once

#include "execution/metrics.hpp"
#include "execution/market_sequence.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace execution {

struct BenchmarkPrices {
    double arrival_price;
    double terminal_price;
    std::optional<double> market_vwap;

    void validate() const {
        if (!std::isfinite(arrival_price) ||
            arrival_price <= 0.0 ||
            !std::isfinite(terminal_price) ||
            terminal_price <= 0.0) {
            throw std::invalid_argument(
                "Invalid arrival or terminal benchmark price"
            );
        }

        if (market_vwap.has_value() &&
            (!std::isfinite(*market_vwap) ||
             *market_vwap <= 0.0)) {
            throw std::invalid_argument(
                "Invalid market VWAP benchmark"
            );
        }
    }
};

struct BenchmarkMetrics {
    std::int64_t parent_quantity = 0;
    std::int64_t filled_quantity = 0;
    std::int64_t remaining_quantity = 0;

    double completion_rate = 0.0;

    std::optional<double> average_execution_price;
    std::optional<double> arrival_slippage_bps;
    std::optional<double> vwap_slippage_bps;

    double total_notional = 0.0;
    double total_fees = 0.0;

    double executed_shortfall = 0.0;
    double residual_opportunity_cost = 0.0;
    double total_implementation_shortfall = 0.0;
    double implementation_shortfall_bps = 0.0;
};

inline std::optional<double> calculate_market_vwap_proxy(
    const ParentOrder& parent,
    const std::vector<MarketSnapshot>& snapshots
) {
    parent.validate();
    validate_market_sequence(snapshots);

    long double weighted_notional = 0.0L;
    long double total_volume = 0.0L;

    for (const auto& market : snapshots) {
        if (market.minute < parent.start_minute ||
            market.minute >= parent.end_minute) {
            continue;
        }

        const long double volume =
            static_cast<long double>(market.traded_volume);

        weighted_notional +=
            static_cast<long double>(market.mid_price()) *
            volume;

        total_volume += volume;
    }

    if (total_volume == 0.0L) {
        return std::nullopt;
    }

    const double vwap = static_cast<double>(
        weighted_notional / total_volume
    );

    if (!std::isfinite(vwap) || vwap <= 0.0) {
        throw std::overflow_error(
            "Invalid calculated market VWAP"
        );
    }

    return vwap;
}

inline BenchmarkMetrics calculate_benchmark_metrics(
    const ParentOrder& parent,
    const std::vector<ExecutionFill>& fills,
    const BenchmarkPrices& prices
) {
    parent.validate();
    prices.validate();

    if (parent.side != Side::Buy &&
        parent.side != Side::Sell) {
        throw std::invalid_argument(
            "Invalid benchmark execution side"
        );
    }

    BenchmarkMetrics result;

    result.parent_quantity = parent.quantity;

    const double direction =
        parent.side == Side::Buy ? 1.0 : -1.0;

    // Reuse existing validated execution metrics.
    // Empty executions remain valid benchmark outcomes.
    if (!fills.empty()) {
        const auto executed = calculate_metrics(
            parent,
            fills,
            prices.arrival_price
        );

        result.filled_quantity =
            executed.filled_quantity;

        result.average_execution_price =
            executed.average_price;

        result.total_notional =
            executed.total_notional;

        result.total_fees =
            executed.total_fees;

        result.arrival_slippage_bps =
            executed.slippage_bps;

        result.executed_shortfall =
            executed.executed_shortfall;

        if (prices.market_vwap.has_value()) {
            result.vwap_slippage_bps =
                direction *
                (executed.average_price -
                 *prices.market_vwap) /
                *prices.market_vwap * 10000.0;
        }
    }

    result.remaining_quantity =
        result.parent_quantity -
        result.filled_quantity;

    result.completion_rate =
        static_cast<double>(result.filled_quantity) /
        static_cast<double>(result.parent_quantity);

    result.residual_opportunity_cost =
        direction *
        static_cast<double>(result.remaining_quantity) *
        (prices.terminal_price - prices.arrival_price);

    result.total_implementation_shortfall =
        result.executed_shortfall +
        result.residual_opportunity_cost;

    const long double arrival_notional =
        static_cast<long double>(parent.quantity) *
        static_cast<long double>(prices.arrival_price);

    result.implementation_shortfall_bps =
        static_cast<double>(
            static_cast<long double>(
                result.total_implementation_shortfall
            ) / arrival_notional * 10000.0L
        );

    if (!std::isfinite(result.residual_opportunity_cost) ||
        !std::isfinite(
            result.total_implementation_shortfall
        ) ||
        !std::isfinite(
            result.implementation_shortfall_bps
        ) ||
        (result.vwap_slippage_bps.has_value() &&
         !std::isfinite(*result.vwap_slippage_bps))) {
        throw std::overflow_error(
            "Non-finite benchmark metrics"
        );
    }

    return result;
}

} // namespace execution
