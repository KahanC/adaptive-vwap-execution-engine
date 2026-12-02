#pragma once

#include "execution/monte_carlo.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <optional>
#include <ostream>
#include <stdexcept>

namespace execution {

inline void write_mc_optional(
    std::ostream& output,
    const std::optional<double>& value
) {
    if (value.has_value()) {
        output << *value;
    }
}

inline void write_monte_carlo_csv(
    std::ostream& output,
    const MonteCarloResult& result
) {
    output.imbue(std::locale::classic());

    output << std::setprecision(
        std::numeric_limits<double>::max_digits10
    );

    output
        << "seed,environment,side,strategy,"
        << "uses_future_information,"
        << "market_return_bps,market_volume,"
        << "executable_capacity,"
        << "arrival_price,terminal_price,market_vwap_proxy,"
        << "parent_quantity,filled_quantity,remaining_quantity,"
        << "completion_rate,residual_fraction,"
        << "average_execution_price,arrival_slippage_bps,"
        << "vwap_slippage_bps,total_notional,total_fees,"
        << "executed_shortfall,residual_opportunity_cost,"
        << "total_implementation_shortfall,"
        << "implementation_shortfall_bps\n";

    for (const auto& row : result.records) {
        const auto& m = row.metrics;

        output
            << row.seed << ','
            << environment_name(row.environment) << ','
            << (row.side == Side::Buy ? "buy" : "sell") << ','
            << strategy_name(row.strategy) << ','
            << static_cast<int>(row.uses_future_information) << ','
            << row.market_return_bps << ','
            << row.market_volume << ','
            << row.executable_capacity << ','
            << row.prices.arrival_price << ','
            << row.prices.terminal_price << ',';

        write_mc_optional(output, row.prices.market_vwap);

        output
            << ',' << m.parent_quantity
            << ',' << m.filled_quantity
            << ',' << m.remaining_quantity
            << ',' << m.completion_rate
            << ',' << static_cast<double>(m.remaining_quantity) /
                       static_cast<double>(m.parent_quantity)
            << ',';

        write_mc_optional(output, m.average_execution_price);

        output << ',';

        write_mc_optional(output, m.arrival_slippage_bps);

        output << ',';

        write_mc_optional(output, m.vwap_slippage_bps);

        output
            << ',' << m.total_notional
            << ',' << m.total_fees
            << ',' << m.executed_shortfall
            << ',' << m.residual_opportunity_cost
            << ',' << m.total_implementation_shortfall
            << ',' << m.implementation_shortfall_bps
            << '\n';
    }

    if (!output) {
        throw std::runtime_error(
            "Monte Carlo CSV serialization failed"
        );
    }
}

inline void export_monte_carlo_results(
    const std::filesystem::path& directory,
    const MonteCarloConfig& config,
    const MonteCarloResult& result
) {
    namespace fs = std::filesystem;

    if (fs::exists(directory)) {
        throw std::runtime_error(
            "Monte Carlo output directory already exists"
        );
    }

    if (!fs::create_directories(directory)) {
        throw std::runtime_error(
            "Unable to create Monte Carlo output directory"
        );
    }

    try {
        std::ofstream results(
            directory / "monte_carlo_results.csv"
        );

        results.exceptions(
            std::ios::failbit | std::ios::badbit
        );

        write_monte_carlo_csv(results, result);
        results.close();

        std::ofstream metadata(
            directory / "monte_carlo_metadata.csv"
        );

        metadata.exceptions(
            std::ios::failbit | std::ios::badbit
        );

        metadata.imbue(std::locale::classic());

        metadata << std::setprecision(
            std::numeric_limits<double>::max_digits10
        );

        const auto& e = config.experiment;
        const auto& market = e.market;
        const auto& benchmark = e.benchmark;
        const auto& causal = benchmark.causal_config;
        const auto& constraints =
            benchmark.execution_constraints;

        metadata
            << "parameter,value\n"
            << "schema_version,1\n"
            << "first_seed," << config.first_seed << '\n'
            << "seeds_per_environment," << config.seeds << '\n'
            << "environment_count,5\n"
            << "market_paths," << result.market_paths << '\n'
            << "strategy_count,4\n"
            << "side_count,2\n"
            << "strategy_evaluations,"
            << result.records.size() << '\n'
            << "workers_requested," << config.workers << '\n'
            << "workers_used," << result.workers_used << '\n'
            << "parent_quantity," << e.parent.quantity << '\n'
            << "start_minute," << e.parent.start_minute << '\n'
            << "end_minute_exclusive," << e.parent.end_minute << '\n'
            << "initial_price," << market.initial_price << '\n'
            << "annual_drift," << market.annual_drift << '\n'
            << "annual_volatility," << market.annual_volatility << '\n'
            << "trading_days_per_year,"
            << market.trading_days_per_year << '\n'
            << "trading_minutes_per_day,"
            << market.trading_minutes_per_day << '\n'
            << "average_volume_per_minute,"
            << market.average_volume_per_minute << '\n'
            << "baseline_liquidity_fraction,"
            << market.baseline_liquidity_fraction << '\n'
            << "baseline_spread_bps,"
            << market.baseline_spread_bps << '\n'
            << "volume_noise," << market.volume_noise << '\n'
            << "liquidity_noise," << market.liquidity_noise << '\n'
            << "volume_seasonality_strength,"
            << market.volume_seasonality_strength << '\n'
            << "volume_seasonality_exponent,"
            << market.volume_seasonality_exponent << '\n'
            << "volatility_ewma_decay,"
            << market.volatility_ewma_decay << '\n'
            << "max_participation_rate,"
            << constraints.max_participation_rate << '\n'
            << "fee_per_share,"
            << constraints.fee_per_share << '\n'
            << "market_impact_coefficient,"
            << constraints.market_impact.coefficient << '\n'
            << "static_carry_forward,"
            << static_cast<int>(benchmark.static_carry_forward)
            << '\n'
            << "offline_liquidity_sensitivity,"
            << benchmark.offline_liquidity_sensitivity << '\n'
            << "offline_volatility_sensitivity,"
            << benchmark.offline_volatility_sensitivity << '\n'
            << "causal_liquidity_sensitivity,"
            << causal.liquidity_sensitivity << '\n'
            << "causal_volatility_sensitivity,"
            << causal.volatility_sensitivity << '\n'
            << "causal_reference_liquidity,"
            << causal.reference_liquidity << '\n'
            << "causal_min_adjustment,"
            << causal.min_adjustment << '\n'
            << "causal_max_adjustment,"
            << causal.max_adjustment << '\n'
            << "causal_terminal_urgency,"
            << static_cast<int>(causal.terminal_urgency) << '\n';

        metadata.close();

    } catch (...) {
        std::error_code error;

        fs::remove(directory / "monte_carlo_results.csv", error);
        fs::remove(directory / "monte_carlo_metadata.csv", error);
        fs::remove(directory, error);

        throw;
    }
}

} // namespace execution
