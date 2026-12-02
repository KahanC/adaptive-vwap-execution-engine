#pragma once

#include "execution/benchmark.hpp"
#include "execution/synthetic_market_config.hpp"
#include "execution/volume_profile.hpp"
#include "execution/random_engine.hpp"
#include "execution/price_dynamics.hpp"
#include "execution/ewma_volatility.hpp"
#include "execution/market_microstructure.hpp"
#include "execution/market_events.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace execution {

struct SyntheticMarketRecord {
    int minute;
    MarketRegime realized_regime;
    double historical_volume_weight;
    double realized_log_return;
    double liquidity_shock_multiplier;
    double latent_minute_volatility;
};

struct SyntheticMarketPath {
    std::uint64_t seed = 0;

    std::vector<double> historical_volume_profile;

    std::vector<CausalMarketInterval> intervals;

    std::vector<SyntheticMarketRecord> records;
};

inline SyntheticMarketPath generate_synthetic_market(
    const SyntheticMarketConfig& config = {},
    const MarketEventSchedule& events = {}
) {
    config.validate();

    const int session_minutes =
        config.trading_minutes_per_day;

    events.validate(session_minutes);

    SyntheticMarketPath path;

    path.seed = config.seed;

    path.historical_volume_profile =
        generate_intraday_volume_profile(
            session_minutes,
            config.volume_seasonality_strength,
            config.volume_seasonality_exponent
        );

    path.intervals.reserve(
        static_cast<std::size_t>(session_minutes)
    );

    path.records.reserve(
        static_cast<std::size_t>(session_minutes)
    );

    RandomEngine random(config.seed);

    double midpoint = config.initial_price;

    const auto initial_regime =
        regime_parameters(config.regime);

    EWMAVolatility estimator(
        config.minute_volatility() *
            initial_regime.volatility_multiplier,
        config.volatility_ewma_decay
    );

    // Initial observable liquidity is a model-based
    // estimate, not a realized future observation.

    const double initial_expected_volume =
        expected_trading_volume(
            path.historical_volume_profile.front(),
            config
        );

    int observable_liquidity =
        checked_share_quantity(
            initial_expected_volume *
            config.baseline_liquidity_fraction *
            initial_regime.liquidity_multiplier
        );

    auto observable_quotes =
        construct_market_quotes(
            midpoint,
            calculate_dynamic_spread_bps(
                estimator.volatility(),
                observable_liquidity,
                config
            )
        );

    for (int minute = 0;
         minute < session_minutes;
         ++minute) {

        const auto index =
            static_cast<std::size_t>(minute);

        const double volume_weight =
            path.historical_volume_profile[index];

        // 1. Freeze the observable information set
        // before applying current-interval events.

        const DecisionMarketSnapshot decision{
            minute,
            observable_quotes.bid,
            observable_quotes.ask,
            observable_liquidity,
            estimator.volatility()
        };

        decision.validate();

        // 2. Apply current-interval latent conditions.

        auto current_config = config;

        current_config.regime =
            events.regime_at(
                minute,
                config.regime
            );

        const double liquidity_shock =
            events.liquidity_multiplier_at(minute);

        // 3. Realize the stochastic price transition.

        const auto transition =
            simulate_price_step(
                midpoint,
                current_config,
                random
            );

        // 4. Realize market microstructure.

        const auto microstructure =
            simulate_microstructure(
                transition.next_price,
                transition.interval_volatility,
                volume_weight,
                current_config,
                random,
                liquidity_shock
            );

        const MarketSnapshot realized{
            minute,
            microstructure.quotes.bid,
            microstructure.quotes.ask,
            microstructure.traded_volume,
            microstructure.available_liquidity,
            transition.interval_volatility
        };

        const CausalMarketInterval interval{
            decision,
            realized
        };

        interval.validate();

        path.intervals.push_back(interval);

        path.records.push_back({
            minute,
            current_config.regime,
            volume_weight,
            transition.log_return,
            liquidity_shock,
            transition.interval_volatility
        });

        // 5. Update observable state only after
        // the current interval has been realized.

        estimator.update(transition.log_return);

        midpoint = transition.next_price;

        observable_liquidity =
            microstructure.available_liquidity;

        observable_quotes =
            microstructure.quotes;
    }

    return path;
}

inline BenchmarkScenario make_synthetic_benchmark_scenario(
    const ParentOrder& parent,
    const SyntheticMarketPath& path
) {
    parent.validate();

    if (path.intervals.empty() ||
        path.intervals.size() !=
            path.historical_volume_profile.size() ||
        path.intervals.size() != path.records.size()) {
        throw std::invalid_argument(
            "Invalid synthetic market path"
        );
    }

    if (static_cast<std::size_t>(parent.end_minute) >
        path.intervals.size()) {
        throw std::invalid_argument(
            "Execution window exceeds market session"
        );
    }

    const int duration =
        parent.end_minute - parent.start_minute;

    if (parent.quantity < duration) {
        throw std::invalid_argument(
            "Parent quantity must cover benchmark grid"
        );
    }

    BenchmarkScenario scenario;

    scenario.parent = parent;

    scenario.intervals.reserve(
        static_cast<std::size_t>(duration)
    );

    scenario.historical_volume_profile.reserve(
        static_cast<std::size_t>(duration)
    );

    for (int minute = parent.start_minute;
         minute < parent.end_minute;
         ++minute) {

        const auto index =
            static_cast<std::size_t>(minute);

        const auto& interval =
            path.intervals[index];

        if (interval.decision.minute != minute ||
            interval.realized.minute != minute ||
            path.records[index].minute != minute) {
            throw std::invalid_argument(
                "Synthetic market timestamp mismatch"
            );
        }

        scenario.intervals.push_back(interval);

        scenario.historical_volume_profile.push_back(
            path.historical_volume_profile[index]
        );
    }

    scenario.validate();

    return scenario;
}

} // namespace execution
