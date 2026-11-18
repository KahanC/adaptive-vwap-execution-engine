#include "execution/twap.hpp"

#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Function>
void expect_invalid_argument(Function function) {
    bool caught = false;

    try {
        function();
    } catch (const std::invalid_argument&) {
        caught = true;
    }

    require(caught, "Expected std::invalid_argument");
}

void test_even_schedule() {
    execution::ParentOrder parent{
        "AAPL", execution::Side::Buy, 100000, 0, 60
    };

    const auto schedule =
        execution::generate_twap_schedule(parent, 6);

    require(schedule.size() == 6, "Expected 6 child orders");

    const std::vector<int> expected_minutes{
        0, 10, 20, 30, 40, 50
    };

    int total_quantity = 0;

    for (std::size_t i = 0; i < schedule.size(); ++i) {
        const auto& child = schedule[i];

        require(child.symbol == "AAPL", "Incorrect symbol");
        require(child.side == execution::Side::Buy, "Incorrect side");
        require(child.scheduled_minute == expected_minutes[i],
                "Incorrect execution minute");
        require(child.quantity > 0, "Nonpositive child quantity");

        total_quantity += child.quantity;
    }

    require(total_quantity == parent.quantity,
            "Child quantities do not sum to parent quantity");
}

void test_remainder_distribution() {
    execution::ParentOrder parent{
        "MSFT", execution::Side::Sell, 100, 5, 65
    };

    const auto schedule =
        execution::generate_twap_schedule(parent, 6);

    const std::vector<int> expected_quantities{
        17, 17, 17, 17, 16, 16
    };

    require(schedule.size() == expected_quantities.size(),
            "Incorrect schedule size");

    for (std::size_t i = 0; i < schedule.size(); ++i) {
        require(schedule[i].quantity == expected_quantities[i],
                "Incorrect remainder allocation");
        require(schedule[i].side == execution::Side::Sell,
                "Sell side not preserved");
        require(schedule[i].scheduled_minute >= parent.start_minute &&
                schedule[i].scheduled_minute < parent.end_minute,
                "Order outside execution window");
    }
}

void test_small_parent_order() {
    execution::ParentOrder parent{
        "NVDA", execution::Side::Buy, 3, 0, 30
    };

    const auto schedule =
        execution::generate_twap_schedule(parent, 6);

    require(schedule.size() == 3,
            "Should not create zero-quantity orders");

    int total_quantity = 0;

    for (const auto& child : schedule) {
        require(child.quantity == 1, "Expected unit-sized child orders");
        total_quantity += child.quantity;
    }

    require(total_quantity == 3, "Incorrect total quantity");
}

void test_invalid_intervals() {
    execution::ParentOrder parent{
        "AAPL", execution::Side::Buy, 100, 0, 60
    };

    expect_invalid_argument([&] {
        execution::generate_twap_schedule(parent, 0);
    });

    expect_invalid_argument([&] {
        execution::generate_twap_schedule(parent, -1);
    });

    expect_invalid_argument([&] {
        execution::generate_twap_schedule(parent, 61);
    });
}

void test_invalid_parent() {
    execution::ParentOrder parent{
        "AAPL", execution::Side::Buy, 0, 0, 60
    };

    expect_invalid_argument([&] {
        execution::generate_twap_schedule(parent, 6);
    });
}

} // namespace

int main() {
    try {
        test_even_schedule();
        test_remainder_distribution();
        test_small_parent_order();
        test_invalid_intervals();
        test_invalid_parent();

        std::cout << "PASS: 5 TWAP scheduling scenarios.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
