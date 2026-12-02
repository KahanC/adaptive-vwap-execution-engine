"""Paired statistical inference for execution strategy research."""

import argparse
from pathlib import Path

import numpy as np
import pandas as pd
from scipy import stats
from statsmodels.stats.multitest import multipletests

from estimators import mean_confidence_interval


BASELINE = "VWAP"

CANDIDATES = [
    "TWAP",
    "Offline Adaptive VWAP",
    "Causal Adaptive VWAP",
]

METRICS = [
    "implementation_shortfall_bps",
    "completion_rate",
    "excess_residual_quantity",
    "total_implementation_shortfall",
]

KEYS = ["seed", "environment", "side"]


def build_pairs(data, candidate):
    baseline = data.loc[
        data["strategy"] == BASELINE,
        KEYS + METRICS,
    ]

    alternative = data.loc[
        data["strategy"] == candidate,
        KEYS + METRICS,
    ]

    paired = alternative.merge(
        baseline,
        on=KEYS,
        suffixes=("_candidate", "_baseline"),
        how="outer",
        validate="one_to_one",
        indicator=True,
    )

    if not paired["_merge"].eq("both").all():
        raise ValueError("Incomplete strategy pairing")

    paired = paired.drop(columns="_merge")

    for metric in METRICS:
        paired[f"delta_{metric}"] = (
            paired[f"{metric}_candidate"]
            - paired[f"{metric}_baseline"]
        )

    return paired


def summarize_pairs(group):
    differences = group[
        "delta_implementation_shortfall_bps"
    ].to_numpy(dtype=float)

    if not np.isfinite(differences).all():
        raise ValueError("Nonfinite paired differences")

    summary = mean_confidence_interval(differences)

    std = summary["std"]
    mean = summary["mean"]

    if std == 0:
        t_statistic = (
            0.0 if mean == 0
            else np.copysign(np.inf, mean)
        )

        p_value = 1.0 if mean == 0 else 0.0

    else:
        test = stats.ttest_1samp(
            differences,
            popmean=0,
        )

        t_statistic = float(test.statistic)
        p_value = float(test.pvalue)

    tolerance = 1e-9

    wins = differences < -tolerance
    losses = differences > tolerance
    ties = ~(wins | losses)

    summary.update({
        "median_delta_bps":
            float(np.median(differences)),
        "t_statistic": t_statistic,
        "p_value": p_value,
        "paired_effect_size_dz":
            mean / std if std > 0 else np.nan,
        "win_pct": float(wins.mean() * 100),
        "loss_pct": float(losses.mean() * 100),
        "tie_pct": float(ties.mean() * 100),
        "completion_delta_pp":
            group["delta_completion_rate"].mean() * 100,
        "excess_residual_delta":
            group["delta_excess_residual_quantity"].mean(),
        "mean_cost_delta_dollars":
            group[
                "delta_total_implementation_shortfall"
            ].mean(),
    })

    return summary


def analyze(data):
    stratified_rows = []
    balanced_rows = []

    for candidate in CANDIDATES:
        paired = build_pairs(data, candidate)

        for (environment, side), group in paired.groupby(
            ["environment", "side"],
            observed=True,
            sort=True,
        ):
            if group["seed"].duplicated().any():
                raise ValueError("Repeated seeds within group")

            summary = summarize_pairs(group)

            summary.update({
                "candidate": candidate,
                "baseline": BASELINE,
                "environment": environment,
                "side": side,
            })

            stratified_rows.append(summary)

        counts = paired.groupby("seed").size()

        if not counts.eq(10).all():
            raise ValueError("Incomplete seed clusters")

        delta_columns = [
            f"delta_{metric}" for metric in METRICS
        ]

        clustered = (
            paired.groupby("seed")[delta_columns]
            .mean()
            .reset_index()
        )

        summary = summarize_pairs(clustered)

        summary.update({
            "candidate": candidate,
            "baseline": BASELINE,
            "aggregation": "equal_weight_seed_balanced",
        })

        balanced_rows.append(summary)

    stratified = pd.DataFrame(stratified_rows)
    balanced = pd.DataFrame(balanced_rows)

    combined_p = np.concatenate([
        stratified["p_value"].to_numpy(),
        balanced["p_value"].to_numpy(),
    ])

    rejected, adjusted, _, _ = multipletests(
        combined_p,
        alpha=0.05,
        method="holm",
    )

    split = len(stratified)

    stratified["p_value_holm"] = adjusted[:split]
    stratified["reject_null_holm_05"] = rejected[:split]

    balanced["p_value_holm"] = adjusted[split:]
    balanced["reject_null_holm_05"] = rejected[split:]

    return stratified, balanced


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()

    data = pd.read_parquet(
        args.directory / "research_dataset.parquet"
    )

    stratified, balanced = analyze(data)

    expected_seeds = data["seed"].nunique()

    if len(stratified) != 30:
        raise ValueError("Expected 30 stratified comparisons")

    if len(balanced) != 3:
        raise ValueError("Expected three aggregate comparisons")

    for frame in (stratified, balanced):
        if not frame["n"].eq(expected_seeds).all():
            raise ValueError("Incorrect inference sample size")

        np.testing.assert_allclose(
            frame["win_pct"]
            + frame["loss_pct"]
            + frame["tie_pct"],
            100,
        )

    stratified.to_csv(
        args.directory / "paired_stratified.csv",
        index=False,
    )

    balanced.to_csv(
        args.directory / "paired_seed_balanced.csv",
        index=False,
    )

    print("PASS: One-to-one strategy pairing")
    print("PASS: Seed-cluster integrity")
    print("PASS: 30 stratified comparisons")
    print("PASS: Three seed-balanced comparisons")
    print("PASS: Holm multiple-testing correction")

    columns = [
        "candidate",
        "mean",
        "ci_lower",
        "ci_upper",
        "p_value_holm",
        "win_pct",
        "completion_delta_pp",
        "excess_residual_delta",
    ]

    causal = stratified[
        stratified["candidate"] == "Causal Adaptive VWAP"
    ]

    print("\n===== CAUSAL ADAPTIVE VWAP VS VWAP =====")

    print(
        causal[
            ["environment", "side"] + columns[1:]
        ].to_string(
            index=False,
            float_format=lambda x: f"{x:.6g}",
        )
    )

    print("\n===== SEED-BALANCED PAIRED COMPARISONS =====")

    print(
        balanced[columns].to_string(
            index=False,
            float_format=lambda x: f"{x:.6g}",
        )
    )

    print("\nPASS: Paired statistical analysis completed")


if __name__ == "__main__":
    main()
