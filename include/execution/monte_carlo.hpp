#pragma once

#include "execution/experiment_config.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace execution {

enum class ResearchEnvironment {
    Normal,
    Volatile,
    Illiquid,
    Stressed,
    DynamicStress
};

inline constexpr std::array<ResearchEnvironment, 5>
    research_environments{
        ResearchEnvironment::Normal,
        ResearchEnvironment::Volatile,
        ResearchEnvironment::Illiquid,
        ResearchEnvironment::Stressed,
        ResearchEnvironment::DynamicStress
    };

inline const char* environment_name(
    ResearchEnvironment environment
) {
    switch (environment) {
        case ResearchEnvironment::Normal:
            return "normal";

        case ResearchEnvironment::Volatile:
            return "volatile";

        case ResearchEnvironment::Illiquid:
            return "illiquid";

        case ResearchEnvironment::Stressed:
            return "stressed";

        case ResearchEnvironment::DynamicStress:
            return "dynamic_stress";
    }

    throw std::invalid_argument(
        "Unknown research environment"
    );
}

struct MonteCarloConfig {
    ExperimentConfig experiment{};

    std::size_t seeds = 1000;
    std::uint64_t first_seed = 100000;
    std::size_t workers = 4;

    void validate() const {
        experiment.validate();

        if (seeds == 0 || seeds > 1000000) {
            throw std::invalid_argument(
                "Seed count must be in [1, 1000000]"
            );
        }

        if (workers == 0 || workers > 64) {
            throw std::invalid_argument(
                "Worker count must be in [1, 64]"
            );
        }

        if (first_seed >
            std::numeric_limits<std::uint64_t>::max()
            - static_cast<std::uint64_t>(seeds - 1)) {
            throw std::invalid_argument(
                "Seed range overflow"
            );
        }
    }
};

struct MonteCarloRecord {
    std::uint64_t seed;
    ResearchEnvironment environment;
    Side side;
    BenchmarkStrategy strategy;

    bool uses_future_information;

    BenchmarkPrices prices;
    BenchmarkMetrics metrics;

    double market_return_bps;
    std::int64_t market_volume;
    std::int64_t executable_capacity;
};

struct MonteCarloResult {
    std::vector<MonteCarloRecord> records;

    std::size_t market_paths = 0;
    std::size_t workers_used = 0;
};

inline ExperimentConfig configure_environment(
    const ExperimentConfig& base,
    ResearchEnvironment environment,
    std::uint64_t seed
) {
    auto config = base;

    config.market.seed = seed;
    config.scenario = "baseline";

    switch (environment) {
        case ResearchEnvironment::Normal:
            config.market.regime = MarketRegime::Normal;
            break;

        case ResearchEnvironment::Volatile:
            config.market.regime = MarketRegime::Volatile;
            break;

        case ResearchEnvironment::Illiquid:
            config.market.regime = MarketRegime::Illiquid;
            break;

        case ResearchEnvironment::Stressed:
            config.market.regime = MarketRegime::Stressed;
            break;

        case ResearchEnvironment::DynamicStress:
            config.market.regime = MarketRegime::Normal;
            config.scenario = "stress";
            break;

        default:
            throw std::invalid_argument(
                "Unknown research environment"
            );
    }

    config.validate();

    return config;
}

inline std::array<MonteCarloRecord, 8>
evaluate_market_path(
    const ExperimentConfig& base,
    ResearchEnvironment environment,
    std::uint64_t seed
) {
    auto config = configure_environment(
        base, environment, seed
    );

    const auto market = generate_synthetic_market(
        config.market,
        config.make_events()
    );

    std::array<MonteCarloRecord, 8> records{};

    std::size_t index = 0;

    for (const auto side : {Side::Buy, Side::Sell}) {
        config.parent.side = side;

        const auto scenario =
            make_synthetic_benchmark_scenario(
                config.parent, market
            );

        const auto result = run_benchmark(
            scenario, config.benchmark
        );

        if (result.strategies.size() != 4) {
            throw std::runtime_error(
                "Unexpected benchmark strategy count"
            );
        }

        std::int64_t volume = 0;
        std::int64_t capacity = 0;

        const double participation =
            config.benchmark.execution_constraints
                .max_participation_rate;

        for (const auto& interval :
             scenario.intervals) {

            const auto& realized = interval.realized;

            volume += realized.traded_volume;

            capacity += std::min(
                realized.available_liquidity,
                static_cast<int>(
                    std::floor(
                        participation *
                        realized.traded_volume
                    )
                )
            );
        }

        const double market_return =
            (
                result.prices.terminal_price /
                result.prices.arrival_price - 1.0
            ) * 10000.0;

        for (const auto& entry : result.strategies) {
            const auto& m = entry.metrics;

            if (!std::isfinite(
                    m.implementation_shortfall_bps
                ) ||
                m.filled_quantity < 0 ||
                m.remaining_quantity < 0 ||
                m.filled_quantity +
                    m.remaining_quantity !=
                    config.parent.quantity ||
                m.filled_quantity > capacity) {

                throw std::runtime_error(
                    "Invalid Monte Carlo execution result"
                );
            }

            records.at(index++) = {
                seed,
                environment,
                side,
                entry.strategy,
                entry.uses_future_information,
                result.prices,
                m,
                market_return,
                volume,
                capacity
            };
        }
    }

    return records;
}

inline MonteCarloResult run_monte_carlo(
    const MonteCarloConfig& config
) {
    config.validate();

    constexpr std::size_t records_per_path = 8;

    const std::size_t tasks =
        config.seeds * research_environments.size();

    MonteCarloResult result;

    result.market_paths = tasks;
    result.workers_used = std::min(
        config.workers, tasks
    );

    result.records.resize(
        tasks * records_per_path
    );

    std::atomic<std::size_t> next_task{0};
    std::atomic<bool> cancelled{false};

    std::exception_ptr failure;
    std::mutex failure_mutex;

    const auto worker = [&]() {
        try {
            while (!cancelled.load()) {
                const std::size_t task =
                    next_task.fetch_add(1);

                if (task >= tasks) {
                    break;
                }

                const std::size_t environment_index =
                    task / config.seeds;

                const std::size_t seed_index =
                    task % config.seeds;

                const auto seed =
                    config.first_seed +
                    static_cast<std::uint64_t>(
                        seed_index
                    );

                const auto records =
                    evaluate_market_path(
                        config.experiment,
                        research_environments.at(
                            environment_index
                        ),
                        seed
                    );

                const std::size_t offset =
                    task * records_per_path;

                for (std::size_t i = 0;
                     i < records.size(); ++i) {

                    result.records[offset + i] =
                        records[i];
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

    std::vector<std::thread> threads;

    threads.reserve(result.workers_used);

    try {
        for (std::size_t i = 0;
             i < result.workers_used; ++i) {

            threads.emplace_back(worker);
        }
    } catch (...) {
        cancelled.store(true);

        for (auto& thread : threads) {
            thread.join();
        }

        throw;
    }

    for (auto& thread : threads) {
        thread.join();
    }

    if (failure) {
        std::rethrow_exception(failure);
    }

    return result;
}

} // namespace execution
