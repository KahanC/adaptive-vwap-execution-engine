#include "execution/experiment_config.hpp"
#include "execution/frozen_shortlist.hpp"
#include "execution/monte_carlo.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#define WEB_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define WEB_EXPORT
#endif

using namespace execution;

namespace {

constexpr int schema_version = 1;

ResearchEnvironment select_environment(int id) {
    switch (id) {
        case 0: return ResearchEnvironment::Normal;
        case 1: return ResearchEnvironment::Volatile;
        case 2: return ResearchEnvironment::Illiquid;
        case 3: return ResearchEnvironment::Stressed;
        case 4: return ResearchEnvironment::DynamicStress;
        default:
            throw std::invalid_argument(
                "Invalid market environment"
            );
    }
}

std::string quote_json(const std::string& value) {
    std::ostringstream out;
    out << '"';

    for (const char raw : value) {
        const auto c = static_cast<unsigned char>(raw);
        switch (c) {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (c < 32) {
                    out << "\\u"
                        << std::hex
                        << std::setw(4)
                        << std::setfill('0')
                        << static_cast<int>(c)
                        << std::dec;
                } else {
                    out << static_cast<char>(c);
                }
        }
    }

    out << '"';
    return out.str();
}

void write_optional(
    std::ostream& out,
    const std::optional<double>& value
) {
    if (value.has_value()) {
        if (!std::isfinite(*value)) {
            throw std::runtime_error(
                "Non-finite optional metric"
            );
        }

        out << *value;
    } else {
        out << "null";
    }
}

void write_metrics(
    std::ostream& out,
    const BenchmarkMetrics& m,
    std::int64_t feasible_quantity
) {
    out
        << "{\"parent_quantity\":" << m.parent_quantity
        << ",\"filled_quantity\":" << m.filled_quantity
        << ",\"remaining_quantity\":" << m.remaining_quantity
        << ",\"completion_rate\":" << m.completion_rate
        << ",\"feasible_quantity\":" << feasible_quantity
        << ",\"avoidable_residual\":"
        << feasible_quantity - m.filled_quantity
        << ",\"average_execution_price\":";

    write_optional(out, m.average_execution_price);

    out << ",\"arrival_slippage_bps\":";
    write_optional(out, m.arrival_slippage_bps);

    out << ",\"vwap_slippage_bps\":";
    write_optional(out, m.vwap_slippage_bps);

    out
        << ",\"total_notional\":" << m.total_notional
        << ",\"total_fees\":" << m.total_fees
        << ",\"executed_shortfall\":" << m.executed_shortfall
        << ",\"residual_opportunity_cost\":"
        << m.residual_opportunity_cost
        << ",\"total_implementation_shortfall\":"
        << m.total_implementation_shortfall
        << ",\"implementation_shortfall_bps\":"
        << m.implementation_shortfall_bps
        << '}';
}

int interval_capacity(
    const MarketSnapshot& market,
    const ExecutionConstraints& constraints
) {
    return std::min(
        market.available_liquidity,
        static_cast<int>(std::floor(
            constraints.max_participation_rate *
            static_cast<double>(market.traded_volume)
        ))
    );
}

void write_strategy(
    std::ostream& out,
    const std::string& id,
    const std::string& name,
    bool uses_future_information,
    const BenchmarkScenario& scenario,
    const BenchmarkPrices& prices,
    const ExecutionConstraints& constraints,
    const std::vector<ExecutionFill>& fills,
    const std::vector<CausalExecutionRecord>& decisions
) {
    std::map<int, std::int64_t> quantities;
    std::map<int, double> notionals;
    std::map<int, double> fees;
    std::map<int, CausalExecutionRecord> requests;

    for (const auto& fill : fills) {
        quantities[fill.minute] += fill.quantity;
        notionals[fill.minute] += fill.notional();
        fees[fill.minute] += fill.total_fees();
    }

    for (const auto& decision : decisions) {
        if (!requests.emplace(
                decision.minute, decision
            ).second) {
            throw std::runtime_error(
                "Duplicate causal decision"
            );
        }
    }

    std::int64_t cumulative_capacity = 0;

    for (const auto& interval : scenario.intervals) {
        cumulative_capacity += interval_capacity(
            interval.realized, constraints
        );
    }

    const auto feasible = std::min(
        static_cast<std::int64_t>(
            scenario.parent.quantity
        ),
        cumulative_capacity
    );

    const auto metrics = calculate_benchmark_metrics(
        scenario.parent, fills, prices
    );

    out
        << "{\"id\":" << quote_json(id)
        << ",\"name\":" << quote_json(name)
        << ",\"uses_future_information\":"
        << (uses_future_information ? "true" : "false")
        << ",\"metrics\":";

    write_metrics(out, metrics, feasible);

    out << ",\"trajectory\":[";

    std::int64_t cumulative = 0;
    std::int64_t capacity_to_date = 0;
    double cumulative_notional = 0.0;
    double cumulative_fees = 0.0;

    bool first = true;

    for (const auto& interval : scenario.intervals) {
        const auto& market = interval.realized;
        const int minute = market.minute;

        const int capacity =
            interval_capacity(market, constraints);

        const auto filled = quantities[minute];

        const auto remaining_before =
            scenario.parent.quantity - cumulative;

        if (filled < 0 ||
            filled > capacity ||
            filled > remaining_before) {
            throw std::runtime_error(
                "Execution capacity invariant violated"
            );
        }

        cumulative += filled;
        capacity_to_date += capacity;
        cumulative_notional += notionals[minute];
        cumulative_fees += fees[minute];

        const auto remaining =
            scenario.parent.quantity - cumulative;

        const auto feasible_to_date = std::min(
            static_cast<std::int64_t>(
                scenario.parent.quantity
            ),
            capacity_to_date
        );

        if (!first) out << ',';
        first = false;

        out
            << "{\"minute\":" << minute
            << ",\"capacity\":" << capacity
            << ",\"filled_quantity\":" << filled
            << ",\"cumulative_filled\":" << cumulative
            << ",\"remaining_quantity\":" << remaining
            << ",\"feasible_cumulative_fill\":"
            << feasible_to_date
            << ",\"avoidable_residual_to_date\":"
            << feasible_to_date - cumulative
            << ",\"cumulative_notional\":"
            << cumulative_notional
            << ",\"cumulative_fees\":"
            << cumulative_fees
            << ",\"requested_quantity\":";

        const auto decision = requests.find(minute);

        if (decision != requests.end()) {
            const auto& d = decision->second;

            if (d.remaining_before != remaining_before ||
                d.remaining_after != remaining ||
                d.filled_quantity != filled ||
                d.available_capacity != capacity ||
                d.requested_quantity < filled ||
                d.requested_quantity > remaining_before) {
                throw std::runtime_error(
                    "Causal decision reconciliation failed"
                );
            }

            out << d.requested_quantity;
        } else {
            out << "null";
        }

        out << ",\"average_fill_price\":";

        if (filled > 0) {
            out << notionals[minute] /
                static_cast<double>(filled);
        } else {
            out << "null";
        }

        out << '}';
    }

    if (cumulative != metrics.filled_quantity ||
        cumulative > feasible) {
        throw std::runtime_error(
            "Terminal execution reconciliation failed"
        );
    }

    out << "]}";
}

std::string run_simulation(
    int environment_id,
    std::uint32_t seed,
    int quantity,
    int side,
    double participation,
    int start_minute,
    int end_minute,
    int adaptive_id
) {
    if (quantity < 1000 || quantity > 250000 ||
        (side != 0 && side != 1) ||
        !std::isfinite(participation) ||
        participation < 0.01 ||
        participation > 1.0 ||
        start_minute < 0 ||
        end_minute > 390 ||
        start_minute >= end_minute) {
        throw std::invalid_argument(
            "Invalid simulation parameters"
        );
    }

    const auto environment =
        select_environment(environment_id);

    auto config = configure_environment(
        ExperimentConfig{}, environment, seed
    );

    config.parent.quantity = quantity;
    config.parent.side =
        side == 0 ? Side::Buy : Side::Sell;

    config.parent.start_minute = start_minute;
    config.parent.end_minute = end_minute;

    config.benchmark.execution_constraints
        .max_participation_rate = participation;

    config.validate();

    const auto frozen = frozen_causal_configurations();

    const auto selected = std::find_if(
        frozen.begin(), frozen.end(),
        [adaptive_id](const auto& entry) {
            return entry.first == adaptive_id;
        }
    );

    if (selected == frozen.end()) {
        throw std::invalid_argument(
            "Unknown frozen configuration"
        );
    }

    const auto path = generate_synthetic_market(
        config.market, config.make_events()
    );

    const auto scenario =
        make_synthetic_benchmark_scenario(
            config.parent, path
        );

    const auto baseline = run_benchmark(
        scenario, config.benchmark
    );

    const auto& constraints =
        config.benchmark.execution_constraints;

    const auto adaptive = simulate_causal_execution(
        scenario.parent,
        scenario.historical_volume_profile,
        scenario.intervals,
        selected->second,
        constraints
    );

    if (adaptive.decisions.size() !=
        scenario.intervals.size()) {
        throw std::runtime_error(
            "Incomplete adaptive decision history"
        );
    }

    std::ostringstream out;

    out.imbue(std::locale::classic());
    out << std::setprecision(
        std::numeric_limits<double>::max_digits10
    );

    out
        << "{\"ok\":true"
        << ",\"schema_version\":" << schema_version
        << ",\"shortlist_sha256\":"
        << quote_json(frozen_shortlist_sha256)
        << ",\"inputs\":{"
        << "\"environment\":"
        << quote_json(environment_name(environment))
        << ",\"seed\":" << seed
        << ",\"quantity\":" << quantity
        << ",\"side\":"
        << quote_json(side == 0 ? "buy" : "sell")
        << ",\"participation\":" << participation
        << ",\"start_minute\":" << start_minute
        << ",\"end_minute\":" << end_minute
        << ",\"adaptive_id\":" << adaptive_id
        << ",\"fee_per_share\":"
        << constraints.fee_per_share
        << ",\"market_impact_coefficient\":"
        << constraints.market_impact.coefficient
        << '}';

    out
        << ",\"prices\":{\"arrival\":"
        << baseline.prices.arrival_price
        << ",\"terminal\":"
        << baseline.prices.terminal_price
        << ",\"market_vwap_proxy\":";

    write_optional(out, baseline.prices.market_vwap);

    out << "},\"market\":[";

    for (std::size_t i = 0;
         i < path.intervals.size(); ++i) {
        if (i > 0) out << ',';

        const auto& d = path.intervals[i].decision;
        const auto& r = path.intervals[i].realized;
        const auto& record = path.records.at(i);

        out
            << "{\"minute\":" << d.minute
            << ",\"decision_midpoint\":" << d.mid_price()
            << ",\"realized_midpoint\":" << r.mid_price()
            << ",\"observable_liquidity\":"
            << d.observable_liquidity
            << ",\"available_liquidity\":"
            << r.available_liquidity
            << ",\"traded_volume\":" << r.traded_volume
            << ",\"trailing_volatility\":"
            << d.trailing_volatility
            << ",\"spread_bps\":"
            << r.spread() / r.mid_price() * 10000.0
            << ",\"historical_volume_weight\":"
            << record.historical_volume_weight
            << ",\"regime\":"
            << quote_json(regime_name(record.realized_regime))
            << ",\"liquidity_shock_multiplier\":"
            << record.liquidity_shock_multiplier
            << '}';
    }

    out << "],\"strategies\":[";

    bool first = true;

    for (const auto& entry : baseline.strategies) {
        if (!first) out << ',';
        first = false;

        std::string id;

        switch (entry.strategy) {
            case BenchmarkStrategy::TWAP:
                id = "twap"; break;
            case BenchmarkStrategy::VWAP:
                id = "vwap"; break;
            case BenchmarkStrategy::OfflineAdaptiveVWAP:
                id = "offline"; break;
            case BenchmarkStrategy::CausalAdaptiveVWAP:
                id = "causal_original"; break;
        }

        write_strategy(
            out,
            id,
            strategy_name(entry.strategy),
            entry.uses_future_information,
            scenario,
            baseline.prices,
            constraints,
            entry.fills,
            entry.causal_decisions
        );
    }

    out << ',';

    write_strategy(
        out,
        "adaptive_selected",
        "Causal VWAP (" +
            std::to_string(adaptive_id) + ")",
        false,
        scenario,
        baseline.prices,
        constraints,
        adaptive.fills,
        adaptive.decisions
    );

    out << "]}";

    return out.str();
}

} // namespace

extern "C" {

WEB_EXPORT
const char* simulate_execution(
    int environment_id,
    std::uint32_t seed,
    int quantity,
    int side,
    double participation,
    int start_minute,
    int end_minute,
    int adaptive_id
) {
    static std::string response;

    try {
        response = run_simulation(
            environment_id,
            seed,
            quantity,
            side,
            participation,
            start_minute,
            end_minute,
            adaptive_id
        );
    } catch (const std::exception& error) {
        response =
            "{\"ok\":false,\"error\":" +
            quote_json(error.what()) + "}";
    } catch (...) {
        response =
            "{\"ok\":false,\"error\":"
            "\"Unknown simulation failure\"}";
    }

    return response.c_str();
}

} // extern "C"

#ifndef __EMSCRIPTEN__

int main(int argc, char* argv[]) {
    try {
        if (argc != 9) {
            std::cerr
                << "Usage: simulation_bridge "
                << "environment seed quantity side "
                << "participation start end adaptive_id\n";
            return 1;
        }

        const auto result = simulate_execution(
            parse_experiment_integer<int>(argv[1]),
            parse_experiment_integer<std::uint32_t>(argv[2]),
            parse_experiment_integer<int>(argv[3]),
            parse_experiment_integer<int>(argv[4]),
            parse_experiment_double(argv[5]),
            parse_experiment_integer<int>(argv[6]),
            parse_experiment_integer<int>(argv[7]),
            parse_experiment_integer<int>(argv[8])
        );

        std::cout << result << '\n';
        return 0;

    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#endif
