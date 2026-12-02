import argparse
from pathlib import Path

import numpy as np
import pandas as pd

from analyze_completion import pareto_mask
from estimators import mean_confidence_interval


ENVIRONMENTS = [
    "normal",
    "volatile",
    "illiquid",
    "stressed",
    "dynamic_stress",
]

SIDES = ["buy", "sell"]
PENALTIES = [0, 25, 50, 100, 200, 500]
KEYS = ["seed", "environment", "side"]

EXPECTED_SEEDS = 1000
FIRST_SEED = 100000
EXPECTED_CONFIGS = 197
PARENT_QUANTITY = 50000


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load_and_validate(directory):
    manifest = pd.read_csv(
        directory / "candidate_manifest.csv"
    )

    metadata = pd.read_csv(
        directory / "experiment_metadata.csv"
    )

    require(
        not metadata["parameter"].duplicated().any(),
        "Duplicate metadata parameters",
    )

    metadata = dict(
        zip(metadata["parameter"], metadata["value"])
    )

    require(
        int(float(metadata["first_seed"])) == FIRST_SEED
        and int(float(metadata["seeds_per_environment"]))
        == EXPECTED_SEEDS
        and int(float(metadata["strategy_count"]))
        == EXPECTED_CONFIGS
        and int(float(metadata["parent_quantity"]))
        == PARENT_QUANTITY,
        "Unexpected experiment metadata",
    )

    data = pd.read_csv(
        directory / "observations.csv",
        dtype={
            "seed": "uint32",
            "environment": "category",
            "side": "category",
            "config_id": "int16",
            "cost_bps": "float64",
            "residual_fraction": "float64",
            "excess_fraction": "float64",
        },
        float_precision="round_trip",
    )

    require(
        len(manifest) == EXPECTED_CONFIGS,
        "Incorrect manifest size",
    )

    require(
        set(manifest.config_id) == set(range(-2, 195)),
        "Incorrect configuration IDs",
    )

    require(
        not manifest.config_id.duplicated().any(),
        "Duplicate manifest IDs",
    )

    expected_rows = (
        EXPECTED_SEEDS * 5 * 2 * EXPECTED_CONFIGS
    )

    require(
        len(data) == expected_rows,
        "Incorrect observation count",
    )

    require(
        set(data.environment) == set(ENVIRONMENTS)
        and set(data.side) == set(SIDES),
        "Unexpected environment or side",
    )

    require(
        set(data.config_id) == set(manifest.config_id),
        "Unknown observation configuration",
    )

    require(
        data.seed.nunique() == EXPECTED_SEEDS
        and data.seed.min() == FIRST_SEED
        and data.seed.max()
        == FIRST_SEED + EXPECTED_SEEDS - 1,
        "Unexpected seed range",
    )

    require(
        not data.duplicated(KEYS + ["config_id"]).any(),
        "Duplicate observation keys",
    )

    numeric = data[
        [
            "cost_bps",
            "residual_fraction",
            "excess_fraction",
        ]
    ].to_numpy()

    require(
        np.isfinite(numeric).all(),
        "Nonfinite observations",
    )

    require(
        (
            (data.residual_fraction >= 0)
            & (data.residual_fraction <= 1)
            & (data.excess_fraction >= 0)
            & (
                data.excess_fraction
                <= data.residual_fraction + 1e-12
            )
        ).all(),
        "Invalid inventory fractions",
    )

    counts = data.groupby(
        ["config_id", "environment", "side"],
        observed=True,
    ).size()

    require(
        len(counts) == EXPECTED_CONFIGS * 10
        and (counts == EXPECTED_SEEDS).all(),
        "Unbalanced experiment",
    )

    # Capacity-implied residual must be identical
    # across strategies on each shared market path.
    data["minimum_residual"] = (
        data.residual_fraction - data.excess_fraction
    )

    capacity = data.groupby(
        KEYS, observed=True
    ).minimum_residual.agg(["min", "max"])

    require(
        (
            capacity["max"] - capacity["min"]
            <= 1e-12
        ).all(),
        "Inconsistent shared execution capacity",
    )

    # Buy/sell quantities should be symmetric under
    # our direction-independent execution policy.
    quantities = data.pivot(
        index=["seed", "environment", "config_id"],
        columns="side",
        values="residual_fraction",
    )

    require(
        np.array_equal(
            quantities["buy"].to_numpy(),
            quantities["sell"].to_numpy(),
        ),
        "Unexpected directional quantity asymmetry",
    )

    del quantities, capacity, numeric

    print("PASS: Manifest and metadata integrity")
    print("PASS: Complete balanced observation panel")
    print("PASS: Unique paired experiment keys")
    print("PASS: Development seed isolation")
    print("PASS: Finite numerical observations")
    print("PASS: Inventory fraction constraints")
    print("PASS: Shared market capacity consistency")
    print("PASS: Buy/sell quantity symmetry")

    return data, manifest


def tail_mean(values, confidence):
    values = np.sort(
        np.asarray(values, dtype=np.float64)
    )[::-1]

    mass = round((1 - confidence) * len(values), 10)
    whole = int(np.floor(mass))
    fractional = mass - whole

    total = values[:whole].sum()

    if fractional > 0:
        total += fractional * values[whole]

    return float(total / mass)


def summarize(data, manifest):
    rows = []

    for (config_id, environment, side), group in (
        data.groupby(
            ["config_id", "environment", "side"],
            observed=True,
            sort=True,
        )
    ):
        costs = group.cost_bps.to_numpy()

        rows.append({
            "config_id": config_id,
            "environment": environment,
            "side": side,
            "n": len(group),
            "mean_cost_bps": costs.mean(),
            "mean_residual_fraction":
                group.residual_fraction.mean(),
            "mean_excess_fraction":
                group.excess_fraction.mean(),
            "mean_minimum_residual":
                group.minimum_residual.mean(),
            "cvar_95": tail_mean(costs, 0.95),
            "cvar_99": tail_mean(costs, 0.99),
        })

    strata = pd.DataFrame(rows)

    summary = strata.groupby(
        "config_id", as_index=False
    ).mean(numeric_only=True)

    summary = summary.merge(
        manifest,
        on="config_id",
        validate="one_to_one",
    )

    summary["completion_pct"] = (
        100 * (1 - summary.mean_residual_fraction)
    )

    summary["excess_shares"] = (
        PARENT_QUANTITY * summary.mean_excess_fraction
    )

    summary["pareto_efficient"] = pareto_mask(
        summary[
            [
                "mean_cost_bps",
                "mean_excess_fraction",
                "cvar_95",
            ]
        ].to_numpy()
    )

    for penalty in PENALTIES:
        summary[f"objective_{penalty}"] = (
            summary.mean_cost_bps
            + penalty * summary.mean_excess_fraction
            + 0.05 * summary.cvar_95
        )

    summary["risk_adjusted_objective"] = (
        summary.objective_100
    )

    vwap = summary.loc[
        summary.config_id == -1
    ].iloc[0]

    summary["cost_delta_vs_vwap"] = (
        summary.mean_cost_bps - vwap.mean_cost_bps
    )

    summary["completion_delta_vs_vwap_pp"] = (
        summary.completion_pct - vwap.completion_pct
    )

    summary["cvar95_delta_vs_vwap"] = (
        summary.cvar_95 - vwap.cvar_95
    )

    summary["objective_delta_vs_vwap"] = (
        summary.risk_adjusted_objective
        - vwap.risk_adjusted_objective
    )

    summary["dominates_vwap"] = (
        (summary.cost_delta_vs_vwap <= 0)
        & (summary.completion_delta_vs_vwap_pp >= 0)
        & (summary.cvar95_delta_vs_vwap <= 0)
        & (
            (summary.cost_delta_vs_vwap < 0)
            | (summary.completion_delta_vs_vwap_pp > 0)
            | (summary.cvar95_delta_vs_vwap < 0)
        )
    )

    return strata, summary.sort_values(
        ["risk_adjusted_objective", "config_id"]
    )


def select_ablations(summary):
    candidates = summary[
        summary.config_id >= 0
    ].copy()

    def best(frame):
        require(len(frame) > 0, "Empty candidate group")

        return frame.sort_values(
            ["risk_adjusted_objective", "config_id"]
        ).iloc[0]

    calibrated = candidates[
        (candidates.alpha == 0.5)
        & (candidates.feedback == 0)
        & (candidates.urgency == 0)
    ]

    require(
        len(calibrated) == 1,
        "Missing Stage 8.8A calibrated strategy",
    )

    selected = [
        ("VWAP", summary[summary.config_id == -1].iloc[0]),
        (
            "Original causal",
            summary[summary.config_id == -2].iloc[0],
        ),
        ("Calibrated causal", calibrated.iloc[0]),
        (
            "Inventory only",
            best(candidates[
                (candidates.feedback > 0)
                & (candidates.urgency == 0)
            ]),
        ),
        (
            "Urgency only",
            best(candidates[
                (candidates.feedback == 0)
                & (candidates.urgency > 0)
            ]),
        ),
        (
            "Combined enhancements",
            best(candidates[
                (candidates.feedback > 0)
                & (candidates.urgency > 0)
            ]),
        ),
        ("Best overall candidate", best(candidates)),
    ]

    return pd.DataFrame([
        {"variant": name, **row.to_dict()}
        for name, row in selected
    ])


def matched_ablations(summary):
    candidates = summary[
        summary.config_id >= 0
    ]

    combined = candidates[
        (candidates.feedback > 0)
        & (candidates.urgency > 0)
    ].iloc[0]

    alpha = combined.alpha
    eta = combined.feedback
    kappa = combined.urgency
    power = combined.power

    rows = []

    for name, feedback, urgency in [
        ("Neither", 0.0, 0.0),
        ("Feedback only", eta, 0.0),
        ("Urgency only", 0.0, kappa),
        ("Both", eta, kappa),
    ]:
        frame = candidates[
            (candidates.alpha == alpha)
            & (candidates.feedback == feedback)
            & (candidates.urgency == urgency)
            & (
                candidates.power
                == (power if urgency > 0 else 2.0)
            )
        ]

        require(
            len(frame) == 1,
            "Missing matched ablation configuration",
        )

        rows.append({
            "variant": name,
            **frame.iloc[0].to_dict(),
        })

    result = pd.DataFrame(rows)

    for metric in [
        "mean_cost_bps",
        "completion_pct",
        "excess_shares",
        "cvar_95",
        "risk_adjusted_objective",
    ]:
        result[f"{metric}_delta"] = (
            result[metric] - result[metric].iloc[0]
        )

    return result


def paired_analysis(data, selected):
    baseline = data.loc[
        data.config_id == -1,
        KEYS + [
            "cost_bps",
            "residual_fraction",
            "excess_fraction",
        ],
    ]

    rows = []

    for entry in selected.itertuples():
        if entry.config_id == -1:
            continue

        candidate = data.loc[
            data.config_id == entry.config_id,
            baseline.columns,
        ]

        pairs = candidate.merge(
            baseline,
            on=KEYS,
            suffixes=("_candidate", "_vwap"),
            validate="one_to_one",
        )

        require(
            len(pairs) == EXPECTED_SEEDS * 10,
            "Incomplete paired observations",
        )

        pairs["cost_delta"] = (
            pairs.cost_bps_candidate
            - pairs.cost_bps_vwap
        )

        pairs["completion_delta_pp"] = 100 * (
            pairs.residual_fraction_vwap
            - pairs.residual_fraction_candidate
        )

        pairs["excess_delta"] = (
            pairs.excess_fraction_candidate
            - pairs.excess_fraction_vwap
        )

        pairs["penalized_delta"] = (
            pairs.cost_delta
            + 100 * pairs.excess_delta
        )

        groups = list(pairs.groupby(
            ["environment", "side"],
            observed=True,
        ))

        seed_balanced = pairs.groupby(
            "seed", as_index=False
        )[
            [
                "cost_delta",
                "completion_delta_pp",
                "excess_delta",
                "penalized_delta",
            ]
        ].mean()

        groups.append(
            (("seed_balanced", "both"), seed_balanced)
        )

        for (environment, side), group in groups:
            ci = mean_confidence_interval(
                group.cost_delta.to_numpy()
            )

            penalized_ci = mean_confidence_interval(
                group.penalized_delta.to_numpy()
            )

            rows.append({
                "variant": entry.variant,
                "config_id": entry.config_id,
                "environment": environment,
                "side": side,
                "n": len(group),
                "cost_delta_bps": ci["mean"],
                "cost_ci_lower": ci["ci_lower"],
                "cost_ci_upper": ci["ci_upper"],
                "completion_delta_pp":
                    group.completion_delta_pp.mean(),
                "excess_delta_shares":
                    PARENT_QUANTITY
                    * group.excess_delta.mean(),
                "penalized_delta_bps":
                    penalized_ci["mean"],
                "penalized_ci_lower":
                    penalized_ci["ci_lower"],
                "penalized_ci_upper":
                    penalized_ci["ci_upper"],
            })

    return pd.DataFrame(rows)


def penalty_winners(summary):
    rows = []

    for penalty in PENALTIES:
        column = f"objective_{penalty}"

        winner = summary.sort_values(
            [column, "config_id"]
        ).iloc[0]

        candidate = summary[
            summary.config_id >= 0
        ].sort_values(
            [column, "config_id"]
        ).iloc[0]

        rows.append({
            "penalty": penalty,
            "winner_id": winner.config_id,
            "winner_objective": winner[column],
            "best_candidate_id": candidate.config_id,
            "best_candidate_objective": candidate[column],
        })

    return pd.DataFrame(rows)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()

    directory = args.directory

    data, manifest = load_and_validate(directory)

    strata, summary = summarize(data, manifest)
    selected = select_ablations(summary)
    matched = matched_ablations(summary)
    paired = paired_analysis(data, selected)
    winners = penalty_winners(summary)

    require(len(strata) == 1970, "Incorrect strata count")
    require(len(summary) == 197, "Incorrect summary count")
    require(len(matched) == 4, "Incorrect ablation count")
    require(len(paired) == 66, "Incorrect paired count")

    require(
        (
            strata.cvar_99 >= strata.cvar_95 - 1e-10
        ).all(),
        "Invalid tail-risk ordering",
    )

    outputs = {
        "enhanced_stratified_summary.csv": strata,
        "enhanced_parameter_summary.csv": summary,
        "enhanced_selected_variants.csv": selected,
        "enhanced_matched_ablations.csv": matched,
        "enhanced_paired_comparisons.csv": paired,
        "enhanced_penalty_winners.csv": winners,
    }

    for filename, frame in outputs.items():
        frame.to_csv(directory / filename, index=False)

    columns = [
        "config_id",
        "alpha",
        "feedback",
        "urgency",
        "power",
        "mean_cost_bps",
        "completion_pct",
        "excess_shares",
        "cvar_95",
        "risk_adjusted_objective",
    ]

    print("\n===== TOP 15 CONFIGURATIONS =====")
    print(summary[columns].head(15).to_string(
        index=False, float_format=lambda x: f"{x:.6f}"
    ))

    print("\n===== SELECTED STRATEGY VARIANTS =====")
    print(selected[["variant"] + columns].to_string(
        index=False, float_format=lambda x: f"{x:.6f}"
    ))

    print("\n===== MATCHED ABLATION =====")
    print(matched[["variant"] + columns].to_string(
        index=False, float_format=lambda x: f"{x:.6f}"
    ))

    print("\n===== PARETO FRONTIER =====")
    frontier = summary[summary.pareto_efficient]

    print(frontier[columns].to_string(
        index=False, float_format=lambda x: f"{x:.6f}"
    ))

    print("\n===== VWAP DOMINANCE =====")
    dominating = summary[summary.dominates_vwap]

    print(f"Configurations dominating VWAP: {len(dominating)}")

    print(dominating[columns].head(10).to_string(
        index=False, float_format=lambda x: f"{x:.6f}"
    ))

    print("\n===== PENALTY SENSITIVITY =====")
    print(winners.to_string(index=False))

    print("\n===== SEED-BALANCED PAIRED COMPARISONS =====")
    print(
        paired[paired.environment == "seed_balanced"]
        .to_string(
            index=False,
            float_format=lambda x: f"{x:.6f}",
        )
    )

    print("\n===== ANALYSIS COMPLETE =====")
    print(f"Observations validated: {len(data):,}")
    print(f"Configurations analyzed: {len(summary)}")
    print(f"Stratified summaries: {len(strata)}")
    print(f"Paired comparisons: {len(paired)}")
    print(f"Pareto-efficient configurations: {len(frontier)}")
    print(f"Research files exported: {len(outputs)}")


if __name__ == "__main__":
    main()
