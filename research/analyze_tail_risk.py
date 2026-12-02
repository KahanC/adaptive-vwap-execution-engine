"""Paired bootstrap inference for execution tail risk."""

import argparse
from pathlib import Path

import numpy as np
import pandas as pd

from analyze_paired import (
    BASELINE,
    CANDIDATES,
    build_pairs,
)

from estimators import empirical_expected_shortfall


CONFIDENCE_LEVELS = (0.95, 0.99)
COST_THRESHOLDS = (25, 50, 100, 200, 500)
BOOTSTRAP_REPLICATIONS = 2000
BOOTSTRAP_BATCH_SIZE = 64
BOOTSTRAP_SEED = 84721


def upper_tail_mean_batch(samples, confidence):
    """Fractionally weighted empirical expected shortfall."""

    n = samples.shape[1]
    tail_size = (1 - confidence) * n

    nearest = round(tail_size)

    if abs(tail_size - nearest) < 1e-10:
        tail_size = float(nearest)

    whole = int(np.floor(tail_size))
    fraction = tail_size - whole

    required = whole + int(fraction > 0)

    partitioned = np.partition(
        samples,
        n - required,
        axis=1,
    )

    tail = partitioned[:, n - required:]

    if fraction > 0:
        sums = (
            tail.sum(axis=1)
            - (1 - fraction) * tail.min(axis=1)
        )
    else:
        sums = tail.sum(axis=1)

    return sums / tail_size


def paired_tail_bootstrap(
    candidate,
    baseline,
    replications=BOOTSTRAP_REPLICATIONS,
    seed=BOOTSTRAP_SEED,
):
    candidate = np.asarray(candidate, dtype=float)
    baseline = np.asarray(baseline, dtype=float)

    if candidate.ndim != 1 or candidate.shape != baseline.shape:
        raise ValueError("Invalid paired bootstrap dimensions")

    if candidate.size < 2 or replications < 2:
        raise ValueError("Insufficient bootstrap sample")

    if not (
        np.isfinite(candidate).all()
        and np.isfinite(baseline).all()
    ):
        raise ValueError("Nonfinite bootstrap observations")

    n = candidate.size
    rng = np.random.default_rng(seed)

    estimates = {
        level: np.empty(replications)
        for level in CONFIDENCE_LEVELS
    }

    for start in range(
        0,
        replications,
        BOOTSTRAP_BATCH_SIZE,
    ):
        stop = min(
            start + BOOTSTRAP_BATCH_SIZE,
            replications,
        )

        indices = rng.integers(
            0,
            n,
            size=(stop - start, n),
        )

        candidate_sample = candidate[indices]
        baseline_sample = baseline[indices]

        for level in CONFIDENCE_LEVELS:
            estimates[level][start:stop] = (
                upper_tail_mean_batch(
                    candidate_sample, level
                )
                - upper_tail_mean_batch(
                    baseline_sample, level
                )
            )

    result = {}

    for level, values in estimates.items():
        label = int(round(level * 100))

        lower, upper = np.quantile(
            values,
            [0.025, 0.975],
        )

        result.update({
            f"cvar_{label}_delta_ci_lower": float(lower),
            f"cvar_{label}_delta_ci_upper": float(upper),
            f"cvar_{label}_delta_bootstrap_se":
                float(values.std(ddof=1)),
        })

    return result


def describe_tail(group):
    cost = group[
        "implementation_shortfall_bps"
    ].to_numpy(dtype=float)

    completion = group[
        "completion_rate"
    ].to_numpy(dtype=float)

    result = {
        "n": len(cost),
        "mean_cost_bps": float(cost.mean()),
        "downside_deviation_bps": float(
            np.sqrt(np.mean(np.maximum(cost, 0) ** 2))
        ),
        "positive_cost_pct": float(
            np.mean(cost > 0) * 100
        ),
    }

    for level in CONFIDENCE_LEVELS:
        label = int(round(level * 100))
        threshold = float(np.quantile(cost, level))

        adverse = cost >= threshold

        result.update({
            f"var_{label}": threshold,
            f"cvar_{label}":
                empirical_expected_shortfall(cost, level),
            f"tail_completion_{label}_pct":
                float(completion[adverse].mean() * 100),
            f"tail_observations_{label}":
                int(adverse.sum()),
        })

    for threshold in COST_THRESHOLDS:
        result[f"prob_cost_above_{threshold}_pct"] = (
            float(np.mean(cost > threshold) * 100)
        )

    return result


def analyze(data, replications):
    distributions = []
    comparisons = []

    for keys, group in data.groupby(
        ["environment", "side", "strategy"],
        observed=True,
        sort=True,
    ):
        environment, side, strategy = keys

        if group["seed"].duplicated().any():
            raise ValueError("Duplicate seeds in tail group")

        summary = describe_tail(group)

        summary.update({
            "environment": environment,
            "side": side,
            "strategy": strategy,
        })

        distributions.append(summary)

    for candidate in CANDIDATES:
        paired = build_pairs(data, candidate)

        for (environment, side), group in paired.groupby(
            ["environment", "side"],
            observed=True,
            sort=True,
        ):
            group = group.sort_values("seed")

            alternative = group[
                "implementation_shortfall_bps_candidate"
            ].to_numpy()

            baseline = group[
                "implementation_shortfall_bps_baseline"
            ].to_numpy()

            summary = {
                "candidate": candidate,
                "baseline": BASELINE,
                "environment": environment,
                "side": side,
                "n": len(group),
                "bootstrap_replications": replications,
                "bootstrap_seed": BOOTSTRAP_SEED,
            }

            for level in CONFIDENCE_LEVELS:
                label = int(round(level * 100))

                candidate_es = empirical_expected_shortfall(
                    alternative, level
                )

                baseline_es = empirical_expected_shortfall(
                    baseline, level
                )

                summary.update({
                    f"candidate_cvar_{label}": candidate_es,
                    f"baseline_cvar_{label}": baseline_es,
                    f"cvar_{label}_delta":
                        candidate_es - baseline_es,
                })

            summary.update(
                paired_tail_bootstrap(
                    alternative,
                    baseline,
                    replications=replications,
                )
            )

            comparisons.append(summary)

            print(
                f"PASS: {candidate} | "
                f"{environment} | {side}",
                flush=True,
            )

    return (
        pd.DataFrame(distributions),
        pd.DataFrame(comparisons),
    )


def main():
    parser = argparse.ArgumentParser()

    parser.add_argument("directory", type=Path)

    parser.add_argument(
        "--bootstrap",
        type=int,
        default=BOOTSTRAP_REPLICATIONS,
    )

    args = parser.parse_args()

    data = pd.read_parquet(
        args.directory / "research_dataset.parquet"
    )

    distributions, comparisons = analyze(
        data,
        args.bootstrap,
    )

    if len(distributions) != 40:
        raise ValueError("Expected 40 tail distributions")

    if len(comparisons) != 30:
        raise ValueError("Expected 30 tail comparisons")

    for level in (95, 99):
        if not (
            distributions[f"cvar_{level}"]
            >= distributions[f"var_{level}"] - 1e-9
        ).all():
            raise ValueError("CVaR below VaR")

        if not (
            comparisons[f"cvar_{level}_delta_ci_lower"]
            <= comparisons[f"cvar_{level}_delta_ci_upper"]
        ).all():
            raise ValueError("Invalid bootstrap interval")

    distributions.to_csv(
        args.directory / "tail_risk_summary.csv",
        index=False,
    )

    comparisons.to_csv(
        args.directory / "paired_tail_risk.csv",
        index=False,
    )

    causal = comparisons[
        comparisons["candidate"] == "Causal Adaptive VWAP"
    ]

    print("\n===== CAUSAL STRATEGY TAIL-RISK DIFFERENCES =====")

    columns = [
        "environment",
        "side",
        "cvar_95_delta",
        "cvar_95_delta_ci_lower",
        "cvar_95_delta_ci_upper",
        "cvar_99_delta",
        "cvar_99_delta_ci_lower",
        "cvar_99_delta_ci_upper",
    ]

    print(
        causal[columns].to_string(
            index=False,
            float_format=lambda x: f"{x:.4f}",
        )
    )

    print("\nPASS: 40 empirical tail distributions")
    print("PASS: 30 paired tail-risk comparisons")
    print("PASS: VaR and CVaR consistency")
    print("PASS: Bootstrap interval integrity")

    print(
        f"Bootstrap paired resamples: "
        f"{len(comparisons) * args.bootstrap:,}"
    )

    print("\nPASS: Tail-risk research completed")


if __name__ == "__main__":
    main()
