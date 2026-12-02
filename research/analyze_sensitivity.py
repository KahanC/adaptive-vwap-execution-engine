"""Development-stage parameter screening."""

import argparse
from pathlib import Path

import numpy as np
import pandas as pd

from analyze_completion import pareto_mask


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()

    data = pd.read_csv(
        args.directory / "parameter_sweep.csv"
    )

    assert len(data) == 490
    assert data["n"].eq(256).all()

    assert not data.duplicated(
        ["config_id", "environment", "side"]
    ).any()

    assert data.groupby("config_id").size().eq(10).all()

    metrics = [
        "mean_cost_bps",
        "mean_residual_fraction",
        "mean_excess_fraction",
        "cvar_95",
        "cvar_99",
    ]

    assert np.isfinite(data[metrics]).all().all()

    assert data["mean_residual_fraction"].between(
        0, 1
    ).all()

    assert data["mean_excess_fraction"].between(
        0, 1
    ).all()

    assert (
        data["mean_excess_fraction"]
        <= data["mean_residual_fraction"] + 1e-12
    ).all()

    summary = (
        data.groupby("config_id")
        .agg({
            "strategy": "first",
            "alpha": "first",
            "beta": "first",
            "reference_liquidity": "first",
            **{metric: "mean" for metric in metrics},
        })
        .reset_index()
    )

    summary["completion_pct"] = (
        1 - summary["mean_residual_fraction"]
    ) * 100

    summary["excess_shares"] = (
        summary["mean_excess_fraction"] * 50000
    )

    objectives = [
        "mean_cost_bps",
        "mean_excess_fraction",
        "cvar_95",
    ]

    summary["pareto_efficient"] = pareto_mask(
        summary[objectives]
    )

    for penalty in (0, 25, 50, 100, 200):
        summary[f"objective_{penalty}"] = (
            summary["mean_cost_bps"]
            + penalty * summary["mean_excess_fraction"]
        )

    # Illustrative screening objective.
    # Not an empirically calibrated investor utility.
    summary["risk_adjusted_objective"] = (
        summary["objective_100"]
        + 0.05 * summary["cvar_95"]
    )

    baseline = summary[
        (summary["alpha"] == 1)
        & (summary["beta"] == 1)
        & (summary["reference_liquidity"] == 400)
    ]

    assert len(baseline) == 1

    columns = [
        "config_id",
        "alpha",
        "beta",
        "reference_liquidity",
        "mean_cost_bps",
        "completion_pct",
        "excess_shares",
        "cvar_95",
        "risk_adjusted_objective",
    ]

    def display(frame):
        print(
            frame[columns].to_string(
                index=False,
                float_format=lambda x: f"{x:.4f}",
            )
        )

    print("PASS: Sensitivity dataset integrity")
    print("PASS: 48 causal configurations")
    print("PASS: Ten strata per configuration")
    print("PASS: Three-objective Pareto screening")

    print("\n===== DEVELOPMENT VWAP BENCHMARK =====")
    display(summary[summary["config_id"] == -1])

    print("\n===== ORIGINAL CAUSAL CONFIGURATION =====")
    display(baseline)

    print("\n===== TOP 10 RISK-ADJUSTED CONFIGURATIONS =====")

    display(
        summary.sort_values(
            "risk_adjusted_objective"
        ).head(10)
    )

    print("\n===== PARETO-EFFICIENT CONFIGURATIONS =====")

    display(
        summary[summary["pareto_efficient"]]
        .sort_values("mean_cost_bps")
    )

    summary.to_csv(
        args.directory / "parameter_summary.csv",
        index=False,
    )

    print("\nPASS: Parameter screening completed")


if __name__ == "__main__":
    main()
