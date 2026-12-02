#pragma once

#include "execution/synthetic_market.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>

namespace execution {

struct ExperimentConfig {
    SyntheticMarketConfig market{};

    ParentOrder parent{
        "AAPL", Side::Buy, 50000, 60, 330
    };

    BenchmarkConfig benchmark{};

    std::string scenario = "baseline";

    std::filesystem::path output_dir =
        "results/synthetic_demo";

    ExperimentConfig() {
        benchmark.execution_constraints
            .max_participation_rate = 0.20;

        benchmark.execution_constraints
            .fee_per_share = 0.005;

        benchmark.execution_constraints
            .market_impact.coefficient = 0.5;

        benchmark.causal_config
            .reference_liquidity = 400.0;
    }

    void validate() const {
        market.validate();
        parent.validate();
        benchmark.validate();

        if (parent.side != Side::Buy &&
            parent.side != Side::Sell) {
            throw std::invalid_argument(
                "Invalid execution side"
            );
        }

        if (parent.end_minute >
            market.trading_minutes_per_day) {
            throw std::invalid_argument(
                "Execution window exceeds market session"
            );
        }

        if (parent.quantity <
            parent.end_minute - parent.start_minute) {
            throw std::invalid_argument(
                "Parent quantity must cover benchmark grid"
            );
        }

        if (scenario != "baseline" &&
            scenario != "stress") {
            throw std::invalid_argument(
                "Unknown experiment scenario"
            );
        }

        if (output_dir.empty()) {
            throw std::invalid_argument(
                "Output directory cannot be empty"
            );
        }
    }

    MarketEventSchedule make_events() const {
        if (scenario == "baseline") {
            return {};
        }

        return {
            {
                {120, MarketRegime::Volatile},
                {180, MarketRegime::Stressed},
                {270, MarketRegime::Normal}
            },
            {
                {180, 210, 0.10},
                {210, 240, 0.50}
            }
        };
    }
};

inline MarketRegime parse_regime(
    const std::string& value
) {
    if (value == "normal")
        return MarketRegime::Normal;

    if (value == "volatile")
        return MarketRegime::Volatile;

    if (value == "illiquid")
        return MarketRegime::Illiquid;

    if (value == "stressed")
        return MarketRegime::Stressed;

    throw std::invalid_argument(
        "Unknown market regime: " + value
    );
}

template <typename Integer>
inline Integer parse_experiment_integer(
    const std::string& value
) {
    Integer result{};

    const auto parsed = std::from_chars(
        value.data(),
        value.data() + value.size(),
        result
    );

    if (parsed.ec != std::errc{} ||
        parsed.ptr != value.data() + value.size()) {
        throw std::invalid_argument(
            "Invalid integer: " + value
        );
    }

    return result;
}

inline double parse_experiment_double(
    const std::string& value
) {
    std::size_t consumed = 0;

    const double result =
        std::stod(value, &consumed);

    if (consumed != value.size() ||
        !std::isfinite(result)) {
        throw std::invalid_argument(
            "Invalid numeric value: " + value
        );
    }

    return result;
}

inline ExperimentConfig parse_experiment_arguments(
    int argc,
    char* argv[],
    int first_argument = 2
) {
    ExperimentConfig config;

    for (int i = first_argument; i < argc; ++i) {
        const std::string option = argv[i];

        if (i + 1 >= argc) {
            throw std::invalid_argument(
                "Missing value for " + option
            );
        }

        const std::string value = argv[++i];

        if (option == "--seed") {
            config.market.seed =
                parse_experiment_integer<
                    std::uint64_t
                >(value);

        } else if (option == "--regime") {
            config.market.regime =
                parse_regime(value);

        } else if (option == "--scenario") {
            config.scenario = value;

        } else if (option == "--quantity") {
            config.parent.quantity =
                parse_experiment_integer<int>(value);

        } else if (option == "--start") {
            config.parent.start_minute =
                parse_experiment_integer<int>(value);

        } else if (option == "--end") {
            config.parent.end_minute =
                parse_experiment_integer<int>(value);

        } else if (option == "--side") {
            if (value == "buy") {
                config.parent.side = Side::Buy;
            } else if (value == "sell") {
                config.parent.side = Side::Sell;
            } else {
                throw std::invalid_argument(
                    "Side must be buy or sell"
                );
            }

        } else if (option == "--participation") {
            config.benchmark.execution_constraints
                .max_participation_rate =
                    parse_experiment_double(value);

        } else if (option == "--output-dir") {
            config.output_dir = value;

        } else {
            throw std::invalid_argument(
                "Unknown experiment option: " + option
            );
        }
    }

    config.validate();

    config.make_events().validate(
        config.market.trading_minutes_per_day
    );

    return config;
}

} // namespace execution
