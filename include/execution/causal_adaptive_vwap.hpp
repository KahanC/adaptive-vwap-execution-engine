#pragma once

#include "execution/causal_market.hpp"
#include "execution/order.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace execution {

struct CausalAdaptiveVWAPConfig {
    double liquidity_sensitivity = 1.0;
    double volatility_sensitivity = 1.0;
    double reference_liquidity = 200.0;
    double min_adjustment = 0.25;
    double max_adjustment = 2.0;
    bool terminal_urgency = true;

    // Optional causal execution enhancements.
    double inventory_feedback_strength = 0.0;
    double progressive_urgency_strength = 0.0;
    double progressive_urgency_power = 2.0;

    void validate() const {
        if (!std::isfinite(inventory_feedback_strength) ||
            inventory_feedback_strength < 0.0 ||
            !std::isfinite(progressive_urgency_strength) ||
            progressive_urgency_strength < 0.0 ||
            !std::isfinite(progressive_urgency_power) ||
            progressive_urgency_power <= 0.0) {
            throw std::invalid_argument(
                "Invalid causal enhancement parameters"
            );
        }

        if (!std::isfinite(liquidity_sensitivity) ||
            liquidity_sensitivity < 0.0 ||
            !std::isfinite(volatility_sensitivity) ||
            volatility_sensitivity < 0.0) {
            throw std::invalid_argument(
                "Invalid adaptive sensitivities"
            );
        }

        if (!std::isfinite(reference_liquidity) ||
            reference_liquidity <= 0.0) {
            throw std::invalid_argument(
                "Reference liquidity must be finite and positive"
            );
        }

        if (!std::isfinite(min_adjustment) ||
            !std::isfinite(max_adjustment) ||
            min_adjustment < 0.0 ||
            max_adjustment <= 0.0 ||
            max_adjustment < min_adjustment) {
            throw std::invalid_argument(
                "Invalid adaptive adjustment bounds"
            );
        }
    }
};

class CausalAdaptiveVWAP {
public:
    CausalAdaptiveVWAP(
        const ParentOrder& parent,
        const std::vector<double>& volume_profile,
        const CausalAdaptiveVWAPConfig& config = {}
    )
        : parent_(parent),
          config_(config),
          volume_profile_(volume_profile),
          remaining_quantity_(parent.quantity) {

        parent_.validate();
        config_.validate();

        if (parent_.side != Side::Buy &&
            parent_.side != Side::Sell) {
            throw std::invalid_argument(
                "Invalid parent order side"
            );
        }

        const int duration =
            parent_.end_minute - parent_.start_minute;

        if (volume_profile_.empty() ||
            volume_profile_.size() >
                static_cast<std::size_t>(duration)) {
            throw std::invalid_argument(
                "Invalid causal VWAP profile length"
            );
        }

        double maximum_weight = 0.0;

        for (double weight : volume_profile_) {
            if (!std::isfinite(weight) || weight <= 0.0) {
                throw std::invalid_argument(
                    "Volume weights must be finite and positive"
                );
            }

            maximum_weight = std::max(
                maximum_weight, weight
            );
        }

        for (double& weight : volume_profile_) {
            weight /= maximum_weight;

            if (weight <= 0.0) {
                throw std::invalid_argument(
                    "Normalized volume weight underflow"
                );
            }
        }

        suffix_weights_.resize(
            volume_profile_.size() + 1, 0.0
        );

        for (std::size_t i = volume_profile_.size();
             i > 0; --i) {
            suffix_weights_[i - 1] =
                suffix_weights_[i] +
                volume_profile_[i - 1];
        }
    }

    int request_quantity(
        const DecisionMarketSnapshot& market
    ) {
        market.validate();

        if (awaiting_feedback_) {
            throw std::logic_error(
                "Previous decision requires execution feedback"
            );
        }

        if (next_interval_ >= volume_profile_.size()) {
            throw std::logic_error(
                "Execution horizon exhausted"
            );
        }

        if (market.minute != expected_minute()) {
            throw std::invalid_argument(
                "Unexpected decision timestamp"
            );
        }

        int requested = 0;

        if (remaining_quantity_ > 0 &&
            market.observable_liquidity > 0) {

            const bool final_interval =
                next_interval_ + 1 == volume_profile_.size();

            if (final_interval && config_.terminal_urgency) {
                requested = remaining_quantity_;
            } else {
                const double baseline =
                    static_cast<double>(remaining_quantity_) *
                    (volume_profile_[next_interval_] /
                     suffix_weights_[next_interval_]);

                const double log_adjustment =
                    config_.liquidity_sensitivity *
                    (std::log(
                        static_cast<double>(
                            market.observable_liquidity
                        )
                    ) - std::log(config_.reference_liquidity)) -
                    std::log1p(
                        config_.volatility_sensitivity *
                        market.trailing_volatility
                    );

                if (std::isnan(log_adjustment)) {
                    throw std::overflow_error(
                        "Undefined adaptive adjustment"
                    );
                }

                const double adjustment = std::clamp(
                    std::exp(log_adjustment),
                    config_.min_adjustment,
                    config_.max_adjustment
                );

                double target_quantity =
                    baseline * adjustment;

                // Progressive urgency uses only the known horizon.
                if (config_.progressive_urgency_strength > 0.0) {
                    const double progress =
                        volume_profile_.size() > 1
                        ? static_cast<double>(next_interval_) /
                          static_cast<double>(
                              volume_profile_.size() - 1
                          )
                        : 1.0;

                    const double urgency =
                        1.0 +
                        config_.progressive_urgency_strength *
                        std::pow(
                            progress,
                            config_.progressive_urgency_power
                        );

                    target_quantity *= urgency;
                }

                // Recover deficits relative to the historical
                // cumulative volume trajectory.
                if (config_.inventory_feedback_strength > 0.0) {
                    const double target_fraction = std::clamp(
                        1.0 - suffix_weights_[next_interval_] /
                              suffix_weights_.front(),
                        0.0,
                        1.0
                    );

                    const double target_filled =
                        static_cast<double>(parent_.quantity) *
                        target_fraction;

                    const double deficit = std::max(
                        0.0,
                        target_filled -
                        static_cast<double>(filled_quantity())
                    );

                    const double intervals_remaining =
                        static_cast<double>(
                            volume_profile_.size() - next_interval_
                        );

                    target_quantity +=
                        config_.inventory_feedback_strength *
                        (deficit / intervals_remaining);
                }

                if (std::isnan(target_quantity)) {
                    throw std::overflow_error(
                        "Undefined enhanced execution quantity"
                    );
                }

                const double bounded_quantity = std::min(
                    static_cast<double>(remaining_quantity_),
                    target_quantity
                );

                requested = static_cast<int>(
                    std::floor(bounded_quantity)
                );
            }
        }

        pending_quantity_ = requested;
        awaiting_feedback_ = true;

        return requested;
    }

    void apply_execution_feedback(int filled_quantity) {
        if (!awaiting_feedback_) {
            throw std::logic_error(
                "No pending execution decision"
            );
        }

        if (filled_quantity < 0 ||
            filled_quantity > pending_quantity_ ||
            filled_quantity > remaining_quantity_) {
            throw std::invalid_argument(
                "Invalid execution feedback quantity"
            );
        }

        remaining_quantity_ -= filled_quantity;
        pending_quantity_ = 0;
        awaiting_feedback_ = false;
        ++next_interval_;
    }

    int remaining_quantity() const {
        return remaining_quantity_;
    }

    int filled_quantity() const {
        return parent_.quantity - remaining_quantity_;
    }

    std::size_t next_interval() const {
        return next_interval_;
    }

    bool awaiting_feedback() const {
        return awaiting_feedback_;
    }

    bool horizon_exhausted() const {
        return next_interval_ == volume_profile_.size();
    }

    int expected_minute() const {
        if (horizon_exhausted()) {
            throw std::logic_error(
                "Execution horizon exhausted"
            );
        }

        const int duration =
            parent_.end_minute - parent_.start_minute;

        return parent_.start_minute +
            static_cast<int>(
                (static_cast<long long>(next_interval_) *
                 duration) /
                static_cast<long long>(volume_profile_.size())
            );
    }

private:
    ParentOrder parent_;
    CausalAdaptiveVWAPConfig config_;

    std::vector<double> volume_profile_;
    std::vector<double> suffix_weights_;

    int remaining_quantity_;
    int pending_quantity_ = 0;

    std::size_t next_interval_ = 0;
    bool awaiting_feedback_ = false;
};

} // namespace execution
