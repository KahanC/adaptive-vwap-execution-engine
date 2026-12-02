"""Statistical estimators for execution research."""

import numpy as np
from scipy import stats


def finite_sample(values):
    sample = np.asarray(values, dtype=np.float64)
    sample = sample[np.isfinite(sample)]

    if sample.size < 2:
        raise ValueError("At least two finite observations required")

    return sample


def mean_confidence_interval(values, confidence=0.95):
    sample = finite_sample(values)

    n = sample.size
    mean = float(np.mean(sample))
    std = float(np.std(sample, ddof=1))
    se = std / np.sqrt(n)

    critical = stats.t.ppf(
        (1 + confidence) / 2,
        df=n - 1,
    )

    return {
        "n": int(n),
        "mean": mean,
        "std": std,
        "standard_error": float(se),
        "ci_lower": float(mean - critical * se),
        "ci_upper": float(mean + critical * se),
    }


def empirical_expected_shortfall(values, confidence):
    """Average upper-tail cost using fractional boundary weights."""

    if not 0 < confidence < 1:
        raise ValueError("Confidence must lie between zero and one")

    sample = np.sort(finite_sample(values))[::-1]

    tail_size = (1 - confidence) * sample.size

    whole = int(np.floor(tail_size))
    fraction = tail_size - whole

    tail_sum = np.sum(sample[:whole])

    if fraction > 0:
        tail_sum += fraction * sample[whole]

    return float(tail_sum / tail_size)


def describe_distribution(values):
    sample = finite_sample(values)

    result = mean_confidence_interval(sample)

    q01, q05, q25, q50, q75, q95, q99 = np.quantile(
        sample,
        [0.01, 0.05, 0.25, 0.50, 0.75, 0.95, 0.99],
    )

    constant = np.all(sample == sample[0])

    result.update({
        "minimum": float(np.min(sample)),
        "maximum": float(np.max(sample)),
        "median": float(q50),
        "q01": float(q01),
        "q05": float(q05),
        "q25": float(q25),
        "q75": float(q75),
        "iqr": float(q75 - q25),
        "mad": float(np.median(np.abs(sample - q50))),
        "skewness": (
            np.nan if constant or sample.size < 3
            else float(stats.skew(sample, bias=False))
        ),
        "excess_kurtosis": (
            np.nan if constant or sample.size < 4
            else float(stats.kurtosis(sample, bias=False))
        ),
        "var_95": float(q95),
        "var_99": float(q99),
        "cvar_95": empirical_expected_shortfall(sample, 0.95),
        "cvar_99": empirical_expected_shortfall(sample, 0.99),
    })

    return result


def wilson_interval(successes, observations, confidence=0.95):
    if observations <= 0:
        return np.nan, np.nan

    if not 0 <= successes <= observations:
        raise ValueError("Invalid binomial counts")

    p = successes / observations
    z = stats.norm.ppf((1 + confidence) / 2)

    denominator = 1 + z**2 / observations

    center = (
        p + z**2 / (2 * observations)
    ) / denominator

    margin = (
        z * np.sqrt(
            p * (1 - p) / observations
            + z**2 / (4 * observations**2)
        )
    ) / denominator

    return (
        max(0.0, float(center - margin)),
        min(1.0, float(center + margin)),
    )
