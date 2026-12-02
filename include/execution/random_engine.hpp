#pragma once

#include <cmath>
#include <cstdint>
#include <random>
#include <stdexcept>

namespace execution {

class RandomEngine {
public:
    explicit RandomEngine(std::uint64_t seed)
        : engine_(seed) {}

    double standard_normal() {
        return normal_(engine_);
    }

    double mean_one_lognormal(double sigma) {
        if (!std::isfinite(sigma) || sigma < 0.0) {
            throw std::invalid_argument(
                "Invalid lognormal noise parameter"
            );
        }

        const double z = standard_normal();

        if (sigma == 0.0) {
            return 1.0;
        }

        const double value = std::exp(
            sigma * z - 0.5 * sigma * sigma
        );

        if (!std::isfinite(value) || value <= 0.0) {
            throw std::overflow_error(
                "Invalid lognormal innovation"
            );
        }

        return value;
    }

private:
    std::mt19937_64 engine_;

    std::normal_distribution<double> normal_{
        0.0, 1.0
    };
};

} // namespace execution
