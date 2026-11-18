#pragma once

#include "execution/order.hpp"

#include <cstdint>
#include <stdexcept>
#include <vector>

namespace execution {

inline void validate_schedule(
    const ParentOrder& parent,
    const std::vector<ChildOrder>& children
) {
    parent.validate();

    std::int64_t total_quantity = 0;

    for (const auto& child : children) {
        child.validate_against(parent);

        total_quantity += child.quantity;

        if (total_quantity > parent.quantity) {
            throw std::invalid_argument(
                "Child orders exceed parent quantity"
            );
        }
    }
}

} // namespace execution
