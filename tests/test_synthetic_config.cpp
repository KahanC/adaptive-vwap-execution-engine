#include "execution/synthetic_market_config.hpp"
#include "execution/volume_profile.hpp"

#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string>

using namespace execution;

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename Function>
void require_invalid(Function function) {
    bool rejected = false;

    try {
        function();
    } catch (const std::invalid_argument&) {
        rejected = true;
    }

    require(rejected, "Invalid input was accepted");
}

int main() {
    const SyntheticMarketConfig config;
    config.validate();

    std::cout << std::fixed << std::setprecision(8);

    require(
        config.trading_minutes_per_year() == 98280.0,
        "Incorrect trading calendar"
    );

    require(
        std::abs(
            config.minute_volatility() *
            std::sqrt(98280.0) - 0.25
        ) < 1e-12,
        "Volatility conversion failed"
    );

    std::cout
        << "Trading minutes/year: "
        << config.trading_minutes_per_year()
        << "\nMinute time step: "
        << config.minute_time_step()
        << "\nMinute volatility: "
        << config.minute_volatility()
        << "\nMinute volatility (bps): "
        << config.minute_volatility() * 10000.0
        << "\n\n";

    const auto profile =
        generate_intraday_volume_profile(
            config.trading_minutes_per_day,
            config.volume_seasonality_strength,
            config.volume_seasonality_exponent
        );

    require(profile.size() == 390,
            "Incorrect profile length");

    const double sum =
        std::accumulate(profile.begin(), profile.end(), 0.0);

    require(std::abs(sum - 390.0) < 1e-9,
            "Volume normalization failed");

    for (std::size_t i = 0; i < profile.size(); ++i) {
        require(
            std::abs(
                profile[i] -
                profile[profile.size() - 1 - i]
            ) < 1e-12,
            "Volume profile symmetry failed"
        );

        require(profile[i] > 0.0,
                "Nonpositive volume weight");
    }

    require(profile.front() > profile[195],
            "Missing U-shaped seasonality");

    require(profile.back() > profile[195],
            "Missing closing volume increase");

    const auto repeated =
        generate_intraday_volume_profile(390, 2.0, 2.0);

    require(profile == repeated,
            "Profile is not deterministic");

    const auto flat =
        generate_intraday_volume_profile(390, 0.0, 2.0);

    for (double weight : flat) {
        require(weight == 1.0,
                "Flat profile must have unit weights");
    }

    const auto single =
        generate_intraday_volume_profile(1);

    require(single.size() == 1 && single[0] == 1.0,
            "Single interval profile failed");

    std::cout
        << "Profile length: " << profile.size()
        << "\nProfile weight sum: " << sum
        << "\nOpening weight: " << profile.front()
        << "\nMidday weight: " << profile[195]
        << "\nClosing weight: " << profile.back()
        << "\nExpected daily volume: "
        << sum * config.average_volume_per_minute
        << "\n\n";

    std::cout
        << std::left
        << std::setw(12) << "Regime"
        << std::right
        << std::setw(12) << "Volatility"
        << std::setw(12) << "Volume"
        << std::setw(12) << "Liquidity"
        << std::setw(12) << "Spread"
        << '\n';

    std::cout << std::setprecision(2);

    for (auto regime : {
        MarketRegime::Normal,
        MarketRegime::Volatile,
        MarketRegime::Illiquid,
        MarketRegime::Stressed
    }) {
        auto regime_config = config;
        regime_config.regime = regime;
        regime_config.validate();

        const auto p = regime_parameters(regime);

        std::cout
            << std::left
            << std::setw(12) << regime_name(regime)
            << std::right
            << std::setw(12) << p.volatility_multiplier
            << std::setw(12) << p.volume_multiplier
            << std::setw(12) << p.liquidity_multiplier
            << std::setw(12) << p.spread_multiplier
            << '\n';
    }

    require_invalid([] {
        generate_intraday_volume_profile(0);
    });

    require_invalid([] {
        generate_intraday_volume_profile(390, -1.0);
    });

    require_invalid([] {
        generate_intraday_volume_profile(390, 2.0, 0.0);
    });

    require_invalid([] {
        SyntheticMarketConfig invalid;
        invalid.initial_price = 0.0;
        invalid.validate();
    });

    require_invalid([] {
        SyntheticMarketConfig invalid;
        invalid.annual_volatility = -0.1;
        invalid.validate();
    });

    require_invalid([] {
        SyntheticMarketConfig invalid;
        invalid.baseline_liquidity_fraction = 1.1;
        invalid.validate();
    });

    require_invalid([] {
        SyntheticMarketConfig invalid;
        invalid.volatility_ewma_decay = 1.0;
        invalid.validate();
    });

    require_invalid([] {
        SyntheticMarketConfig invalid;
        invalid.volume_noise =
            std::numeric_limits<double>::infinity();
        invalid.validate();
    });

    std::cout
        << "\nPASS: Configuration validation"
        << "\nPASS: Annual-to-minute volatility conversion"
        << "\nPASS: Volume normalization"
        << "\nPASS: Intraday symmetry"
        << "\nPASS: U-shaped seasonality"
        << "\nPASS: Deterministic reproducibility"
        << "\nPASS: Flat and single-interval profiles"
        << "\nPASS: Market regime configuration"
        << "\nPASS: Invalid parameter rejection"
        << "\nSynthetic market configuration smoke test passed.\n";

    return 0;
}
