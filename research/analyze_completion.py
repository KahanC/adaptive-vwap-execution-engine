"""Completion-aware execution costs and Pareto analysis."""

import argparse
from pathlib import Path

import numpy as np
import pandas as pd

from analyze_paired import BASELINE, CANDIDATES, build_pairs
from estimators import mean_confidence_interval


PENALTIES = (
    0, 1, 5, 10, 15, 20, 25, 50,
    75, 100, 150, 200, 300, 500, 1000,
)

CAUSAL = "Causal Adaptive VWAP"


def penalized_cost(cost, residual_fraction, penalty):
    if not np.isfinite(penalty) or penalty < 0:
        raise ValueError("Invalid residual penalty")

    cost = np.asarray(cost, dtype=float)
    residual = np.asarray(residual_fraction, dtype=float)

    if cost.shape != residual.shape:
        raise ValueError("Incompatible cost and residual arrays")

    if not (
        np.isfinite(cost).all()
        and np.isfinite(residual).all()
    ):
        raise ValueError("Nonfinite objective inputs")

    if np.any((residual < 0) | (residual > 1)):
        raise ValueError("Invalid residual fraction")

    return cost + penalty * residual


def break_even_penalty(cost_delta, residual_delta):
    """Nonnegative crossing of two linear objectives."""

    if abs(residual_delta) < 1e-12:
        return np.nan

    crossing = -cost_delta / residual_delta

    return float(crossing) if crossing >= 0 else np.nan


def pareto_mask(objectives):
    """Return non-dominated rows for minimization objectives."""

    values = np.asarray(objectives, dtype=float)

    if values.ndim != 2 or values.shape[1] == 0:
        raise ValueError("Invalid objective matrix")

    if not np.isfinite(values).all():
        raise ValueError("Nonfinite Pareto objectives")

    efficient = np.ones(len(values), dtype=bool)

    for i, point in enumerate(values):
        dominates = (
            np.all(values <= point, axis=1)
            & np.any(values < point, axis=1)
        )

        efficient[i] = not dominates.any()

    return efficient


def completion_summary(data):
    rows = []

    for keys, group in data.groupby(
        ["environment", "side", "strategy"],
        observed=True,
        sort=True,
    ):
        environment, side, strategy = keys

        feasible = group["full_completion_feasible"]

        rows.append({
            "environment": environment,
            "side": side,
            "strategy": strategy,
            "n": len(group),
            "mean_completion_pct":
                group["completion_rate"].mean() * 100,
            "mean_feasible_completion_pct":
                group["maximum_feasible_completion"].mean() * 100,
            "mean_feasible_fill_efficiency_pct":
                group["feasible_fill_efficiency"].mean() * 100,
            "full_completion_pct":
                group["full_completion"].mean() * 100,
            "full_completion_feasible_pct":
                feasible.mean() * 100,
            "conditional_full_completion_pct":
                group.loc[feasible, "full_completion"].mean() * 100
                if feasible.any() else np.nan,
            "mean_residual":
                group["remaining_quantity"].mean(),
            "mean_minimum_residual":
                group["minimum_residual_quantity"].mean(),
            "mean_excess_residual":
                group["excess_residual_quantity"].mean(),
            "maximum_feasible_fill_achieved_pct":
                group["maximum_feasible_fill_achieved"].mean() * 100,
        })

    return pd.DataFrame(rows)


def build_completion_pairs(data, candidate):
    paired = build_pairs(data, candidate)

    quantity = data[
        ["seed", "environment", "side", "parent_quantity"]
    ].drop_duplicates()

    paired = paired.merge(
        quantity,
        on=["seed", "environment", "side"],
        validate="one_to_one",
    )

    paired["cost_delta"] = paired[
        "delta_implementation_shortfall_bps"
    ]

    paired["residual_delta"] = (
        -paired["delta_completion_rate"]
    )

    excess_delta = (
        paired["delta_excess_residual_quantity"]
        / paired["parent_quantity"]
    )

    np.testing.assert_allclose(
        paired["residual_delta"],
        excess_delta,
        atol=1e-12,
        rtol=1e-10,
    )

    return paired


def summarize_sensitivity(group, labels):
    cost = group["cost_delta"].to_numpy(dtype=float)
    residual = group["residual_delta"].to_numpy(dtype=float)

    rows = []

    for penalty in PENALTIES:
        difference = cost + penalty * residual

        summary = mean_confidence_interval(difference)

        summary.update(labels)

        summary.update({
            "penalty_bps": penalty,
            "mean_unpenalized_cost_delta_bps": cost.mean(),
            "mean_residual_delta_pp": residual.mean() * 100,
            "win_pct": np.mean(difference < -1e-9) * 100,
            "loss_pct": np.mean(difference > 1e-9) * 100,
            "tie_pct": np.mean(
                np.abs(difference) <= 1e-9
            ) * 100,
        })

        rows.append(summary)

    crossing = {
        **labels,
        "mean_cost_delta_bps": cost.mean(),
        "mean_residual_delta_fraction": residual.mean(),
        "break_even_penalty_bps": break_even_penalty(
            cost.mean(), residual.mean()
        ),
    }

    return rows, crossing


def analyze_sensitivity(data):
    stratified = []
    balanced = []
    crossings = []

    for candidate in CANDIDATES:
        paired = build_completion_pairs(data, candidate)

        for (environment, side), group in paired.groupby(
            ["environment", "side"],
            observed=True,
            sort=True,
        ):
            if group["seed"].duplicated().any():
                raise ValueError("Duplicate stratified seeds")

            rows, crossing = summarize_sensitivity(
                group,
                {
                    "candidate": candidate,
                    "baseline": BASELINE,
                    "environment": environment,
                    "side": side,
                },
            )

            stratified.extend(rows)
            crossings.append(crossing)

        if not paired.groupby("seed").size().eq(10).all():
            raise ValueError("Incomplete seed clusters")

        clustered = (
            paired.groupby("seed")[
                ["cost_delta", "residual_delta"]
            ]
            .mean()
            .reset_index()
        )

        rows, crossing = summarize_sensitivity(
            clustered,
            {
                "candidate": candidate,
                "baseline": BASELINE,
                "environment": "equal_weight",
                "side": "balanced",
            },
        )

        balanced.extend(rows)
        crossings.append(crossing)

    return (
        pd.DataFrame(stratified),
        pd.DataFrame(balanced),
        pd.DataFrame(crossings),
    )


def strategy_objectives(data, tail):
    balanced = (
        data.groupby(
            ["seed", "strategy"],
            observed=True,
        )
        .agg(
            cost=("implementation_shortfall_bps", "mean"),
            residual=("residual_fraction", "mean"),
            excess=("excess_residual_fraction", "mean"),
        )
        .reset_index()
    )

    objectives = (
        balanced.groupby("strategy", observed=True)[
            ["cost", "residual", "excess"]
        ]
        .mean()
        .reset_index()
    )

    # Average conditional CVaR across the ten strata.
    # This is NOT the CVaR of a pooled cost distribution.
    tail_average = (
        tail.groupby("strategy")["cvar_95"]
        .mean()
        .rename("mean_stratified_cvar_95")
        .reset_index()
    )

    objectives = objectives.merge(
        tail_average,
        on="strategy",
        validate="one_to_one",
    )

    columns = [
        "cost",
        "excess",
        "mean_stratified_cvar_95",
    ]

    objectives["uses_future_information"] = (
        objectives["strategy"] == "Offline Adaptive VWAP"
    )

    objectives["pareto_all_strategies"] = pareto_mask(
        objectives[columns]
    )

    deployable = ~objectives["uses_future_information"]

    objectives["pareto_deployable"] = False

    objectives.loc[deployable, "pareto_deployable"] = (
        pareto_mask(objectives.loc[deployable, columns])
    )

    scores = []

    for row in objectives.itertuples(index=False):
        for penalty in PENALTIES:
            scores.append({
                "strategy": row.strategy,
                "uses_future_information":
                    row.uses_future_information,
                "penalty_bps": penalty,
                "total_residual_objective":
                    row.cost + penalty * row.residual,
                "excess_residual_objective":
                    row.cost + penalty * row.excess,
            })

    scores = pd.DataFrame(scores)

    scores["deployable_rank"] = np.nan

    mask = ~scores["uses_future_information"]

    scores.loc[mask, "deployable_rank"] = (
        scores.loc[mask]
        .groupby("penalty_bps")["excess_residual_objective"]
        .rank(method="min")
    )

    return objectives, scores


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()

    data = pd.read_parquet(
        args.directory / "research_dataset.parquet"
    )

    tail = pd.read_csv(
        args.directory / "tail_risk_summary.csv"
    )

    completion = completion_summary(data)

    stratified, balanced, crossings = analyze_sensitivity(data)

    objectives, scores = strategy_objectives(data, tail)

    expected_seeds = data["seed"].nunique()

    assert len(completion) == 40
    assert len(stratified) == 450
    assert len(balanced) == 45
    assert len(crossings) == 33
    assert len(objectives) == 4
    assert len(scores) == 60

    for frame in (stratified, balanced):
        assert frame["n"].eq(expected_seeds).all()

        np.testing.assert_allclose(
            frame["win_pct"]
            + frame["loss_pct"]
            + frame["tie_pct"],
            100,
        )

    np.testing.assert_allclose(
        completion["mean_minimum_residual"]
        + completion["mean_excess_residual"],
        completion["mean_residual"],
    )

    outputs = {
        "completion_summary.csv": completion,
        "penalty_sensitivity_stratified.csv": stratified,
        "penalty_sensitivity_seed_balanced.csv": balanced,
        "break_even_penalties.csv": crossings,
        "strategy_objectives.csv": objectives,
        "penalized_strategy_scores.csv": scores,
    }

    for filename, frame in outputs.items():
        frame.to_csv(
            args.directory / filename,
            index=False,
        )

    print("PASS: Feasible completion decomposition")
    print("PASS: Total and excess residual pairing equivalence")
    print("PASS: 450 stratified penalty comparisons")
    print("PASS: 45 seed-balanced penalty comparisons")
    print("PASS: 33 break-even penalty calculations")
    print("PASS: Three-objective Pareto classification")

    causal = balanced[balanced["candidate"] == CAUSAL]

    print("\n===== CAUSAL PENALTY SENSITIVITY =====")

    print(
        causal[
            [
                "penalty_bps",
                "mean",
                "ci_lower",
                "ci_upper",
                "win_pct",
            ]
        ].to_string(
            index=False,
            float_format=lambda x: f"{x:.6f}",
        )
    )

    print("\n===== CAUSAL BREAK-EVEN PENALTIES =====")

    print(
        crossings[
            crossings["candidate"] == CAUSAL
        ][
            [
                "environment",
                "side",
                "mean_cost_delta_bps",
                "mean_residual_delta_fraction",
                "break_even_penalty_bps",
            ]
        ].to_string(
            index=False,
            float_format=lambda x: f"{x:.6f}",
        )
    )

    print("\n===== STRATEGY OBJECTIVES AND PARETO STATUS =====")

    print(
        objectives.to_string(
            index=False,
            float_format=lambda x: f"{x:.6f}",
        )
    )

    print("\nPASS: Completion-aware research completed")


if __name__ == "__main__":
    main()
