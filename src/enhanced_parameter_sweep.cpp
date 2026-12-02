#include "execution/monte_carlo.hpp"
#include "execution/frozen_shortlist.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace execution;

namespace {

constexpr std::size_t seed_count = 1000;
constexpr std::uint64_t first_seed = 100000;
constexpr std::size_t worker_count = 4;

struct Candidate {
    int id;
    CausalAdaptiveVWAPConfig config;
};

struct Observation {
    double cost = 0.0;
    double residual = 0.0;
    double excess = 0.0;
};

std::vector<Candidate> make_candidates(bool refinement) {
    std::vector<Candidate> candidates;

    if (refinement) {
        for (double alpha : {0.25, 0.5, 1.0}) {
            for (double feedback : {4.0, 8.0, 16.0}) {
                for (double urgency : {4.0, 8.0, 16.0}) {
                    for (double power : {0.5, 1.0}) {
                        CausalAdaptiveVWAPConfig config;
                        config.liquidity_sensitivity = alpha;
                        config.volatility_sensitivity = 0.0;
                        config.reference_liquidity = 200.0;
                        config.inventory_feedback_strength = feedback;
                        config.progressive_urgency_strength = urgency;
                        config.progressive_urgency_power = power;
                        config.validate();

                        candidates.push_back({
                            195 + static_cast<int>(candidates.size()),
                            config
                        });
                    }
                }
            }
        }

        if (candidates.size() != 54) {
            throw std::logic_error(
                "Unexpected refinement candidate count"
            );
        }

        return candidates;
    }

    for (double alpha : {0.25, 0.5, 1.0}) {
        for (double feedback : {0.0, 0.5, 1.0, 2.0, 4.0}) {
            for (double urgency : {0.0, 0.5, 1.0, 2.0, 4.0}) {
                for (double power : {1.0, 2.0, 3.0}) {
                    if (urgency == 0.0 && power != 2.0) {
                        continue;
                    }

                    CausalAdaptiveVWAPConfig config;
                    config.liquidity_sensitivity = alpha;
                    config.volatility_sensitivity = 0.0;
                    config.reference_liquidity = 200.0;
                    config.inventory_feedback_strength = feedback;
                    config.progressive_urgency_strength = urgency;
                    config.progressive_urgency_power = power;
                    config.validate();

                    candidates.push_back({
                        static_cast<int>(candidates.size()),
                        config
                    });
                }
            }
        }
    }

    if (candidates.size() != 195) {
        throw std::logic_error("Unexpected candidate count");
    }

    return candidates;
}

std::int64_t minimum_residual(
    const BenchmarkScenario& scenario,
    const ExecutionConstraints& constraints
) {
    std::int64_t capacity = 0;

    for (const auto& interval : scenario.intervals) {
        const auto& market = interval.realized;

        capacity += std::min(
            market.available_liquidity,
            static_cast<int>(std::floor(
                constraints.max_participation_rate *
                static_cast<double>(market.traded_volume)
            ))
        );
    }

    return std::max<std::int64_t>(
        0,
        static_cast<std::int64_t>(
            scenario.parent.quantity
        ) - capacity
    );
}

Observation observe(
    const BenchmarkMetrics& metrics,
    std::int64_t minimum
) {
    if (metrics.parent_quantity <= 0 ||
        metrics.remaining_quantity < minimum ||
        metrics.remaining_quantity > metrics.parent_quantity ||
        metrics.filled_quantity + metrics.remaining_quantity
            != metrics.parent_quantity ||
        !std::isfinite(metrics.implementation_shortfall_bps)) {
        throw std::runtime_error(
            "Invalid optimization observation"
        );
    }

    const double quantity =
        static_cast<double>(metrics.parent_quantity);

    return {
        metrics.implementation_shortfall_bps,
        static_cast<double>(
            metrics.remaining_quantity
        ) / quantity,
        static_cast<double>(
            metrics.remaining_quantity - minimum
        ) / quantity
    };
}

void configure_stream(std::ofstream& stream) {
    stream.exceptions(
        std::ios::badbit | std::ios::failbit
    );

    stream.imbue(std::locale::classic());

    stream << std::setprecision(
        std::numeric_limits<double>::max_digits10
    );
}

void write_candidate(
    std::ofstream& stream,
    int id,
    const char* strategy,
    const CausalAdaptiveVWAPConfig& config
) {
    stream
        << id << ',' << strategy << ','
        << config.liquidity_sensitivity << ','
        << config.volatility_sensitivity << ','
        << config.reference_liquidity << ','
        << config.inventory_feedback_strength << ','
        << config.progressive_urgency_strength << ','
        << config.progressive_urgency_power << ','
        << config.min_adjustment << ','
        << config.max_adjustment << ','
        << config.terminal_urgency << '\n';
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        const auto start =
            std::chrono::steady_clock::now();

        const std::string mode =
            argc == 2 ? argv[1] : "";

        if (argc > 2 ||
            (argc == 2 &&
             mode != "--refinement" &&
             mode != "--validation" &&
             mode != "--held-out")) {
            throw std::invalid_argument(
                "Usage: enhanced_parameter_sweep "
                "[--refinement|--validation|--held-out]"
            );
        }

        const bool refinement = mode == "--refinement";
        const bool validation = mode == "--validation";
        const bool held_out = mode == "--held-out";
        const bool frozen = validation || held_out;

        const std::size_t run_seed_count =
            validation ? 5000 :
            held_out ? 10000 : seed_count;

        const std::uint64_t run_first_seed =
            validation ? 200000 :
            held_out ? 300000 : first_seed;

        ExperimentConfig base;
        std::vector<Candidate> candidates;

        if (frozen) {
            for (const auto& entry :
                 frozen_causal_configurations()) {
                if (entry.first == -2) {
                    base.benchmark.causal_config = entry.second;
                } else {
                    candidates.push_back({
                        entry.first, entry.second
                    });
                }
            }

            if (candidates.size() != 9) {
                throw std::logic_error(
                    "Unexpected frozen candidate count"
                );
            }
        } else {
            candidates = make_candidates(refinement);
        }

        base.validate();

        const std::size_t strategy_count =
            candidates.size() + 2;

        const std::filesystem::path output =
            validation
            ? "results/stage8_validation"
            : held_out
            ? "results/stage8_held_out"
            : refinement
            ? "results/stage8_boundary_refinement"
            : "results/stage8_enhanced_development";

        if (std::filesystem::exists(output)) {
            throw std::runtime_error(
                "Output directory already exists"
            );
        }

        std::filesystem::create_directories(output);

        try {
            std::ofstream manifest(
                output / "candidate_manifest.csv"
            );

            configure_stream(manifest);

            manifest
                << "config_id,strategy,alpha,beta,"
                << "reference_liquidity,feedback,urgency,"
                << "power,min_adjustment,max_adjustment,"
                << "terminal_urgency\n";

            manifest << "-1,VWAP,,,,,,,,,\n";

            write_candidate(
                manifest, -2, "Original Causal",
                base.benchmark.causal_config
            );

            for (const auto& candidate : candidates) {
                write_candidate(
                    manifest,
                    candidate.id,
                    "Enhanced Causal",
                    candidate.config
                );
            }

            manifest.close();

            std::ofstream metadata(
                output / "experiment_metadata.csv"
            );

            configure_stream(metadata);

            metadata
                << "parameter,value\n"
                << "schema_version,1\n"
                << "first_seed," << run_first_seed << '\n'
                << "seeds_per_environment," << run_seed_count << '\n'
                << "environment_count,5\n"
                << "side_count,2\n"
                << "candidate_count," << candidates.size() << '\n'
                << "strategy_count," << strategy_count << '\n'
                << "workers," << worker_count << '\n'
                << "parent_quantity," << base.parent.quantity << '\n'
                << "start_minute," << base.parent.start_minute << '\n'
                << "end_minute," << base.parent.end_minute << '\n'
                << "max_participation_rate,"
                << base.benchmark.execution_constraints
                    .max_participation_rate << '\n'
                << "fee_per_share,"
                << base.benchmark.execution_constraints
                    .fee_per_share << '\n'
                << "market_impact_coefficient,"
                << base.benchmark.execution_constraints
                    .market_impact.coefficient << '\n'
                << "static_carry_forward,"
                << base.benchmark.static_carry_forward << '\n'
                << "selection_penalty_bps,100\n"
                << "selection_tail_weight,0.05\n";

            if (frozen) {
                metadata
                    << "experiment_mode,"
                    << mode << '\n'
                    << "shortlist_sha256,"
                    << frozen_shortlist_sha256 << '\n';
            }

            metadata.close();

            std::ofstream observations(
                output / "observations.csv"
            );

            configure_stream(observations);

            observations
                << "seed,environment,side,config_id,"
                << "cost_bps,residual_fraction,"
                << "excess_fraction\n";

            std::size_t rows = 0;

            for (const auto environment :
                 research_environments) {

                // One environment at a time limits memory use.
                std::vector<Observation> records(
                    run_seed_count * 2 * strategy_count
                );

                std::atomic<std::size_t> next_seed{0};
                std::atomic<bool> cancelled{false};

                std::exception_ptr failure;
                std::mutex failure_mutex;

                auto worker = [&]() {
                    try {
                        while (!cancelled.load()) {
                            const auto index =
                                next_seed.fetch_add(1);

                            if (index >= run_seed_count) {
                                break;
                            }

                            auto config = configure_environment(
                                base,
                                environment,
                                run_first_seed +
                                    static_cast<std::uint64_t>(index)
                            );

                            const auto path =
                                generate_synthetic_market(
                                    config.market,
                                    config.make_events()
                                );

                            for (std::size_t s = 0; s < 2; ++s) {
                                config.parent.side =
                                    s == 0 ? Side::Buy : Side::Sell;

                                const auto scenario =
                                    make_synthetic_benchmark_scenario(
                                        config.parent, path
                                    );

                                const auto baseline =
                                    run_benchmark(
                                        scenario, config.benchmark
                                    );

                                const auto minimum =
                                    minimum_residual(
                                        scenario,
                                        config.benchmark
                                            .execution_constraints
                                    );

                                const std::size_t offset =
                                    (index * 2 + s) *
                                    strategy_count;

                                bool found_vwap = false;
                                bool found_causal = false;

                                for (const auto& entry :
                                     baseline.strategies) {

                                    if (entry.strategy ==
                                        BenchmarkStrategy::VWAP) {
                                        records[offset] =
                                            observe(
                                                entry.metrics,
                                                minimum
                                            );

                                        found_vwap = true;
                                    }

                                    if (entry.strategy ==
                                        BenchmarkStrategy::
                                            CausalAdaptiveVWAP) {
                                        records[offset + 1] =
                                            observe(
                                                entry.metrics,
                                                minimum
                                            );

                                        found_causal = true;
                                    }
                                }

                                if (!found_vwap || !found_causal) {
                                    throw std::runtime_error(
                                        "Missing control strategy"
                                    );
                                }

                                for (std::size_t c = 0;
                                     c < candidates.size(); ++c) {

                                    const auto execution =
                                        simulate_causal_execution(
                                            scenario.parent,
                                            scenario.historical_volume_profile,
                                            scenario.intervals,
                                            candidates[c].config,
                                            config.benchmark
                                                .execution_constraints
                                        );

                                    const auto metrics =
                                        calculate_benchmark_metrics(
                                            scenario.parent,
                                            execution.fills,
                                            baseline.prices
                                        );

                                    records[offset + c + 2] =
                                        observe(metrics, minimum);
                                }
                            }
                        }
                    } catch (...) {
                        cancelled.store(true);

                        std::lock_guard<std::mutex> lock(
                            failure_mutex
                        );

                        if (!failure) {
                            failure = std::current_exception();
                        }
                    }
                };

                std::vector<std::thread> workers;

                try {
                    for (std::size_t w = 0;
                         w < worker_count; ++w) {
                        workers.emplace_back(worker);
                    }
                } catch (...) {
                    cancelled.store(true);

                    for (auto& thread : workers) {
                        thread.join();
                    }

                    throw;
                }

                for (auto& thread : workers) {
                    thread.join();
                }

                if (failure) {
                    std::rethrow_exception(failure);
                }

                // Deterministic export order, independent of
                // worker scheduling.
                for (std::size_t i = 0; i < run_seed_count; ++i) {
                    for (std::size_t s = 0; s < 2; ++s) {
                        for (std::size_t c = 0;
                             c < strategy_count; ++c) {

                            const auto& record =
                                records[
                                    (i * 2 + s) *
                                    strategy_count + c
                                ];

                            const int id =
                                c == 0 ? -1 :
                                c == 1 ? -2 :
                                candidates[c - 2].id;

                            observations
                                << run_first_seed +
                                    static_cast<std::uint64_t>(i)
                                << ','
                                << environment_name(environment)
                                << ','
                                << (s == 0 ? "buy" : "sell")
                                << ',' << id
                                << ',' << record.cost
                                << ',' << record.residual
                                << ',' << record.excess
                                << '\n';

                            ++rows;
                        }
                    }
                }

                std::cout
                    << "PASS: "
                    << environment_name(environment)
                    << " — "
                    << run_seed_count * 2 * strategy_count
                    << " observations\n"
                    << std::flush;
            }

            observations.close();

            const auto expected =
                run_seed_count * 5 * 2 * strategy_count;

            if (rows != expected) {
                throw std::runtime_error(
                    "Unexpected observation count"
                );
            }

            const double elapsed =
                std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - start
                ).count();

            std::cout
                << "\nENHANCED OPTIMIZATION COMPLETE\n"
                << "Candidate configurations: "
                << candidates.size() << '\n'
                << "Control strategies: 2\n"
                << "Seeds: " << run_seed_count << '\n'
                << "Market paths: " << run_seed_count * 5 << '\n'
                << "Workers: " << worker_count << '\n'
                << "Exported observations: " << rows << '\n'
                << "Total seconds: " << elapsed << '\n'
                << "Observations/sec: "
                << static_cast<double>(rows) / elapsed
                << '\n';

        } catch (...) {
            std::filesystem::remove_all(output);
            throw;
        }

    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
