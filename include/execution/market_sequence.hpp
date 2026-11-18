#pragma once

#include "execution/market.hpp"

#include <stdexcept>
#include <vector>

namespace execution {

inline void validate_market_sequence(
    const std::vector<MarketSnapshot>& snapshots
) {
    for (std::size_t i = 0; i < snapshots.size(); ++i) {
        snapshots[i].validate();

        if (i > 0 &&
            snapshots[i].minute <= snapshots[i - 1].minute) {
            throw std::invalid_argument(
                "Market snapshots must have strictly increasing timestamps"
            );
        }
    }
}

} // namespace execution
