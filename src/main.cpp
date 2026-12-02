#include "execution/experiment_export.hpp"

#include <exception>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <string>

namespace {

using namespace execution;

BenchmarkScenario make_demo_scenario() {
    return {
        {"AAPL", Side::Buy, 1000, 0, 4},
        {1.0, 2.0, 3.0, 2.0},
        {
            {{0, 99.98, 100.02, 100, 0.01},
             {0, 99.98, 100.02, 1000, 100, 0.01}},

            {{1, 100.08, 100.12, 300, 0.02},
             {1, 100.08, 100.12, 1600, 300, 0.02}},

            {{2, 100.18, 100.22, 500, 0.01},
             {2, 100.18, 100.22, 2400, 500, 0.01}},

            {{3, 100.38, 100.42, 200, 0.03},
             {3, 100.38, 100.42, 1200, 200, 0.03}}
        }
    };
}

BenchmarkConfig make_demo_config() {
    BenchmarkConfig config;

    config.execution_constraints.max_participation_rate =
        0.25;

    config.execution_constraints.fee_per_share =
        0.005;

    config.execution_constraints.market_impact.coefficient =
        0.5;

    config.static_carry_forward = true;

    return config;
}

void print_csv(const BenchmarkResult& result) {
    write_benchmark_csv(std::cout, result);
}

void print_summary(
    const BenchmarkScenario& scenario,
    const BenchmarkConfig& config,
    const BenchmarkResult& result,
    const std::string& experiment_name =
        "Deterministic benchmark"
) {
    std::cout << std::fixed << std::setprecision(4);

    std::cout
        << "\nADAPTIVE VWAP EXECUTION ENGINE\n"
        << "========================================"
        << "========================================\n"
        << "Experiment: " << experiment_name << '\n'
        << "Symbol: " << scenario.parent.symbol << '\n'
        << "Side: "
        << (scenario.parent.side == Side::Buy
            ? "BUY" : "SELL")
        << '\n'
        << "Parent quantity: "
        << scenario.parent.quantity << '\n'
        << "Participation limit: "
        << config.execution_constraints
               .max_participation_rate * 100.0
        << "%\n"
        << "Impact coefficient: "
        << config.execution_constraints
               .market_impact.coefficient
        << '\n'
        << "Fee per share: "
        << config.execution_constraints.fee_per_share
        << '\n'
        << "Arrival midpoint: "
        << result.prices.arrival_price << '\n'
        << "Terminal midpoint: "
        << result.prices.terminal_price << '\n'
        << "Market VWAP proxy: ";

    if (result.prices.market_vwap.has_value()) {
        std::cout << *result.prices.market_vwap;
    } else {
        std::cout << "N/A";
    }

    std::cout << "\n\n";

    std::cout
        << std::left
        << std::setw(25) << "Strategy"
        << std::right
        << std::setw(9) << "Filled"
        << std::setw(10) << "Residual"
        << std::setw(13) << "Completion%"
        << std::setw(13) << "IS (bps)"
        << std::setw(13) << "Total IS"
        << '\n';

    std::cout << std::string(83, '-') << '\n';

    for (const auto& entry : result.strategies) {
        const auto& m = entry.metrics;

        std::cout
            << std::left
            << std::setw(25)
            << strategy_name(entry.strategy)
            << std::right
            << std::setw(9) << m.filled_quantity
            << std::setw(10) << m.remaining_quantity
            << std::setw(13) << m.completion_rate * 100.0
            << std::setw(13)
            << m.implementation_shortfall_bps
            << std::setw(13)
            << m.total_implementation_shortfall
            << '\n';
    }

    std::cout
        << "\nResearch conventions:\n"
        << "- Lower implementation shortfall is better.\n"
        << "- Residual inventory is marked to the "
        << "terminal midpoint.\n"
        << "- Offline Adaptive VWAP uses future "
        << "market information.\n"
        << "- Market VWAP is a volume-weighted "
        << "midpoint proxy.\n"
        << "- Results describe one synthetic "
        << "market path.\n\n";
}

void print_usage(const char* program) {
    std::cout
        << "Usage: " << program << " [--csv | --help]\n"
        << "       " << program
        << " --synthetic [options]\n\n"
        << "Default: deterministic benchmark\n"
        << "--csv: deterministic CSV output\n"
        << "--help: display usage information\n\n"
        << "Synthetic experiment options:\n"
        << "  --seed N             Default: 42\n"
        << "  --regime NAME        normal, volatile, "
        << "illiquid, stressed\n"
        << "  --scenario NAME      baseline or stress\n"
        << "  --quantity N         Default: 50000\n"
        << "  --side SIDE          buy or sell\n"
        << "  --participation X    Default: 0.20\n"
        << "  --start N            Default: 60\n"
        << "  --end N              Default: 330 "
        << "(exclusive)\n"
        << "  --output-dir PATH    Empty output directory\n";
}

int run_synthetic_experiment(int argc, char* argv[]) {
    const auto config =
        parse_experiment_arguments(argc, argv);

    const auto market = generate_synthetic_market(
        config.market,
        config.make_events()
    );

    const auto scenario =
        make_synthetic_benchmark_scenario(
            config.parent, market
        );

    const auto result =
        run_benchmark(scenario, config.benchmark);

    export_experiment(
        config, market, scenario, result
    );

    print_summary(
        scenario,
        config.benchmark,
        result,
        "Stochastic benchmark"
    );

    std::cout
        << "Seed: " << config.market.seed << '\n'
        << "Initial regime: "
        << regime_name(config.market.regime) << '\n'
        << "Scenario: " << config.scenario << '\n'
        << "Execution window: ["
        << config.parent.start_minute << ", "
        << config.parent.end_minute << ")\n"
        << "Datasets exported to: "
        << config.output_dir.string() << '\n';

    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc >= 2 &&
            std::string(argv[1]) == "--synthetic") {
            return run_synthetic_experiment(argc, argv);
        }

        bool csv = false;

        if (argc > 2) {
            std::cerr << "Too many arguments.\n";
            return 2;
        }

        if (argc == 2) {
            const std::string argument = argv[1];

            if (argument == "--help") {
                print_usage(argv[0]);
                return 0;
            }

            if (argument == "--csv") {
                csv = true;
            } else {
                std::cerr
                    << "Unknown argument: "
                    << argument << '\n';
                return 2;
            }
        }

        const auto scenario = make_demo_scenario();
        const auto config = make_demo_config();

        const auto result =
            run_benchmark(scenario, config);

        if (csv) {
            print_csv(result);
        } else {
            print_summary(scenario, config, result);
        }

        return 0;

    } catch (const std::exception& error) {
        std::cerr
            << "Execution engine error: "
            << error.what() << '\n';

        return 1;
    }
}
