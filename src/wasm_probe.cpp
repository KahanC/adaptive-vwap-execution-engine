#include "execution/experiment_config.hpp"
#include "execution/frozen_shortlist.hpp"
#include "execution/monte_carlo.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace execution;

int main() {
    try {
        constexpr std::uint64_t seed = 42;

        const ExperimentConfig base{};

        auto config = configure_environment(
            base,
            ResearchEnvironment::DynamicStress,
            seed
        );

        config.parent.side = Side::Buy;
        config.validate();

        const auto path = generate_synthetic_market(
            config.market,
            config.make_events()
        );

        const auto scenario =
            make_synthetic_benchmark_scenario(
                config.parent,
                path
            );

        const auto benchmark = run_benchmark(
            scenario,
            config.benchmark
        );

        const auto vwap = std::find_if(
            benchmark.strategies.begin(),
            benchmark.strategies.end(),
            [](const auto& entry) {
                return entry.strategy ==
                    BenchmarkStrategy::VWAP;
            }
        );

        if (vwap == benchmark.strategies.end()) {
            throw std::runtime_error(
                "VWAP benchmark missing"
            );
        }

        const auto frozen =
            frozen_causal_configurations();

        const auto optimized = std::find_if(
            frozen.begin(),
            frozen.end(),
            [](const auto& entry) {
                return entry.first == 229;
            }
        );

        if (optimized == frozen.end()) {
            throw std::runtime_error(
                "Frozen configuration 229 missing"
            );
        }

        const auto adaptive = simulate_causal_execution(
            scenario.parent,
            scenario.historical_volume_profile,
            scenario.intervals,
            optimized->second,
            config.benchmark.execution_constraints
        );

        const auto metrics = calculate_benchmark_metrics(
            scenario.parent,
            adaptive.fills,
            benchmark.prices
        );

        const auto validate = [&](const auto& m) {
            if (
                m.filled_quantity < 0 ||
                m.remaining_quantity < 0 ||
                m.filled_quantity + m.remaining_quantity
                    != scenario.parent.quantity ||
                !std::isfinite(
                    m.implementation_shortfall_bps
                ) ||
                !std::isfinite(m.completion_rate) ||
                m.completion_rate < 0.0 ||
                m.completion_rate > 1.0
            ) {
                throw std::runtime_error(
                    "Execution invariant failed"
                );
            }
        };

        validate(vwap->metrics);
        validate(metrics);

        if (
            adaptive.decisions.size() !=
            scenario.intervals.size()
        ) {
            throw std::runtime_error(
                "Incomplete causal decision history"
            );
        }

        std::cout << std::fixed
                  << std::setprecision(10);

        std::cout
            << "environment=dynamic_stress\n"
            << "seed=" << seed << '\n'
            << "quantity="
            << scenario.parent.quantity << '\n'
            << "intervals="
            << scenario.intervals.size() << '\n'
            << "vwap_filled="
            << vwap->metrics.filled_quantity << '\n'
            << "vwap_completion="
            << vwap->metrics.completion_rate << '\n'
            << "vwap_is_bps="
            << vwap->metrics.implementation_shortfall_bps
            << '\n'
            << "adaptive_config=229\n"
            << "adaptive_filled="
            << metrics.filled_quantity << '\n'
            << "adaptive_completion="
            << metrics.completion_rate << '\n'
            << "adaptive_is_bps="
            << metrics.implementation_shortfall_bps
            << '\n'
            << "is_difference_bps="
            << metrics.implementation_shortfall_bps -
               vwap->metrics.implementation_shortfall_bps
            << '\n'
            << "PASS: ENGINE COMPATIBILITY PROBE\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "ERROR: "
                  << error.what() << '\n';

        return 1;
    }
}
