#include "execution/vwap.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

template <typename Function>
void expect_invalid_argument(Function function) {
    bool caught = false;

    try {
        function();
    } catch (const std::invalid_argument&) {
        caught = true;
    }

    assert(caught);
}

int main() {
    using execution::ParentOrder;
    using execution::Side;
    using execution::generate_vwap_schedule;
    using execution::validate_schedule;

    // Scenario 1: Uniform volume profile.
    {
        ParentOrder parent{"AAPL", Side::Buy, 1000, 0, 60};

        auto schedule = generate_vwap_schedule(
            parent, {1.0, 1.0, 1.0, 1.0}
        );

        assert(schedule.size() == 4);

        for (const auto& child : schedule) {
            assert(child.quantity == 250);
        }

        validate_schedule(parent, schedule);
    }

    // Scenario 2: Increasing volume profile.
    {
        ParentOrder parent{"AAPL", Side::Buy, 1000, 0, 60};

        auto schedule = generate_vwap_schedule(
            parent, {1.0, 2.0, 3.0, 4.0}
        );

        assert(schedule.size() == 4);

        assert(schedule[0].quantity == 101);
        assert(schedule[1].quantity == 200);
        assert(schedule[2].quantity == 300);
        assert(schedule[3].quantity == 399);

        assert(schedule[0].scheduled_minute == 0);
        assert(schedule[1].scheduled_minute == 15);
        assert(schedule[2].scheduled_minute == 30);
        assert(schedule[3].scheduled_minute == 45);

        validate_schedule(parent, schedule);
    }

    // Scenario 3: Small parent order.
    {
        ParentOrder parent{"MSFT", Side::Sell, 5, 10, 30};

        auto schedule = generate_vwap_schedule(
            parent, {1.0, 2.0, 3.0, 4.0}
        );

        assert(schedule.size() == 4);

        int total = 0;

        for (const auto& child : schedule) {
            assert(child.quantity > 0);
            assert(child.symbol == "MSFT");
            assert(child.side == Side::Sell);

            total += child.quantity;
        }

        assert(total == 5);
        validate_schedule(parent, schedule);
    }

    // Scenario 4: Empty volume profile.
    {
        ParentOrder parent{"AAPL", Side::Buy, 100, 0, 60};

        expect_invalid_argument([&]() {
            generate_vwap_schedule(parent, {});
        });
    }

    // Scenario 5: Invalid volume weights.
    {
        ParentOrder parent{"AAPL", Side::Buy, 100, 0, 60};

        expect_invalid_argument([&]() {
            generate_vwap_schedule(parent, {1.0, 0.0, 2.0});
        });

        expect_invalid_argument([&]() {
            generate_vwap_schedule(parent, {1.0, -2.0, 3.0});
        });

        expect_invalid_argument([&]() {
            generate_vwap_schedule(
                parent,
                {1.0, std::numeric_limits<double>::quiet_NaN()}
            );
        });

        expect_invalid_argument([&]() {
            generate_vwap_schedule(
                parent,
                {1.0, std::numeric_limits<double>::infinity()}
            );
        });
    }

    // Scenario 6: Too many intervals.
    {
        ParentOrder parent{"AAPL", Side::Buy, 3, 0, 10};

        expect_invalid_argument([&]() {
            generate_vwap_schedule(
                parent, {1.0, 1.0, 1.0, 1.0}
            );
        });

        ParentOrder short_window{"AAPL", Side::Buy, 100, 0, 2};

        expect_invalid_argument([&]() {
            generate_vwap_schedule(
                short_window, {1.0, 1.0, 1.0}
            );
        });
    }

    // Scenario 7: Non-divisible quantities.
    {
        ParentOrder parent{"AAPL", Side::Buy, 101, 0, 60};

        auto schedule = generate_vwap_schedule(
            parent, {1.0, 1.0, 1.0}
        );

        assert(schedule.size() == 3);

        assert(schedule[0].quantity == 34);
        assert(schedule[1].quantity == 34);
        assert(schedule[2].quantity == 33);

        validate_schedule(parent, schedule);
    }

    std::cout << "PASS: 7 VWAP scheduling scenarios.\n";

    return 0;
}
