"""Regression tests for completion-aware optimization."""

import numpy as np
import pytest

from analyze_completion import (
    penalized_cost,
    break_even_penalty,
    pareto_mask,
)


def test_zero_penalty():
    np.testing.assert_array_equal(
        penalized_cost([5, 10], [0.2, 0.4], 0),
        [5, 10],
    )


def test_positive_penalty():
    np.testing.assert_allclose(
        penalized_cost([5, 10], [0.2, 0.4], 25),
        [10, 20],
    )


def test_invalid_penalty():
    with pytest.raises(ValueError):
        penalized_cost([5], [0.2], -1)


def test_invalid_residual():
    with pytest.raises(ValueError):
        penalized_cost([5], [1.2], 25)


def test_break_even():
    assert break_even_penalty(-2, 0.1) == pytest.approx(20)


def test_parallel_objectives():
    assert np.isnan(break_even_penalty(-2, 0))


def test_negative_crossing():
    assert np.isnan(break_even_penalty(2, 0.1))


def test_residual_objective_equivalence():
    costs = np.array([5., 7.])
    residual = np.array([0.3, 0.2])
    unavoidable = 0.1

    total = penalized_cost(costs, residual, 50)

    excess = penalized_cost(
        costs, residual - unavoidable, 50
    )

    assert total[0] - total[1] == pytest.approx(
        excess[0] - excess[1]
    )


def test_pareto_dominance():
    objectives = [
        [1, 1, 1],
        [2, 2, 2],
        [0, 3, 1],
        [1, 1, 1],
    ]

    np.testing.assert_array_equal(
        pareto_mask(objectives),
        [True, False, True, True],
    )


def test_pareto_tradeoff():
    np.testing.assert_array_equal(
        pareto_mask([[1, 2], [2, 1]]),
        [True, True],
    )


def test_pareto_invalid_values():
    with pytest.raises(ValueError):
        pareto_mask([[1, np.nan]])
