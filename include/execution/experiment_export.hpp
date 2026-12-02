#pragma once

#include "execution/experiment_config.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>

namespace execution {

inline std::ofstream open_experiment_csv(
    const std::filesystem::path& path
) {
    std::ofstream file;

    file.exceptions(
        std::ios::failbit | std::ios::badbit
    );

    file.open(path);

    file.imbue(std::locale::classic());

    file << std::setprecision(
        std::numeric_limits<double>::max_digits10
    );

    return file;
}

inline void write_csv_optional(
    std::ostream& out,
    const std::optional<double>& value
) {
    if (value.has_value()) {
        out << *value;
    }
}

inline void write_benchmark_csv(
    std::ostream& out,
    const BenchmarkResult& result
) {
    out << std::setprecision(
        std::numeric_limits<double>::max_digits10
    );

    out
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

        out
            << strategy_name(entry.strategy) << ','
            << entry.uses_future_information << ','
            << m.parent_quantity << ','
            << m.filled_quantity << ','
            << m.remaining_quantity << ','
            << m.completion_rate << ','
            << result.prices.arrival_price << ','
            << result.prices.terminal_price << ',';

        write_csv_optional(
            out, result.prices.market_vwap
        );

        out << ',';

        write_csv_optional(
            out, m.average_execution_price
        );

        out << ',';

        write_csv_optional(
            out, m.arrival_slippage_bps
        );

        out << ',';

        write_csv_optional(
            out, m.vwap_slippage_bps
        );

        out
            << ',' << m.total_notional
            << ',' << m.total_fees
            << ',' << m.executed_shortfall
            << ',' << m.residual_opportunity_cost
            << ',' << m.total_implementation_shortfall
            << ',' << m.implementation_shortfall_bps
            << '\n';
    }
}

inline void export_market_path(
    std::ostream& out,
    const SyntheticMarketPath& path,
    const ParentOrder& parent
) {
    out
        << "minute,in_execution_window,"
        << "historical_volume_weight,"
        << "decision_bid,decision_ask,"
        << "decision_midpoint,observable_liquidity,"
        << "trailing_volatility,"
        << "realized_bid,realized_ask,"
        << "realized_midpoint,realized_spread_bps,"
        << "traded_volume,available_liquidity,"
        << "realized_log_return,realized_regime,"
        << "liquidity_shock_multiplier,"
        << "latent_minute_volatility\n";

    for (std::size_t i = 0;
         i < path.intervals.size();
         ++i) {

        const auto& interval = path.intervals[i];
        const auto& d = interval.decision;
        const auto& r = interval.realized;
        const auto& record = path.records.at(i);

        const bool in_window =
            d.minute >= parent.start_minute &&
            d.minute < parent.end_minute;

        out
            << d.minute << ','
            << in_window << ','
            << record.historical_volume_weight << ','
            << d.bid_price << ','
            << d.ask_price << ','
            << d.mid_price() << ','
            << d.observable_liquidity << ','
            << d.trailing_volatility << ','
            << r.bid_price << ','
            << r.ask_price << ','
            << r.mid_price() << ','
            << r.spread() / r.mid_price() * 10000.0
            << ','
            << r.traded_volume << ','
            << r.available_liquidity << ','
            << record.realized_log_return << ','
            << regime_name(record.realized_regime)
            << ','
            << record.liquidity_shock_multiplier
            << ','
            << record.latent_minute_volatility
            << '\n';
    }
}

inline void export_execution_fills(
    std::ostream& out,
    const BenchmarkResult& result
) {
    out
        << "strategy,minute,quantity,"
        << "price,fee_per_share,notional,total_fees\n";

    for (const auto& entry : result.strategies) {
        for (const auto& fill : entry.fills) {
            out
                << strategy_name(entry.strategy) << ','
                << fill.minute << ','
                << fill.quantity << ','
                << fill.price << ','
                << fill.fee_per_share << ','
                << fill.notional() << ','
                << fill.total_fees() << '\n';
        }
    }
}

inline void export_inventory(
    std::ostream& out,
    const BenchmarkScenario& scenario,
    const BenchmarkResult& result
) {
    out
        << "strategy,minute,filled_this_interval,"
        << "cumulative_filled,remaining_quantity,"
        << "completion_rate\n";

    for (const auto& entry : result.strategies) {
        std::map<int, std::int64_t> interval_fills;

        for (const auto& fill : entry.fills) {
            interval_fills[fill.minute] +=
                fill.quantity;
        }

        std::int64_t cumulative = 0;

        for (const auto& interval :
             scenario.intervals) {

            const int minute =
                interval.decision.minute;

            const auto filled =
                interval_fills[minute];

            cumulative += filled;

            const auto remaining =
                scenario.parent.quantity - cumulative;

            out
                << strategy_name(entry.strategy) << ','
                << minute << ','
                << filled << ','
                << cumulative << ','
                << remaining << ','
                << static_cast<double>(cumulative) /
                   static_cast<double>(
                       scenario.parent.quantity
                   )
                << '\n';
        }
    }
}

inline void export_causal_decisions(
    std::ostream& out,
    const BenchmarkResult& result
) {
    out
        << "minute,remaining_before,"
        << "requested_quantity,available_capacity,"
        << "filled_quantity,remaining_after\n";

    for (const auto& entry : result.strategies) {
        for (const auto& d : entry.causal_decisions) {
            out
                << d.minute << ','
                << d.remaining_before << ','
                << d.requested_quantity << ','
                << d.available_capacity << ','
                << d.filled_quantity << ','
                << d.remaining_after << '\n';
        }
    }
}

inline void export_experiment_metadata(
    std::ostream& out,
    const ExperimentConfig& config
) {
    const auto& m = config.market;
    const auto& p = config.parent;
    const auto& b = config.benchmark;
    const auto& e = b.execution_constraints;
    const auto& c = b.causal_config;

    out << "parameter,value\n";

    const auto write = [&](const char* key,
                           const auto& value) {
        out << key << ',' << value << '\n';
    };

    write("schema_version", 1);
    write("seed", m.seed);
    write("scenario", config.scenario);
    write("initial_regime", regime_name(m.regime));
    write("symbol", p.symbol);

    write(
        "side",
        p.side == Side::Buy ? "buy" : "sell"
    );

    write("parent_quantity", p.quantity);
    write("start_minute", p.start_minute);
    write("end_minute_exclusive", p.end_minute);

    write("initial_price", m.initial_price);
    write("annual_drift", m.annual_drift);
    write("annual_volatility", m.annual_volatility);
    write("trading_days_per_year",
          m.trading_days_per_year);
    write("trading_minutes_per_day",
          m.trading_minutes_per_day);
    write("average_volume_per_minute",
          m.average_volume_per_minute);
    write("baseline_liquidity_fraction",
          m.baseline_liquidity_fraction);
    write("baseline_spread_bps",
          m.baseline_spread_bps);
    write("volume_noise", m.volume_noise);
    write("liquidity_noise", m.liquidity_noise);
    write("volume_seasonality_strength",
          m.volume_seasonality_strength);
    write("volume_seasonality_exponent",
          m.volume_seasonality_exponent);
    write("volatility_ewma_decay",
          m.volatility_ewma_decay);

    write("max_participation_rate",
          e.max_participation_rate);
    write("fee_per_share", e.fee_per_share);
    write("market_impact_coefficient",
          e.market_impact.coefficient);
    write("static_carry_forward",
          b.static_carry_forward);

    write("offline_liquidity_sensitivity",
          b.offline_liquidity_sensitivity);
    write("offline_volatility_sensitivity",
          b.offline_volatility_sensitivity);

    write("causal_liquidity_sensitivity",
          c.liquidity_sensitivity);
    write("causal_volatility_sensitivity",
          c.volatility_sensitivity);
    write("causal_reference_liquidity",
          c.reference_liquidity);
    write("causal_min_adjustment",
          c.min_adjustment);
    write("causal_max_adjustment",
          c.max_adjustment);
    write("causal_terminal_urgency",
          c.terminal_urgency);
}

inline void export_experiment(
    const ExperimentConfig& config,
    const SyntheticMarketPath& path,
    const BenchmarkScenario& scenario,
    const BenchmarkResult& result
) {
    namespace fs = std::filesystem;

    const auto& directory = config.output_dir;

    fs::create_directories(directory);

    if (!fs::is_empty(directory)) {
        throw std::runtime_error(
            "Output directory must be empty: " +
            directory.string()
        );
    }

    {
        auto file = open_experiment_csv(
            directory / "experiment.csv"
        );

        export_experiment_metadata(file, config);
        file.close();
    }

    {
        auto file = open_experiment_csv(
            directory / "benchmark.csv"
        );

        write_benchmark_csv(file, result);
        file.close();
    }

    {
        auto file = open_experiment_csv(
            directory / "market_path.csv"
        );

        export_market_path(
            file, path, scenario.parent
        );

        file.close();
    }

    {
        auto file = open_experiment_csv(
            directory / "fills.csv"
        );

        export_execution_fills(file, result);
        file.close();
    }

    {
        auto file = open_experiment_csv(
            directory / "inventory.csv"
        );

        export_inventory(file, scenario, result);
        file.close();
    }

    {
        auto file = open_experiment_csv(
            directory / "causal_decisions.csv"
        );

        export_causal_decisions(file, result);
        file.close();
    }
}

} // namespace execution
