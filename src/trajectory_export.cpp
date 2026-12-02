#include "execution/experiment_export.hpp"
#include "execution/frozen_shortlist.hpp"
#include "execution/monte_carlo.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>

using namespace execution;
namespace fs = std::filesystem;

namespace {

constexpr std::uint64_t seed = 42;

constexpr std::array<int, 5> selected_ids{
    -1, -2, 65, 229, 120
};

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void write_trajectory(
    std::ostream& out,
    int config_id,
    const BenchmarkScenario& scenario,
    const std::vector<ExecutionFill>& fills,
    const std::vector<CausalExecutionRecord>& decisions,
    const ExecutionConstraints& constraints,
    const BenchmarkPrices& prices
) {
    std::map<int, std::int64_t> interval_fills;
    std::map<int, double> interval_notional;
    std::map<int, CausalExecutionRecord> decision_map;

    for (const auto& fill : fills) {
        interval_fills[fill.minute] += fill.quantity;
        interval_notional[fill.minute] += fill.notional();
    }

    for (const auto& decision : decisions) {
        require(
            decision_map.emplace(
                decision.minute, decision
            ).second,
            "Duplicate causal decision"
        );
    }

    require(
        config_id == -1 ||
        decisions.size() == scenario.intervals.size(),
        "Incomplete causal decision history"
    );

    std::int64_t cumulative = 0;
    std::int64_t cumulative_capacity = 0;

    for (const auto& interval : scenario.intervals) {
        const auto& market = interval.realized;
        const int minute = market.minute;

        const int capacity = std::min(
            market.available_liquidity,
            static_cast<int>(std::floor(
                constraints.max_participation_rate *
                static_cast<double>(market.traded_volume)
            ))
        );

        const auto filled = interval_fills[minute];
        const auto remaining_before =
            scenario.parent.quantity - cumulative;

        require(
            filled >= 0 &&
            filled <= capacity &&
            filled <= remaining_before,
            "Interval execution invariant violated"
        );

        cumulative += filled;
        cumulative_capacity += capacity;

        const auto remaining =
            scenario.parent.quantity - cumulative;

        const auto feasible_cumulative = std::min(
            static_cast<std::int64_t>(
                scenario.parent.quantity
            ),
            cumulative_capacity
        );

        out << config_id << ','
            << minute << ','
            << remaining_before << ',';

        const auto it = decision_map.find(minute);

        if (it != decision_map.end()) {
            const auto& d = it->second;

            require(
                d.remaining_before == remaining_before &&
                d.filled_quantity == filled &&
                d.remaining_after == remaining &&
                d.available_capacity == capacity &&
                d.requested_quantity >= filled &&
                d.requested_quantity <= remaining_before,
                "Causal decision reconciliation failed"
            );

            out << d.requested_quantity;
        }

        out << ','
            << capacity << ','
            << filled << ','
            << cumulative << ','
            << remaining << ','
            << static_cast<double>(cumulative) /
               scenario.parent.quantity << ','
            << feasible_cumulative << ','
            << feasible_cumulative - cumulative << ',';

        if (filled > 0) {
            out << interval_notional[minute] /
                   static_cast<double>(filled);
        }

        out << '\n';
    }

    const auto metrics = calculate_benchmark_metrics(
        scenario.parent, fills, prices
    );

    require(
        cumulative == metrics.filled_quantity &&
        scenario.parent.quantity - cumulative ==
            metrics.remaining_quantity,
        "Terminal inventory reconciliation failed"
    );

    std::cout
        << "PASS: ID " << config_id
        << " | Filled: " << cumulative
        << " | Completion: "
        << 100.0 * metrics.completion_rate
        << "% | IS: "
        << metrics.implementation_shortfall_bps
        << " bps\n";
}

void export_scenario(
    ResearchEnvironment environment,
    const fs::path& root
) {
    const ExperimentConfig base{};

    auto config = configure_environment(
        base, environment, seed
    );

    config.parent.side = Side::Buy;
    config.validate();

    const auto path = generate_synthetic_market(
        config.market,
        config.make_events()
    );

    const auto scenario =
        make_synthetic_benchmark_scenario(
            config.parent, path
        );

    const auto baseline = run_benchmark(
        scenario, config.benchmark
    );

    const auto& constraints =
        config.benchmark.execution_constraints;

    const auto directory =
        root / environment_name(environment);

    fs::create_directories(directory);

    {
        auto out = open_experiment_csv(
            directory / "market_path.csv"
        );

        export_market_path(out, path, scenario.parent);
        out.close();
    }

    {
        auto out = open_experiment_csv(
            directory / "metadata.csv"
        );

        export_experiment_metadata(out, config);

        out << "shortlist_sha256,"
            << frozen_shortlist_sha256 << '\n';

        out << "purpose,illustrative_trajectory\n";
        out.close();
    }

    auto out = open_experiment_csv(
        directory / "trajectories.csv"
    );

    out << "config_id,minute,remaining_before,"
        << "requested_quantity,available_capacity,"
        << "filled_quantity,cumulative_filled,"
        << "remaining_quantity,completion_rate,"
        << "feasible_cumulative_fill,"
        << "excess_unfilled_to_date,"
        << "average_fill_price\n";

    const auto frozen = frozen_causal_configurations();

    for (const int id : selected_ids) {
        if (id == -1) {
            const auto it = std::find_if(
                baseline.strategies.begin(),
                baseline.strategies.end(),
                [](const auto& entry) {
                    return entry.strategy ==
                        BenchmarkStrategy::VWAP;
                }
            );

            require(
                it != baseline.strategies.end(),
                "VWAP benchmark missing"
            );

            write_trajectory(
                out, id, scenario, it->fills, {},
                constraints, baseline.prices
            );

            continue;
        }

        const auto it = std::find_if(
            frozen.begin(),
            frozen.end(),
            [id](const auto& entry) {
                return entry.first == id;
            }
        );

        require(
            it != frozen.end(),
            "Frozen configuration missing"
        );

        const auto result = simulate_causal_execution(
            scenario.parent,
            scenario.historical_volume_profile,
            scenario.intervals,
            it->second,
            constraints
        );

        write_trajectory(
            out, id, scenario,
            result.fills, result.decisions,
            constraints, baseline.prices
        );
    }

    out.close();
}

} // namespace

int main() {
    const fs::path root =
        "results/stage9_trajectories";

    try {
        require(
            !fs::exists(root),
            "Trajectory output already exists"
        );

        fs::create_directories(root);

        for (const auto environment : {
            ResearchEnvironment::Normal,
            ResearchEnvironment::DynamicStress
        }) {
            std::cout << "\n===== "
                      << environment_name(environment)
                      << " =====\n";

            export_scenario(environment, root);
        }

        std::cout
            << "\nTRAJECTORY EXPORT COMPLETE\n"
            << "Seed: " << seed << '\n'
            << "Scenarios: 2\n"
            << "Strategies per scenario: 5\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "ERROR: "
                  << error.what() << '\n';
        return 1;
    }
}
