import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
import pandas as pd

from statsmodels.stats.multitest import multipletests

from analyze_enhanced import summarize
from estimators import mean_confidence_interval


ROOT = Path(__file__).resolve().parent

ENVIRONMENTS = [
    "normal",
    "volatile",
    "illiquid",
    "stressed",
    "dynamic_stress",
]

SIDES = ["buy", "sell"]

PARAMETERS = [
    "alpha",
    "beta",
    "reference_liquidity",
    "feedback",
    "urgency",
    "power",
    "min_adjustment",
    "max_adjustment",
    "terminal_urgency",
]

METRICS = [
    "cost_bps",
    "residual_fraction",
    "excess_fraction",
]

KEYS = ["seed", "environment", "side"]

DOMINANCE_IDS = [120, 117, 55, 52]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def load_protocol():
    path = ROOT / "validation_protocol.json"

    protocol = json.loads(path.read_text())

    shortlist = ROOT / "frozen_shortlist.csv"

    digest = hashlib.sha256(
        shortlist.read_bytes()
    ).hexdigest()

    require(
        digest == protocol["shortlist_sha256"],
        "Frozen shortlist fingerprint mismatch",
    )

    require(
        not protocol["parameter_tuning_after_freeze"],
        "Parameter freeze violated",
    )

    frozen = pd.read_csv(shortlist)

    require(
        frozen.config_id.tolist()
        == protocol["candidate_ids"],
        "Frozen configuration order mismatch",
    )

    return protocol, frozen


def load_dataset(directory, phase, protocol, frozen):
    metadata = pd.read_csv(
        directory / "experiment_metadata.csv",
        dtype=str,
    )

    require(
        metadata.parameter.is_unique,
        "Duplicate metadata keys",
    )

    metadata = dict(
        zip(metadata.parameter, metadata.value)
    )

    settings = protocol[phase]

    first_seed = settings["first_seed"]
    n = settings["seed_count"]

    expected_mode = (
        "--validation"
        if phase == "validation"
        else "--held-out"
    )

    require(
        metadata["experiment_mode"] == expected_mode,
        "Incorrect experiment mode",
    )

    require(
        metadata["shortlist_sha256"]
        == protocol["shortlist_sha256"],
        "Exported fingerprint mismatch",
    )

    expected_metadata = {
        "schema_version": 1,
        "first_seed": first_seed,
        "seeds_per_environment": n,
        "environment_count": 5,
        "side_count": 2,
        "candidate_count": 9,
        "strategy_count": 11,
        "parent_quantity": 50000,
        "start_minute": 60,
        "end_minute": 330,
        "max_participation_rate": 0.20,
        "fee_per_share": 0.005,
        "market_impact_coefficient": 0.5,
        "static_carry_forward": 1,
        "selection_penalty_bps":
            protocol["completion_penalty_bps"],
        "selection_tail_weight":
            protocol["tail_risk_weight"],
    }

    for key, value in expected_metadata.items():
        require(
            float(metadata[key]) == value,
            f"Metadata mismatch: {key}",
        )

    manifest = pd.read_csv(
        directory / "candidate_manifest.csv"
    )

    require(
        manifest.config_id.is_unique,
        "Duplicate exported configuration",
    )

    require(
        manifest.config_id.tolist()
        == frozen.config_id.tolist(),
        "Exported shortlist mismatch",
    )

    columns = ["config_id", "strategy"] + PARAMETERS

    pd.testing.assert_frame_equal(
        manifest[columns].reset_index(drop=True),
        frozen[columns].reset_index(drop=True),
        check_dtype=False,
        check_exact=True,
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
    )

    require(
        len(data) == n * 10 * len(frozen),
        "Unexpected observation count",
    )

    require(
        set(data.seed)
        == set(range(first_seed, first_seed + n)),
        "Unexpected seed range",
    )

    require(
        set(data.environment) == set(ENVIRONMENTS)
        and set(data.side) == set(SIDES),
        "Unexpected market strata",
    )

    require(
        set(data.config_id) == set(frozen.config_id),
        "Unexpected configuration IDs",
    )

    require(
        not data.duplicated(
            KEYS + ["config_id"]
        ).any(),
        "Duplicate experiment keys",
    )

    counts = data.groupby(
        ["config_id", "environment", "side"],
        observed=True,
    ).size()

    require(
        len(counts) == len(frozen) * 10
        and (counts == n).all(),
        "Incomplete paired panel",
    )

    require(
        np.isfinite(
            data[METRICS].to_numpy()
        ).all(),
        "Nonfinite observations",
    )

    require(
        data.residual_fraction.between(0, 1).all()
        and (data.excess_fraction >= 0).all()
        and (
            data.excess_fraction
            <= data.residual_fraction + 1e-12
        ).all(),
        "Invalid inventory fractions",
    )

    data["minimum_residual"] = (
        data.residual_fraction - data.excess_fraction
    )

    capacity = data.groupby(
        ["seed", "environment"],
        observed=True,
    ).minimum_residual.agg(["min", "max"])

    require(
        (
            capacity["max"] - capacity["min"]
            <= 1e-12
        ).all(),
        "Shared capacity mismatch",
    )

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
        "Directional quantity asymmetry",
    )

    print("PASS: Frozen shortlist SHA-256")
    print("PASS: Experiment metadata")
    print("PASS: Exact frozen parameter reproduction")
    print("PASS: Seed isolation")
    print("PASS: Complete paired observation panel")
    print("PASS: Unique experiment keys")
    print("PASS: Finite numerical values")
    print("PASS: Inventory constraints")
    print("PASS: Shared execution capacity")
    print("PASS: Directional quantity symmetry")

    return data, manifest


def make_panel(data, config_id, metric):
    frame = data.loc[
        data.config_id == config_id
    ].pivot(
        index="seed",
        columns=["environment", "side"],
        values=metric,
    )

    columns = pd.MultiIndex.from_product(
        [ENVIRONMENTS, SIDES],
        names=["environment", "side"],
    )

    frame = frame.reindex(
        columns=columns
    ).sort_index()

    values = frame.to_numpy(dtype=np.float64)

    require(
        np.isfinite(values).all(),
        "Incomplete bootstrap panel",
    )

    return values


def upper_tail_mean(values, confidence=0.95):
    n = values.shape[-1]

    mass = round((1 - confidence) * n, 10)
    whole = int(np.floor(mass))
    fraction = mass - whole

    count = whole + int(fraction > 0)

    partitioned = np.partition(
        values,
        n - count,
        axis=-1,
    )[..., -count:]

    total = partitioned.sum(axis=-1)

    if fraction > 0:
        total -= (
            (1 - fraction)
            * partitioned.min(axis=-1)
        )

    return total / mass


def paired_bootstrap(
    candidate_cost,
    baseline_cost,
    excess_delta,
    protocol,
):
    require(
        candidate_cost.shape == baseline_cost.shape
        == excess_delta.shape,
        "Bootstrap panel shape mismatch",
    )

    n, strata = candidate_cost.shape

    require(strata == 10, "Incorrect strata count")

    confidence = protocol["tail_confidence"]
    replications = protocol["bootstrap_replications"]

    penalty = protocol["completion_penalty_bps"]
    tail_weight = protocol["tail_risk_weight"]

    rng = np.random.default_rng(
        protocol["bootstrap_seed"]
    )

    cost_delta = candidate_cost - baseline_cost

    cost_by_seed = cost_delta.mean(axis=1)
    excess_by_seed = excess_delta.mean(axis=1)

    observed_tail = (
        upper_tail_mean(
            candidate_cost.T, confidence
        )
        - upper_tail_mean(
            baseline_cost.T, confidence
        )
    ).mean()

    observed = np.array([
        cost_by_seed.mean(),
        excess_by_seed.mean(),
        observed_tail,
        cost_by_seed.mean()
        + penalty * excess_by_seed.mean()
        + tail_weight * observed_tail,
    ])

    samples = np.empty((replications, 4))

    batch_size = 16

    for start in range(0, replications, batch_size):
        stop = min(
            start + batch_size, replications
        )

        indices = rng.integers(
            0, n, size=(stop - start, n)
        )

        cost = cost_by_seed[indices].mean(axis=1)
        excess = excess_by_seed[indices].mean(axis=1)

        tail = np.zeros(stop - start)

        for s in range(strata):
            candidate = candidate_cost[:, s][indices]
            baseline = baseline_cost[:, s][indices]

            tail += (
                upper_tail_mean(
                    candidate, confidence
                )
                - upper_tail_mean(
                    baseline, confidence
                )
            ) / strata

        samples[start:stop, 0] = cost
        samples[start:stop, 1] = excess
        samples[start:stop, 2] = tail
        samples[start:stop, 3] = (
            cost + penalty * excess
            + tail_weight * tail
        )

    alpha = 1 - protocol["statistical_confidence"]

    lower, upper = np.quantile(
        samples,
        [alpha / 2, 1 - alpha / 2],
        axis=0,
    )

    names = [
        "cost_delta_bps",
        "excess_delta_fraction",
        "cvar95_delta_bps",
        "objective_delta",
    ]

    result = {}

    for i, name in enumerate(names):
        result[name] = observed[i]
        result[name + "_ci_lower"] = lower[i]
        result[name + "_ci_upper"] = upper[i]

        # Centered bootstrap approximation for
        # the one-sided null: difference >= 0.
        centered = samples[:, i] - observed[i]

        result[name + "_p_value"] = (
            1 + np.count_nonzero(
                centered <= observed[i]
            )
        ) / (replications + 1)

    return result


def analyze(data, manifest, protocol, frozen):
    strata, summary = summarize(data, manifest)

    roles = frozen[
        ["config_id", "research_role"]
    ]

    summary = summary.merge(
        roles,
        on="config_id",
        validate="one_to_one",
    )

    baseline_cost = make_panel(
        data, -1, "cost_bps"
    )

    baseline_excess = make_panel(
        data, -1, "excess_fraction"
    )

    comparisons = []
    regime_rows = []

    for cid in frozen.config_id:
        if cid == -1:
            continue

        cost = make_panel(
            data, cid, "cost_bps"
        )

        excess = make_panel(
            data, cid, "excess_fraction"
        )

        cost_delta = cost - baseline_cost
        excess_delta = excess - baseline_excess

        result = paired_bootstrap(
            cost,
            baseline_cost,
            excess_delta,
            protocol,
        )

        result["config_id"] = cid

        result["completion_delta_pp"] = (
            -100 * result["excess_delta_fraction"]
        )

        result["excess_delta_shares"] = (
            50000 * result["excess_delta_fraction"]
        )

        comparisons.append(result)

        for i, environment in enumerate(ENVIRONMENTS):
            sl = slice(2 * i, 2 * i + 2)

            paired_cost = cost_delta[:, sl].mean(axis=1)
            paired_excess = excess_delta[:, sl].mean(axis=1)

            ci = mean_confidence_interval(paired_cost)

            tail_delta = (
                upper_tail_mean(cost[:, sl].T)
                - upper_tail_mean(
                    baseline_cost[:, sl].T
                )
            ).mean()

            regime_rows.append({
                "config_id": cid,
                "environment": environment,
                "n": len(paired_cost),
                "cost_delta_bps": ci["mean"],
                "cost_ci_lower": ci["ci_lower"],
                "cost_ci_upper": ci["ci_upper"],
                "completion_delta_pp":
                    -100 * paired_excess.mean(),
                "cvar95_delta_bps": tail_delta,
                "objective_delta":
                    paired_cost.mean()
                    + protocol["completion_penalty_bps"]
                    * paired_excess.mean()
                    + protocol["tail_risk_weight"]
                    * tail_delta,
            })

        print(
            f"PASS: Paired bootstrap — ID {cid}",
            flush=True,
        )

    comparisons = pd.DataFrame(comparisons)

    comparisons = comparisons.merge(
        roles,
        on="config_id",
        validate="one_to_one",
    )

    # Secondary objective comparisons:
    # Holm adjustment across all ten candidates.
    comparisons["objective_p_holm"] = multipletests(
        comparisons.objective_delta_p_value,
        method="holm",
    )[1]

    # Intersection-union dominance test:
    # all three differences must be negative.
    dominance = comparisons[
        comparisons.config_id.isin(DOMINANCE_IDS)
    ].copy()

    dominance["joint_p_value"] = dominance[
        [
            "cost_delta_bps_p_value",
            "excess_delta_fraction_p_value",
            "cvar95_delta_bps_p_value",
        ]
    ].max(axis=1)

    dominance["joint_p_holm"] = multipletests(
        dominance.joint_p_value,
        method="holm",
    )[1]

    dominance["statistical_dominance"] = (
        (dominance.joint_p_holm < 0.05)
        & (dominance.cost_delta_bps < 0)
        & (dominance.excess_delta_fraction < 0)
        & (dominance.cvar95_delta_bps < 0)
    )

    regime = pd.DataFrame(regime_rows)

    return strata, summary, comparisons, dominance, regime


def main():
    parser = argparse.ArgumentParser()

    parser.add_argument(
        "phase",
        choices=["validation", "held_out"],
    )

    args = parser.parse_args()

    directory = Path(
        f"results/stage8_{args.phase}"
    )

    protocol, frozen = load_protocol()

    data, manifest = load_dataset(
        directory,
        args.phase,
        protocol,
        frozen,
    )

    strata, summary, paired, dominance, regime = analyze(
        data, manifest, protocol, frozen
    )

    require(len(strata) == 110, "Incorrect strata count")
    require(len(summary) == 11, "Incorrect summary count")
    require(len(paired) == 10, "Incorrect paired count")
    require(len(dominance) == 4, "Incorrect dominance count")
    require(len(regime) == 50, "Incorrect regime count")

    outputs = {
        "validation_stratified_summary.csv": strata,
        "validation_strategy_summary.csv": summary,
        "validation_paired_bootstrap.csv": paired,
        "validation_dominance_tests.csv": dominance,
        "validation_regime_comparisons.csv": regime,
    }

    for filename, frame in outputs.items():
        frame.to_csv(
            directory / filename,
            index=False,
        )

    columns = [
        "config_id",
        "mean_cost_bps",
        "completion_pct",
        "excess_shares",
        "cvar_95",
        "risk_adjusted_objective",
    ]

    print("\n===== OUT-OF-SAMPLE STRATEGY RANKING =====")

    print(
        summary[columns]
        .sort_values("risk_adjusted_objective")
        .to_string(index=False)
    )

    print("\n===== PRIMARY CANDIDATE: ID 229 =====")

    primary = paired.loc[
        paired.config_id
        == protocol["primary_candidate"]
    ].iloc[0]

    for metric in [
        "cost_delta_bps",
        "excess_delta_fraction",
        "cvar95_delta_bps",
        "objective_delta",
    ]:
        print(
            f"{metric}: {primary[metric]:.8f} "
            f"[{primary[metric + '_ci_lower']:.8f}, "
            f"{primary[metric + '_ci_upper']:.8f}]"
        )

    print(
        "Primary one-sided bootstrap p-value:",
        primary.objective_delta_p_value,
    )

    print(
        "Secondary Holm-adjusted p-value:",
        primary.objective_p_holm,
    )

    print("\n===== PARETO DOMINANCE TESTS =====")

    print(dominance[
        [
            "config_id",
            "cost_delta_bps",
            "completion_delta_pp",
            "cvar95_delta_bps",
            "joint_p_holm",
            "statistical_dominance",
        ]
    ].to_string(index=False))

    print("\n===== PRIMARY CANDIDATE BY REGIME =====")

    print(
        regime[regime.config_id == 229]
        .to_string(index=False)
    )

    print("\n===== VALIDATION ANALYSIS COMPLETE =====")

    print(f"Observations validated: {len(data):,}")
    print(f"Strategies analyzed: {len(summary)}")
    print(f"Bootstrap comparisons: {len(paired)}")
    print(f"Regime comparisons: {len(regime)}")
    print(f"Research files exported: {len(outputs)}")


if __name__ == "__main__":
    main()
