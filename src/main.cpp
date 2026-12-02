#include "execution/benchmark.hpp"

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

void write_optional(
    const std::optional<double>& value
) {
    if (value.has_value()) {
        std::cout << *value;
    }
}

void print_csv(const BenchmarkResult& result) {
    std::cout << std::setprecision(
        std::numeric_limits<double>::max_digits10
    );

    std::cout
        << "strategy,uses_future_information,"
        << "parent_quantity,filled_quantity,"
        << "remaining_quantity,completion_rate,"
        << "arrival_price,terminal_price,"
        << "market_vwap_proxy,"
        << "average_execution_price,"
        << "arrival_slippage_bps,vwap_slippage_bps,"
        << "total_notional,total_fees,"
        << "executed_shortfall,"
        << "residual_opportunity_cost,"
        << "total_implementation_shortfall,"
        << "implementation_shortfall_bps\n";

    for (const auto& entry : result.strategies) {
        const auto& m = entry.metrics;

        std::cout
            << strategy_name(entry.strategy) << ','
            << (entry.uses_future_information ? 1 : 0)
            << ','
            << m.parent_quantity << ','
            << m.filled_quantity << ','
            << m.remaining_quantity << ','
            << m.completion_rate << ','
            << result.prices.arrival_price << ','
            << result.prices.terminal_price << ',';

        write_optional(result.prices.market_vwap);
        std::cout << ',';

        write_optional(m.average_execution_price);
        std::cout << ',';

        write_optional(m.arrival_slippage_bps);
        std::cout << ',';

        write_optional(m.vwap_slippage_bps);

        std::cout
            << ',' << m.total_notional
            << ',' << m.total_fees
            << ',' << m.executed_shortfall
            << ',' << m.residual_opportunity_cost
            << ',' << m.total_implementation_shortfall
            << ',' << m.implementation_shortfall_bps
            << '\n';
    }
}

void print_summary(
    const BenchmarkScenario& scenario,
    const BenchmarkConfig& config,
    const BenchmarkResult& result
) {
    std::cout << std::fixed << std::setprecision(4);

    std::cout
        << "\nADAPTIVE VWAP EXECUTION ENGINE\n"
        << "========================================"
        << "========================================\n"
        << "Experiment: Deterministic benchmark\n"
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
        << "deterministic scenario.\n\n";
}

void print_usage(const char* program) {
    std::cout
        << "Usage: " << program << " [--csv | --help]\n"
        << "  Default: human-readable benchmark\n"
        << "  --csv:   machine-readable benchmark results\n"
        << "  --help:  display usage information\n";
}

} // namespace

int main(int argc, char* argv[]) {
    try {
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
