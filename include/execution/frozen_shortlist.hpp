// Generated from the frozen research shortlist.
// Do not edit parameters manually.
#pragma once

#include "execution/causal_adaptive_vwap.hpp"
#include <utility>
#include <vector>

namespace execution {

inline constexpr char frozen_shortlist_sha256[] = "c8e5fab777c67ce73c0578027db5015bae93f43bf04f1d2d15b1a5ef0c274644";

inline std::vector<std::pair<int, CausalAdaptiveVWAPConfig>>
frozen_causal_configurations() {
    std::vector<std::pair<int, CausalAdaptiveVWAPConfig>> result;
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 1.0;
        config.volatility_sensitivity = 1.0;
        config.reference_liquidity = 400.0;
        config.inventory_feedback_strength = 0.0;
        config.progressive_urgency_strength = 0.0;
        config.progressive_urgency_power = 2.0;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(-2, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 0.5;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 0.0;
        config.progressive_urgency_strength = 0.0;
        config.progressive_urgency_power = 2.0;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(65, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 1.0;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 4.0;
        config.progressive_urgency_strength = 4.0;
        config.progressive_urgency_power = 1.0;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(192, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 0.5;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 16.0;
        config.progressive_urgency_strength = 16.0;
        config.progressive_urgency_power = 0.5;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(229, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 0.5;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 4.0;
        config.progressive_urgency_strength = 16.0;
        config.progressive_urgency_power = 0.5;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(217, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 1.0;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 16.0;
        config.progressive_urgency_strength = 16.0;
        config.progressive_urgency_power = 0.5;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(247, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 0.5;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 4.0;
        config.progressive_urgency_strength = 0.5;
        config.progressive_urgency_power = 3.0;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(120, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 0.5;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 4.0;
        config.progressive_urgency_strength = 0.0;
        config.progressive_urgency_power = 2.0;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(117, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 0.25;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 4.0;
        config.progressive_urgency_strength = 0.5;
        config.progressive_urgency_power = 3.0;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(55, config);
    }
    {
        CausalAdaptiveVWAPConfig config;
        config.liquidity_sensitivity = 0.25;
        config.volatility_sensitivity = 0.0;
        config.reference_liquidity = 200.0;
        config.inventory_feedback_strength = 4.0;
        config.progressive_urgency_strength = 0.0;
        config.progressive_urgency_power = 2.0;
        config.min_adjustment = 0.25;
        config.max_adjustment = 2.0;
        config.terminal_urgency = true;
        config.validate();
        result.emplace_back(52, config);
    }
    return result;
}

} // namespace execution
