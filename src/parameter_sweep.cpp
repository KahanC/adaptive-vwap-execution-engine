#include "execution/experiment_config.hpp"
#include "execution/synthetic_market.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <vector>

using namespace execution;

namespace {

constexpr int seed_count = 256;
constexpr std::uint64_t first_seed = 100000;

struct Parameters {
    double alpha;
    double beta;
    double reference;
};

struct Environment {
    std::string name;
    MarketRegime regime;
    bool dynamic;
};

struct Statistics {
    std::vector<double> costs;
    double residual_sum = 0.0;
    double excess_sum = 0.0;

    void add(
        const BenchmarkMetrics& metrics,
        double minimum_residual
    ) {
        const double quantity =
            static_cast<double>(metrics.parent_quantity);

        const double residual =
            static_cast<double>(metrics.remaining_quantity);

        const double excess = residual - minimum_residual;

        if (
            quantity <= 0.0 ||
            excess < -1e-9 ||
            residual > quantity ||
            !std::isfinite(
                metrics.implementation_shortfall_bps
            )
        ) {
            throw std::runtime_error(
                "Invalid execution observation"
            );
        }

        costs.push_back(
            metrics.implementation_shortfall_bps
        );

        residual_sum += residual / quantity;
        excess_sum += std::max(0.0, excess) / quantity;
    }

    double mean_cost() const {
        double sum = 0.0;

        for (double value : costs) {
            sum += value;
        }

        return sum / static_cast<double>(costs.size());
    }

    double mean_residual() const {
        return residual_sum /
            static_cast<double>(costs.size());
    }

    double mean_excess() const {
        return excess_sum /
            static_cast<double>(costs.size());
    }

    double cvar(double confidence) const {
        auto sorted = costs;

        std::sort(
            sorted.begin(),
            sorted.end(),
            std::greater<double>()
        );

        const double tail =
            (1.0 - confidence) *
            static_cast<double>(sorted.size());

        double remaining = tail;
        double sum = 0.0;

        for (double value : sorted) {
            if (remaining <= 0.0) {
                break;
            }

            const double weight =
                std::min(1.0, remaining);

            sum += weight * value;
            remaining -= weight;
        }

        return sum / tail;
    }
};

double minimum_residual(
    const BenchmarkScenario& scenario,
    const ExecutionConstraints& constraints
) {
    std::int64_t capacity = 0;

    for (const auto& interval : scenario.intervals) {
        const auto& market = interval.realized;

        const auto participation_capacity =
            static_cast<int>(
                std::floor(
                    constraints.max_participation_rate *
                    static_cast<double>(
                        market.traded_volume
                    )
                )
            );

        capacity += std::min(
            market.available_liquidity,
            participation_capacity
        );
    }

    return static_cast<double>(
        std::max<std::int64_t>(
            0,
            static_cast<std::int64_t>(
                scenario.parent.quantity
            ) - capacity
        )
    );
}

} // namespace

int main() {
    try {
        const auto started =
            std::chrono::steady_clock::now();

        const std::array<double, 4> alphas{
            0.0, 0.25, 0.5, 1.0
        };

        const std::array<double, 4> betas{
            0.0, 1.0, 250.0, 1000.0
        };

        const std::array<double, 3> references{
            200.0, 400.0, 600.0
        };

        const std::array<Environment, 5> environments{{
            {"normal", MarketRegime::Normal, false},
            {"volatile", MarketRegime::Volatile, false},
            {"illiquid", MarketRegime::Illiquid, false},
            {"stressed", MarketRegime::Stressed, false},
            {"dynamic_stress", MarketRegime::Normal, true}
        }};

        const std::array<Side, 2> sides{
            Side::Buy, Side::Sell
        };

        std::vector<Parameters> parameters;

        for (double alpha : alphas) {
            for (double beta : betas) {
                for (double reference : references) {
                    parameters.push_back({
                        alpha, beta, reference
                    });
                }
            }
        }

        constexpr std::size_t strata = 10;

        std::vector<std::array<Statistics, strata>>
            results(parameters.size());

        std::array<Statistics, strata> vwap_results;

        std::size_t evaluations = 0;

        for (
            std::size_t e = 0;
            e < environments.size();
            ++e
        ) {
            const auto& environment = environments[e];

            ExperimentConfig config;

            config.market.regime = environment.regime;

            config.scenario =
                environment.dynamic ? "stress" : "baseline";

            const auto events = config.make_events();

            for (int i = 0; i < seed_count; ++i) {
                config.market.seed =
                    first_seed +
                    static_cast<std::uint64_t>(i);

                const auto path =
                    generate_synthetic_market(
                        config.market, events
                    );

                for (
                    std::size_t s = 0;
                    s < sides.size();
                    ++s
                ) {
                    config.parent.side = sides[s];

                    const auto scenario =
                        make_synthetic_benchmark_scenario(
                            config.parent, path
                        );

                    const std::size_t stratum = e * 2 + s;

                    const auto& constraints =
                        config.benchmark.execution_constraints;

                    const double unavoidable =
                        minimum_residual(
                            scenario, constraints
                        );

                    const auto baseline =
                        run_benchmark(
                            scenario, config.benchmark
                        );

                    bool found_vwap = false;

                    for (
                        const auto& strategy :
                        baseline.strategies
                    ) {
                        if (
                            strategy.strategy ==
                            BenchmarkStrategy::VWAP
                        ) {
                            vwap_results[stratum].add(
                                strategy.metrics,
                                unavoidable
                            );

                            found_vwap = true;
                        }
                    }

                    if (!found_vwap) {
                        throw std::runtime_error(
                            "Missing VWAP benchmark"
                        );
                    }

                    for (
                        std::size_t p = 0;
                        p < parameters.size();
                        ++p
                    ) {
                        auto causal =
                            config.benchmark.causal_config;

                        causal.liquidity_sensitivity =
                            parameters[p].alpha;

                        causal.volatility_sensitivity =
                            parameters[p].beta;

                        causal.reference_liquidity =
                            parameters[p].reference;

                        const auto execution =
                            simulate_causal_execution(
                                scenario.parent,
                                scenario.historical_volume_profile,
                                scenario.intervals,
                                causal,
                                constraints
                            );

                        const auto metrics =
                            calculate_benchmark_metrics(
                                scenario.parent,
                                execution.fills,
                                baseline.prices
                            );

                        results[p][stratum].add(
                            metrics, unavoidable
                        );

                        ++evaluations;
                    }
                }
            }

            std::cout
                << "PASS: " << environment.name
                << " parameter evaluations completed\n"
                << std::flush;
        }

        const std::size_t expected =
            parameters.size() *
            environments.size() *
            sides.size() *
            static_cast<std::size_t>(seed_count);

        if (evaluations != expected) {
            throw std::runtime_error(
                "Unexpected evaluation count"
            );
        }

        const std::filesystem::path directory =
            "results/stage8_sensitivity";

        std::filesystem::create_directories(directory);

        const auto output_path =
            directory / "parameter_sweep.csv";

        if (std::filesystem::exists(output_path)) {
            throw std::runtime_error(
                "Sweep output already exists"
            );
        }

        std::ofstream output(output_path);

        output.exceptions(
            std::ios::failbit | std::ios::badbit
        );

        output.imbue(std::locale::classic());

        output << std::setprecision(
            std::numeric_limits<double>::max_digits10
        );

        output
            << "strategy,config_id,alpha,beta,"
            << "reference_liquidity,environment,side,n,"
            << "mean_cost_bps,mean_residual_fraction,"
            << "mean_excess_fraction,cvar_95,cvar_99\n";

        auto write_statistics = [&output](
            const Statistics& stats
        ) {
            if (
                stats.costs.size() !=
                static_cast<std::size_t>(seed_count)
            ) {
                throw std::runtime_error(
                    "Incomplete sensitivity stratum"
                );
            }

            output
                << ',' << stats.costs.size()
                << ',' << stats.mean_cost()
                << ',' << stats.mean_residual()
                << ',' << stats.mean_excess()
                << ',' << stats.cvar(0.95)
                << ',' << stats.cvar(0.99)
                << '\n';
        };

        for (
            std::size_t e = 0;
            e < environments.size();
            ++e
        ) {
            for (std::size_t s = 0; s < 2; ++s) {
                const std::size_t index = e * 2 + s;

                const char* side =
                    s == 0 ? "buy" : "sell";

                output
                    << "VWAP,-1,,,,"
                    << environments[e].name
                    << ',' << side;

                write_statistics(vwap_results[index]);

                for (
                    std::size_t p = 0;
                    p < parameters.size();
                    ++p
                ) {
                    output
                        << "Causal Adaptive VWAP,"
                        << p
                        << ',' << parameters[p].alpha
                        << ',' << parameters[p].beta
                        << ',' << parameters[p].reference
                        << ',' << environments[e].name
                        << ',' << side;

                    write_statistics(results[p][index]);
                }
            }
        }

        output.close();

        const double elapsed =
            std::chrono::duration<double>(
                std::chrono::steady_clock::now() - started
            ).count();

        std::cout
            << "\nConfigurations: " << parameters.size()
            << "\nDevelopment seeds: " << seed_count
            << "\nMarket paths: "
            << environments.size() * seed_count
            << "\nCausal evaluations: " << evaluations
            << "\nOutput rows: "
            << (parameters.size() + 1) * strata
            << "\nElapsed seconds: " << elapsed
            << "\nPASS: Parameter sweep completed\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "ERROR: " << error.what() << '\n';
        return 1;
    }
}
