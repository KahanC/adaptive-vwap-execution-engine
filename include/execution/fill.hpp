#pragma once

#include <cmath>
#include <stdexcept>

namespace execution {

struct ExecutionFill {
    int minute;
    int quantity;
    double price;
    double fee_per_share;

    void validate() const {
        if (minute < 0) {
            throw std::invalid_argument(
                "Fill minute cannot be negative"
            );
        }

        if (quantity <= 0) {
            throw std::invalid_argument(
                "Fill quantity must be positive"
            );
        }

        if (!std::isfinite(price) || price <= 0.0) {
            throw std::invalid_argument(
                "Invalid execution price"
            );
        }

        if (!std::isfinite(fee_per_share) ||
            fee_per_share < 0.0) {
            throw std::invalid_argument(
                "Invalid transaction fee"
            );
        }
    }

    double notional() const {
        return static_cast<double>(quantity) * price;
    }

    double total_fees() const {
        return static_cast<double>(quantity) * fee_per_share;
    }
};

} // namespace execution
