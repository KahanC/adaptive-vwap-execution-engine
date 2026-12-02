#include "execution/monte_carlo.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace execution;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Function>
void require_invalid(Function&& function) {
    bool rejected = false;

    try {
        function();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    require(rejected, "Invalid configuration accepted");
}

bool same_record(
    const MonteCarloRecord& a,
    const MonteCarloRecord& b
) {
    const auto& x = a.metrics;
    const auto& y = b.metrics;

    return
        a.seed == b.seed &&
        a.environment == b.environment &&
        a.side == b.side &&
        a.strategy == b.strategy &&
        a.uses_future_information ==
            b.uses_future_information &&
        a.market_return_bps == b.market_return_bps &&
        a.market_volume == b.market_volume &&
        a.executable_capacity == b.executable_capacity &&
        a.prices.arrival_price == b.prices.arrival_price &&
        a.prices.terminal_price == b.prices.terminal_price &&
        a.prices.market_vwap == b.prices.market_vwap &&
        x.parent_quantity == y.parent_quantity &&
        x.filled_quantity == y.filled_quantity &&
        x.remaining_quantity == y.remaining_quantity &&
        x.completion_rate == y.completion_rate &&
        x.average_execution_price == y.average_execution_price &&
        x.arrival_slippage_bps == y.arrival_slippage_bps &&
        x.vwap_slippage_bps == y.vwap_slippage_bps &&
        x.total_notional == y.total_notional &&
        x.total_fees == y.total_fees &&
        x.executed_shortfall == y.executed_shortfall &&
        x.residual_opportunity_cost ==
            y.residual_opportunity_cost &&
        x.total_implementation_shortfall ==
            y.total_implementation_shortfall &&
        x.implementation_shortfall_bps ==
            y.implementation_shortfall_bps;
}

int main() {
    MonteCarloConfig config;

    config.seeds = 20;
    config.first_seed = 100000;
    config.workers = 1;

    const auto reference = run_monte_carlo(config);

    require(reference.market_paths == 100,
            "Incorrect path count");

    require(reference.records.size() == 800,
            "Incorrect record count");

    std::cout << "PASS: Monte Carlo dataset dimensions\n";

    constexpr std::array<BenchmarkStrategy, 4> strategies{
        BenchmarkStrategy::TWAP,
        BenchmarkStrategy::VWAP,
        BenchmarkStrategy::OfflineAdaptiveVWAP,
        BenchmarkStrategy::CausalAdaptiveVWAP
    };

    for (std::size_t e = 0;
         e < research_environments.size(); ++e) {

        for (std::size_t s = 0; s < config.seeds; ++s) {

            const std::size_t offset =
                (e * config.seeds + s) * 8;

            const auto& first = reference.records.at(offset);

            for (std::size_t k = 0; k < 8; ++k) {
                const auto& row =
                    reference.records.at(offset + k);

                require(
                    row.seed ==
                        config.first_seed +
                        static_cast<std::uint64_t>(s),
                    "Incorrect seed ordering"
                );

                require(
                    row.environment == research_environments[e],
                    "Incorrect environment ordering"
                );

                require(
                    row.side == (k < 4 ? Side::Buy : Side::Sell),
                    "Incorrect side ordering"
                );

                require(
                    row.strategy == strategies[k % 4],
                    "Incorrect strategy ordering"
                );

                require(
                    row.prices.arrival_price ==
                        first.prices.arrival_price &&
                    row.prices.terminal_price ==
                        first.prices.terminal_price &&
                    row.prices.market_vwap ==
                        first.prices.market_vwap &&
                    row.market_volume == first.market_volume &&
                    row.executable_capacity ==
                        first.executable_capacity,
                    "Shared market path mismatch"
                );

                require(
                    row.uses_future_information ==
                        (row.strategy ==
                         BenchmarkStrategy::OfflineAdaptiveVWAP),
                    "Incorrect hindsight classification"
                );

                const auto& m = row.metrics;

                require(
                    m.filled_quantity >= 0 &&
                    m.remaining_quantity >= 0 &&
                    m.filled_quantity + m.remaining_quantity ==
                        m.parent_quantity,
                    "Inventory conservation failure"
                );

                require(
                    m.filled_quantity <= row.executable_capacity,
                    "Capacity violation"
                );

                require(
                    std::isfinite(m.implementation_shortfall_bps),
                    "Nonfinite implementation shortfall"
                );

                require(
                    m.completion_rate >= 0.0 &&
                    m.completion_rate <= 1.0,
                    "Invalid completion rate"
                );
            }
        }
    }

    std::cout << "PASS: Deterministic experiment ordering\n";
    std::cout << "PASS: Shared market paths across strategies and sides\n";
    std::cout << "PASS: Hindsight classification\n";
    std::cout << "PASS: Financial and inventory invariants\n";

    for (const std::size_t workers : {2U, 4U, 8U}) {
        config.workers = workers;

        const auto result = run_monte_carlo(config);

        require(
            result.records.size() == reference.records.size(),
            "Parallel dataset size mismatch"
        );

        for (std::size_t i = 0;
             i < result.records.size(); ++i) {

            require(
                same_record(result.records[i],
                            reference.records[i]),
                "Parallel determinism failure"
            );
        }
    }

    std::cout << "PASS: Exact parallel determinism\n";

    config.workers = 4;

    const auto repeated = run_monte_carlo(config);

    for (std::size_t i = 0;
         i < repeated.records.size(); ++i) {

        require(
            same_record(repeated.records[i],
                        reference.records[i]),
            "Repeated execution mismatch"
        );
    }

    std::cout << "PASS: Repeated experiment reproducibility\n";

    auto changed = config;
    changed.first_seed += 100000;

    const auto different = run_monte_carlo(changed);

    bool diverse = false;

    for (std::size_t i = 0;
         i < different.records.size(); ++i) {

        if (different.records[i].market_return_bps !=
            reference.records[i].market_return_bps) {

            diverse = true;
            break;
        }
    }

    require(diverse, "Different seed range produced no diversity");

    std::cout << "PASS: Seed range diversity\n";

    auto single = config;

    single.seeds = 1;
    single.workers = 64;

    const auto small = run_monte_carlo(single);

    require(small.market_paths == 5,
            "Invalid small experiment path count");

    require(small.records.size() == 40,
            "Invalid small experiment record count");

    require(small.workers_used == 5,
            "Worker count not bounded by task count");

    std::cout << "PASS: Small workload worker bounds\n";

    auto invalid = config;

    invalid.seeds = 0;
    require_invalid([&]() { run_monte_carlo(invalid); });

    invalid = config;
    invalid.seeds = 1000001;
    require_invalid([&]() { run_monte_carlo(invalid); });

    invalid = config;
    invalid.workers = 0;
    require_invalid([&]() { run_monte_carlo(invalid); });

    invalid = config;
    invalid.workers = 65;
    require_invalid([&]() { run_monte_carlo(invalid); });

    invalid = config;
    invalid.first_seed =
        std::numeric_limits<std::uint64_t>::max();

    require_invalid([&]() { run_monte_carlo(invalid); });

    std::cout << "PASS: Invalid configuration rejection\n";

    std::cout << "\nAll 10 Monte Carlo regression groups passed.\n";
}
