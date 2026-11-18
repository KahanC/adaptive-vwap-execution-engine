#pragma once

#include <stdexcept>
#include <string>

namespace execution {

enum class Side {
    Buy,
    Sell
};

struct ParentOrder {
    std::string symbol;
    Side side;
    int quantity;
    int start_minute;
    int end_minute;

    void validate() const {
        if (symbol.empty()) {
            throw std::invalid_argument("Symbol cannot be empty");
        }

        if (quantity <= 0) {
            throw std::invalid_argument("Order quantity must be positive");
        }

        if (start_minute < 0 || end_minute <= start_minute) {
            throw std::invalid_argument("Invalid execution window");
        }
    }
};

struct ChildOrder {
    std::string symbol;
    Side side;
    int quantity;
    int scheduled_minute;

    void validate_against(const ParentOrder& parent) const {
        parent.validate();

        if (symbol != parent.symbol || side != parent.side) {
            throw std::invalid_argument(
                "Child order must match parent symbol and side"
            );
        }

        if (quantity <= 0 || quantity > parent.quantity) {
            throw std::invalid_argument(
                "Invalid child order quantity"
            );
        }

        if (scheduled_minute < parent.start_minute ||
            scheduled_minute >= parent.end_minute) {
            throw std::invalid_argument(
                "Child order scheduled outside execution window"
            );
        }
    }
};

} // namespace execution
