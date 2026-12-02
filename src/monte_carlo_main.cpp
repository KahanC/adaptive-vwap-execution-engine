#include "execution/monte_carlo_export.hpp"

#include <charconv>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>

namespace {

std::uint64_t parse_unsigned(
    const std::string& value,
    const std::string& option
) {
    std::uint64_t parsed = 0;

    const auto result = std::from_chars(
        value.data(),
        value.data() + value.size(),
        parsed
    );

    if (result.ec != std::errc{} ||
        result.ptr != value.data() + value.size()) {

        throw std::invalid_argument(
            "Invalid value for " + option
        );
    }

    return parsed;
}

std::size_t parse_size(
    const std::string& value,
    const std::string& option
) {
    const auto parsed = parse_unsigned(value, option);

    if (parsed > std::numeric_limits<std::size_t>::max()) {
        throw std::invalid_argument(
            "Value exceeds supported range: " + option
        );
    }

    return static_cast<std::size_t>(parsed);
}

void print_usage() {
    std::cout
        << "MONTE CARLO EXECUTION RESEARCH ENGINE\n\n"
        << "Usage:\n"
        << "  monte_carlo_engine [options]\n\n"
        << "Options:\n"
        << "  --seeds N          Seeds per environment (default 1000)\n"
        << "  --first-seed N     Initial seed (default 100000)\n"
        << "  --workers N        Worker threads (default 4)\n"
        << "  --output-dir PATH  Required new output directory\n"
        << "  --help             Display usage information\n";
}

} // namespace

int main(int argc, char** argv) {
    using namespace execution;
    using Clock = std::chrono::steady_clock;

    try {
        MonteCarloConfig config;

        std::filesystem::path output_directory;

        if (argc == 2 &&
            std::string(argv[1]) == "--help") {

            print_usage();
            return 0;
        }

        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];

            if (option != "--seeds" &&
                option != "--first-seed" &&
                option != "--workers" &&
                option != "--output-dir") {

                throw std::invalid_argument(
                    "Unknown option: " + option
                );
            }

            if (i + 1 >= argc) {
                throw std::invalid_argument(
                    "Missing value for " + option
                );
            }

            const std::string value = argv[++i];

            if (option == "--seeds") {
                config.seeds = parse_size(value, option);
            } else if (option == "--first-seed") {
                config.first_seed = parse_unsigned(value, option);
            } else if (option == "--workers") {
                config.workers = parse_size(value, option);
            } else {
                output_directory = value;
            }
        }

        if (output_directory.empty()) {
            throw std::invalid_argument(
                "--output-dir is required"
            );
        }

        config.validate();

        if (std::filesystem::exists(output_directory)) {
            throw std::invalid_argument(
                "Output directory already exists"
            );
        }

        std::cout
            << "MONTE CARLO EXECUTION RESEARCH ENGINE\n"
            << "=====================================\n"
            << "Seeds per environment: " << config.seeds << '\n'
            << "First seed: " << config.first_seed << '\n'
            << "Market environments: 5\n"
            << "Workers requested: " << config.workers << '\n'
            << "Parent quantity: "
            << config.experiment.parent.quantity << '\n'
            << "Execution window: ["
            << config.experiment.parent.start_minute << ", "
            << config.experiment.parent.end_minute << ")\n\n";

        const auto start = Clock::now();

        const auto result = run_monte_carlo(config);

        const auto simulation_end = Clock::now();

        export_monte_carlo_results(
            output_directory, config, result
        );

        const auto export_end = Clock::now();

        const double simulation_seconds =
            std::chrono::duration<double>(
                simulation_end - start
            ).count();

        const double export_seconds =
            std::chrono::duration<double>(
                export_end - simulation_end
            ).count();

        const double throughput =
            static_cast<double>(result.records.size()) /
            simulation_seconds;

        std::cout << std::fixed << std::setprecision(6);

        std::cout
            << "Market paths: " << result.market_paths << '\n'
            << "Strategy evaluations: "
            << result.records.size() << '\n'
            << "Workers used: " << result.workers_used << '\n'
            << "Simulation seconds: " << simulation_seconds << '\n'
            << "CSV export seconds: " << export_seconds << '\n'
            << "Total seconds: "
            << simulation_seconds + export_seconds << '\n'
            << "Evaluations/sec: " << throughput << '\n'
            << "Output directory: "
            << output_directory.string() << '\n'
            << "\nPASS: Monte Carlo experiment completed\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
