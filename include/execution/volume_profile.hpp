#pragma once

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace execution {

inline std::vector<double> generate_intraday_volume_profile(
    int intervals,
    double strength = 2.0,
    double exponent = 2.0
) {
    if (intervals <= 0) {
        throw std::invalid_argument(
            "Volume profile requires positive intervals"
        );
    }

    if (!std::isfinite(strength) ||
        strength < 0.0 ||
        !std::isfinite(exponent) ||
        exponent <= 0.0) {
        throw std::invalid_argument(
            "Invalid volume seasonality parameters"
        );
    }

    std::vector<double> profile;
    profile.reserve(static_cast<std::size_t>(intervals));

    long double total = 0.0L;

    for (int i = 0; i < intervals; ++i) {
        const double u =
            (static_cast<double>(i) + 0.5) /
            static_cast<double>(intervals);

        const double weight =
            1.0 + strength *
            std::pow(std::abs(2.0 * u - 1.0), exponent);

        if (!std::isfinite(weight) || weight <= 0.0) {
            throw std::overflow_error(
                "Invalid generated volume weight"
            );
        }

        profile.push_back(weight);
        total += static_cast<long double>(weight);
    }

    if (!std::isfinite(total) || total <= 0.0L) {
        throw std::overflow_error(
            "Invalid aggregate volume weight"
        );
    }

    const long double mean =
        total / static_cast<long double>(intervals);

    for (auto& weight : profile) {
        weight = static_cast<double>(
            static_cast<long double>(weight) / mean
        );

        if (!std::isfinite(weight) || weight <= 0.0) {
            throw std::overflow_error(
                "Invalid normalized volume weight"
            );
        }
    }

    return profile;
}

} // namespace execution
