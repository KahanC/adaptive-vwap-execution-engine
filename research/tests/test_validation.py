import numpy as np

from analyze_validation import (
    upper_tail_mean,
    paired_bootstrap,
)


def protocol():
    return {
        "tail_confidence": 0.95,
        "statistical_confidence": 0.95,
        "bootstrap_replications": 100,
        "bootstrap_seed": 84721,
        "completion_penalty_bps": 100,
        "tail_risk_weight": 0.05,
    }


def test_integer_tail_mass():
    values = np.arange(1, 101, dtype=float)
    assert np.isclose(
        upper_tail_mean(values), 98.0
    )


def test_fractional_tail_mass():
    values = np.arange(1, 11, dtype=float)
    assert np.isclose(
        upper_tail_mean(values, 0.85),
        (10 + 0.5 * 9) / 1.5,
    )


def test_vectorized_tail():
    values = np.vstack([
        np.arange(1, 101),
        np.arange(101, 201),
    ])

    np.testing.assert_allclose(
        upper_tail_mean(values),
        [98, 198],
    )


def test_identical_strategies():
    rng = np.random.default_rng(42)
    cost = rng.normal(size=(100, 10))
    excess = np.zeros_like(cost)

    result = paired_bootstrap(
        cost, cost, excess, protocol()
    )

    for metric in [
        "cost_delta_bps",
        "excess_delta_fraction",
        "cvar95_delta_bps",
        "objective_delta",
    ]:
        assert result[metric] == 0
        assert result[metric + "_ci_lower"] == 0
        assert result[metric + "_ci_upper"] == 0
        assert result[metric + "_p_value"] == 1


def test_constant_cost_improvement():
    rng = np.random.default_rng(42)

    baseline = rng.normal(size=(100, 10))
    candidate = baseline - 2

    result = paired_bootstrap(
        candidate,
        baseline,
        np.zeros_like(baseline),
        protocol(),
    )

    assert np.isclose(result["cost_delta_bps"], -2)
    assert np.isclose(result["cvar95_delta_bps"], -2)
    assert np.isclose(result["objective_delta"], -2.1)

    assert np.isclose(
        result["objective_delta_ci_lower"], -2.1
    )

    assert np.isclose(
        result["objective_delta_ci_upper"], -2.1
    )


def test_completion_penalty():
    cost = np.ones((100, 10))
    excess = np.full_like(cost, -0.01)

    result = paired_bootstrap(
        cost, cost, excess, protocol()
    )

    assert np.isclose(
        result["objective_delta"], -1
    )


def test_bootstrap_reproducibility():
    rng = np.random.default_rng(42)

    baseline = rng.normal(size=(100, 10))
    candidate = rng.normal(size=(100, 10))
    excess = np.zeros_like(baseline)

    first = paired_bootstrap(
        candidate, baseline, excess, protocol()
    )

    second = paired_bootstrap(
        candidate, baseline, excess, protocol()
    )

    assert first == second


def test_objective_decomposition():
    rng = np.random.default_rng(42)

    baseline = rng.normal(size=(100, 10))
    candidate = rng.normal(size=(100, 10))
    excess = rng.uniform(-0.01, 0.01, (100, 10))

    result = paired_bootstrap(
        candidate, baseline, excess, protocol()
    )

    expected = (
        result["cost_delta_bps"]
        + 100 * result["excess_delta_fraction"]
        + 0.05 * result["cvar95_delta_bps"]
    )

    assert np.isclose(
        result["objective_delta"], expected
    )
