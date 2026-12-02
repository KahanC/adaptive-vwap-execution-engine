#pragma once

#include <cmath>
#include <cstddef>
#include <stdexcept>

namespace execution {

class EWMAVolatility {
public:
    EWMAVolatility(
        double initial_volatility,
        double decay = 0.94
    )
        : decay_(decay),
          variance_(0.0) {

        if (!std::isfinite(initial_volatility) ||
            initial_volatility < 0.0 ||
            !std::isfinite(decay_) ||
            decay_ < 0.0 ||
            decay_ >= 1.0) {
            throw std::invalid_argument(
                "Invalid EWMA configuration"
            );
        }

        variance_ =
            initial_volatility * initial_volatility;

        if (!std::isfinite(variance_)) {
            throw std::overflow_error(
                "Invalid initial EWMA variance"
            );
        }
    }

    double variance() const {
        return variance_;
    }

    double volatility() const {
        return std::sqrt(variance_);
    }

    double decay() const {
        return decay_;
    }

    std::size_t observations() const {
        return observations_;
    }

    void update(double realized_log_return) {
        if (!std::isfinite(realized_log_return)) {
            throw std::invalid_argument(
                "Invalid realized log return"
            );
        }

        const double next_variance =
            decay_ * variance_ +
            (1.0 - decay_) *
            realized_log_return *
            realized_log_return;

        if (!std::isfinite(next_variance) ||
            next_variance < 0.0) {
            throw std::overflow_error(
                "Invalid updated EWMA variance"
            );
        }

        variance_ = next_variance;
        ++observations_;
    }

private:
    double decay_;
    double variance_;
    std::size_t observations_ = 0;
};

} // namespace execution
