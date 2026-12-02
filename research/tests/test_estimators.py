"""Regression tests for statistical research estimators."""

import numpy as np
import pandas as pd
import pytest

from scipy import stats

from estimators import (
    mean_confidence_interval,
    empirical_expected_shortfall,
    describe_distribution,
    wilson_interval,
)

from analyze_paired import build_pairs, summarize_pairs

from analyze_tail_risk import (
    upper_tail_mean_batch,
    paired_tail_bootstrap,
)


def test_mean_confidence_interval():
    values = np.array([1., 2., 3., 4., 5.])

    result = mean_confidence_interval(values)

    expected = stats.t.interval(
        0.95,
        df=4,
        loc=3,
        scale=stats.sem(values),
    )

    assert result["n"] == 5
    assert result["mean"] == 3

    np.testing.assert_allclose(
        [result["ci_lower"], result["ci_upper"]],
        expected,
    )


def test_constant_confidence_interval():
    result = mean_confidence_interval([5, 5, 5])

    assert result["std"] == 0
    assert result["ci_lower"] == 5
    assert result["ci_upper"] == 5


def test_insufficient_sample():
    with pytest.raises(ValueError):
        mean_confidence_interval([1])


def test_expected_shortfall():
    values = np.arange(1, 101)

    assert empirical_expected_shortfall(
        values, 0.95
    ) == pytest.approx(98)

    assert empirical_expected_shortfall(
        values, 0.99
    ) == pytest.approx(100)


def test_fractional_tail():
    values = [1, 2, 3, 4, 5]

    assert empirical_expected_shortfall(
        values, 0.70
    ) == pytest.approx((5 + 0.5 * 4) / 1.5)


def test_invalid_tail_confidence():
    with pytest.raises(ValueError):
        empirical_expected_shortfall([1, 2], 1)


def test_distribution_shape():
    result = describe_distribution([1, 2, 3, 4, 5])

    assert result["median"] == 3
    assert result["iqr"] == 2
    assert result["mad"] == 1
    assert result["skewness"] == pytest.approx(0)


def test_wilson_interval():
    lower, upper = wilson_interval(50, 100)

    assert lower == pytest.approx(0.4038315)
    assert upper == pytest.approx(0.5961685)


def test_wilson_boundary():
    lower, upper = wilson_interval(0, 100)

    assert lower == pytest.approx(0)
    assert 0 < upper < 0.05


def test_batch_expected_shortfall():
    rng = np.random.default_rng(42)

    samples = rng.normal(size=(10, 103))

    for level in (0.95, 0.99, 0.70):
        actual = upper_tail_mean_batch(
            samples, level
        )

        expected = [
            empirical_expected_shortfall(row, level)
            for row in samples
        ]

        np.testing.assert_allclose(
            actual,
            expected,
            atol=1e-10,
        )


def test_bootstrap_identical_strategies():
    values = np.arange(100, dtype=float)

    result = paired_tail_bootstrap(
        values,
        values,
        replications=100,
    )

    assert all(value == 0 for value in result.values())


def test_bootstrap_constant_cost_shift():
    baseline = np.arange(100, dtype=float)

    result = paired_tail_bootstrap(
        baseline + 3,
        baseline,
        replications=100,
    )

    for level in (95, 99):
        assert result[
            f"cvar_{level}_delta_ci_lower"
        ] == pytest.approx(3)

        assert result[
            f"cvar_{level}_delta_ci_upper"
        ] == pytest.approx(3)


def test_bootstrap_reproducibility():
    baseline = np.arange(100, dtype=float)
    candidate = baseline * 1.1

    first = paired_tail_bootstrap(
        candidate, baseline, replications=100
    )

    second = paired_tail_bootstrap(
        candidate, baseline, replications=100
    )

    assert first == second


def test_pairing_alignment():
    rows = []

    for seed in (1, 2, 3):
        for strategy in ("VWAP", "TWAP"):
            shift = 2 if strategy == "TWAP" else 0

            rows.append({
                "seed": seed,
                "environment": "normal",
                "side": "buy",
                "strategy": strategy,
                "implementation_shortfall_bps":
                    seed + shift,
                "completion_rate": 1.0,
                "excess_residual_quantity": 0,
                "total_implementation_shortfall":
                    100 * (seed + shift),
            })

    data = pd.DataFrame(rows).sample(
        frac=1,
        random_state=42,
    )

    paired = build_pairs(data, "TWAP")

    assert len(paired) == 3

    result = summarize_pairs(paired)

    assert result["mean"] == 2
    assert result["loss_pct"] == 100

    with pytest.raises(ValueError):
        build_pairs(data.iloc[:-1], "TWAP")
