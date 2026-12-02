"""Generate baseline statistical research tables."""

import argparse
from pathlib import Path

import numpy as np
import pandas as pd

from data import prepare_dataset, load_metadata
from estimators import describe_distribution, wilson_interval


def analyze(data):
    rows = []

    groups = data.groupby(
        ["environment", "side", "strategy"],
        observed=True,
        sort=True,
    )

    for (environment, side, strategy), group in groups:
        if group["seed"].duplicated().any():
            raise ValueError("Repeated seeds within inference group")

        summary = describe_distribution(
            group["implementation_shortfall_bps"]
        )

        n = len(group)
        complete = int(group["full_completion"].sum())

        lower, upper = wilson_interval(complete, n)

        feasible = group[group["full_completion_feasible"]]

        summary.update({
            "environment": environment,
            "side": side,
            "strategy": strategy,
            "uses_future_information": int(
                group["uses_future_information"].iloc[0]
            ),
            "mean_completion_pct":
                group["completion_rate"].mean() * 100,
            "full_completion_pct":
                complete / n * 100,
            "full_completion_ci_lower_pct":
                lower * 100,
            "full_completion_ci_upper_pct":
                upper * 100,
            "full_completion_feasible_pct":
                len(feasible) / n * 100,
            "conditional_full_completion_pct":
                feasible["full_completion"].mean() * 100
                if len(feasible) else np.nan,
            "mean_feasible_fill_efficiency_pct":
                group["feasible_fill_efficiency"].mean() * 100,
            "mean_capacity_utilization_pct":
                group["capacity_utilization"].mean() * 100,
            "mean_minimum_residual":
                group["minimum_residual_quantity"].mean(),
            "mean_excess_residual":
                group["excess_residual_quantity"].mean(),
            "mean_executed_shortfall_bps":
                group["executed_shortfall_bps"].mean(),
            "mean_residual_cost_bps":
                group["residual_opportunity_cost_bps"].mean(),
            "mean_transaction_fee_bps":
                group["transaction_fee_bps"].mean(),
            "mean_shortfall_dollars":
                group["total_implementation_shortfall"].mean(),
        })

        rows.append(summary)

    return pd.DataFrame(rows)


def analyze_seed_balanced(data):
    """Average sides and environments within each seed first."""

    clustered = (
        data.groupby(
            ["seed", "strategy"],
            observed=True,
            sort=True,
        )
        .agg(
            implementation_shortfall_bps=(
                "implementation_shortfall_bps", "mean"
            ),
            completion_rate=("completion_rate", "mean"),
            excess_residual_quantity=(
                "excess_residual_quantity", "mean"
            ),
        )
        .reset_index()
    )

    rows = []

    for strategy, group in clustered.groupby(
        "strategy",
        observed=True,
        sort=True,
    ):
        summary = describe_distribution(
            group["implementation_shortfall_bps"]
        )

        summary.update({
            "strategy": strategy,
            "mean_completion_pct":
                group["completion_rate"].mean() * 100,
            "mean_excess_residual":
                group["excess_residual_quantity"].mean(),
        })

        rows.append(summary)

    return pd.DataFrame(rows)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()

    data, parquet = prepare_dataset(args.directory)

    metadata = load_metadata(args.directory)
    expected_seeds = int(metadata["seeds_per_environment"])

    summary = analyze(data)
    balanced = analyze_seed_balanced(data)

    if len(summary) != 40:
        raise ValueError("Expected 40 research groups")

    if not summary["n"].eq(expected_seeds).all():
        raise ValueError("Incorrect group sample sizes")

    if not balanced["n"].eq(expected_seeds).all():
        raise ValueError("Incorrect seed-cluster sample sizes")

    summary.to_csv(
        args.directory / "distribution_summary.csv",
        index=False,
    )

    balanced.to_csv(
        args.directory / "seed_balanced_summary.csv",
        index=False,
    )

    print("PASS: Typed research dataset")
    print("PASS: Derived execution metrics")
    print("PASS: Exact Parquet round-trip")
    print("PASS: 40 stratified research groups")
    print("PASS: Seed-balanced statistical inference")

    print(f"\nObservations: {len(data):,}")
    print(f"Research variables: {len(data.columns)}")
    print(f"Distinct seeds: {data['seed'].nunique():,}")
    print(f"Parquet size: {parquet.stat().st_size / 2**20:.2f} MiB")

    columns = [
        "environment",
        "side",
        "strategy",
        "mean",
        "std",
        "cvar_95",
        "mean_completion_pct",
        "mean_excess_residual",
    ]

    print("\n===== STRATIFIED EXECUTION PERFORMANCE =====")

    print(
        summary[columns].to_string(
            index=False,
            float_format=lambda x: f"{x:.4f}",
        )
    )

    print("\n===== SEED-BALANCED STRATEGY PERFORMANCE =====")

    print(
        balanced[
            [
                "strategy",
                "n",
                "mean",
                "ci_lower",
                "ci_upper",
                "mean_completion_pct",
                "mean_excess_residual",
            ]
        ].to_string(
            index=False,
            float_format=lambda x: f"{x:.4f}",
        )
    )

    print("\nPASS: Baseline statistical analysis completed")


if __name__ == "__main__":
    main()
