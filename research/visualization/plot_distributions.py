"""Held-out execution cost distributions and upper-tail risk."""

import numpy as np
import pandas as pd
import matplotlib.pyplot as plt

from matplotlib.lines import Line2D
from matplotlib.ticker import PercentFormatter

from .style import (
    RESULTS_DIR,
    CONFIG_COLORS,
    CONFIG_LABELS,
    create_figure,
    export_figure,
    format_axis,
    MUTED,
)

SOURCE = (
    RESULTS_DIR
    / "stage8_held_out"
    / "observations.csv"
)

IDS = [-1, -2, 65, 229, 120]

ENVIRONMENTS = [
    "normal",
    "volatile",
    "illiquid",
    "stressed",
    "dynamic_stress",
]

LABELS = {
    "normal": "Normal",
    "volatile": "Volatile",
    "illiquid": "Illiquid",
    "stressed": "Stressed",
    "dynamic_stress": "Dynamic stress",
}

LINESTYLES = {
    -1: "-",
    -2: "--",
    65: "-.",
    229: "-",
    120: ":",
}


def load_data():
    data = pd.read_csv(
        SOURCE,
        usecols=[
            "seed",
            "environment",
            "side",
            "config_id",
            "cost_bps",
        ],
    )

    assert len(data) == 1_100_000
    assert data["seed"].nunique() == 10_000
    assert data["seed"].min() == 300_000
    assert data["seed"].max() == 309_999

    assert np.isfinite(data["cost_bps"]).all()

    assert not data.duplicated(
        ["seed", "environment", "side", "config_id"]
    ).any()

    assert set(data["environment"]) == set(ENVIRONMENTS)
    assert set(data["side"]) == {"buy", "sell"}

    data = data.loc[
        data["config_id"].isin(IDS)
    ].copy()

    assert len(data) == 500_000

    counts = data.groupby(
        ["environment", "side", "config_id"]
    ).size()

    assert len(counts) == 50
    assert (counts == 10_000).all()

    print("PASS: Held-out observations validated")
    print("PASS: 500,000 representative observations")
    print("PASS: 50 balanced strategy-regime-side strata")

    return data


def select_costs(data, environment, config_id):
    group = data.loc[
        data["config_id"] == config_id
    ]

    if environment != "all":
        group = group.loc[
            group["environment"] == environment
        ]

    return group["cost_bps"].to_numpy()


def line_options(config_id):
    return {
        "color": CONFIG_COLORS[config_id],
        "linestyle": LINESTYLES[config_id],
        "linewidth": 2.1 if config_id == 229 else 1.4,
        "zorder": 5 if config_id == 229 else 3,
    }


def legend_handles():
    return [
        Line2D(
            [0], [0],
            label=CONFIG_LABELS[i],
            **line_options(i),
        )
        for i in IDS
    ]


def finalize(fig, title, footer, filename):
    fig.suptitle(title, fontsize=15)

    fig.set_layout_engine(None)

    fig.subplots_adjust(
        left=0.10,
        right=0.98,
        top=0.88,
        bottom=0.20,
        wspace=0.29,
        hspace=0.38,
    )

    fig.legend(
        handles=legend_handles(),
        loc="lower center",
        bbox_to_anchor=(0.5, 0.065),
        ncols=3,
        fontsize=9,
    )

    fig.text(
        0.5, 0.025,
        footer,
        ha="center",
        fontsize=8.5,
        color=MUTED,
    )

    return export_figure(fig, filename)


def plot_ecdf(data):
    fig, axes = create_figure(
        2, 2,
        width=10.0,
        height=7.8,
    )

    panels = [
        ("all", "All regimes"),
        ("normal", "Normal market"),
        ("volatile", "Volatile market"),
        ("dynamic_stress", "Dynamic stress"),
    ]

    for index, (environment, label) in enumerate(panels):
        ax = axes.flat[index]

        pooled = np.concatenate([
            select_costs(data, environment, i)
            for i in IDS
        ])

        lo, hi = np.quantile(
            pooled, [0.001, 0.999]
        )

        for config_id in IDS:
            costs = np.sort(
                select_costs(
                    data, environment, config_id
                )
            )

            probability = (
                np.arange(1, len(costs) + 1)
                / len(costs)
            )

            ax.step(
                costs,
                probability,
                where="post",
                **line_options(config_id),
            )

        ax.axvline(
            0,
            color=MUTED,
            linestyle=":",
            linewidth=0.8,
        )

        ax.axhline(
            0.95,
            color=MUTED,
            linestyle=":",
            linewidth=0.8,
        )

        ax.set_xlim(lo, hi)
        ax.set_ylim(0, 1.015)

        ax.yaxis.set_major_formatter(
            PercentFormatter(1.0)
        )

        format_axis(
            ax,
            title=f"({chr(97 + index)}) {label}",
            xlabel="Implementation shortfall (bps)",
            ylabel="Cumulative probability",
        )

    return finalize(
        fig,
        "Held-Out Execution Cost Distributions",
        "Synthetic markets | Buy and sell pooled descriptively | "
        "Horizontal display range: pooled 0.1–99.9 percentiles",
        "held_out_cost_distributions",
    )


def expected_shortfall(values, confidence=0.95):
    values = np.sort(
        np.asarray(values, dtype=float)
    )[::-1]

    mass = (1.0 - confidence) * len(values)

    if np.isclose(mass, round(mass)):
        mass = float(round(mass))

    whole = int(np.floor(mass))
    fraction = mass - whole

    total = values[:whole].sum()

    if fraction > 0:
        total += fraction * values[whole]

    return total / mass


def stratified_cvar(data, environment, config_id):
    group = data.loc[
        (data["environment"] == environment)
        & (data["config_id"] == config_id)
    ]

    estimates = [
        expected_shortfall(side["cost_bps"])
        for _, side in group.groupby("side")
    ]

    assert len(estimates) == 2

    return np.mean(estimates)


def plot_tail_risk(data):
    fig, axes = create_figure(
        2, 2,
        width=10.0,
        height=7.8,
    )

    panels = [
        ("all", "All regimes"),
        ("volatile", "Volatile market"),
        ("dynamic_stress", "Dynamic stress"),
    ]

    for index, (environment, label) in enumerate(panels):
        ax = axes.flat[index]

        pooled = np.concatenate([
            select_costs(data, environment, i)
            for i in IDS
        ])

        lo = max(
            0.0,
            np.quantile(pooled, 0.80),
        )

        hi = np.quantile(pooled, 0.9999)

        for config_id in IDS:
            costs = np.sort(
                select_costs(
                    data, environment, config_id
                )
            )

            thresholds = np.unique(costs)

            survival = (
                len(costs)
                - np.searchsorted(
                    costs, thresholds, side="right"
                )
            ) / len(costs)

            valid = (
                (thresholds >= lo)
                & (thresholds <= hi)
                & (survival > 0)
            )

            ax.step(
                thresholds[valid],
                survival[valid],
                where="post",
                **line_options(config_id),
            )

        ax.set_yscale("log")
        ax.set_ylim(1e-4, 0.30)
        ax.set_xlim(lo, hi)

        ax.set_yticks([
            0.10, 0.05, 0.01, 0.001, 0.0001
        ])

        ax.yaxis.set_major_formatter(
            PercentFormatter(1.0, decimals=2)
        )

        ax.axhline(
            0.05,
            color=MUTED,
            linestyle=":",
            linewidth=0.8,
        )

        format_axis(
            ax,
            title=f"({chr(97 + index)}) {label}",
            xlabel="Cost threshold (bps)",
            ylabel="Exceedance probability",
        )

    ax = axes[1, 1]

    x = np.arange(len(ENVIRONMENTS))
    width = 0.15

    for j, config_id in enumerate(IDS):
        values = [
            stratified_cvar(
                data, environment, config_id
            )
            for environment in ENVIRONMENTS
        ]

        ax.bar(
            x + (j - 2) * width,
            values,
            width=width,
            color=CONFIG_COLORS[config_id],
            zorder=3,
        )

    ax.set_xticks(x)

    ax.set_xticklabels([
        "Normal",
        "Volatile",
        "Illiquid",
        "Stressed",
        "Dynamic",
    ], rotation=20, ha="right")

    format_axis(
        ax,
        title="(d) Tail risk by regime",
        ylabel=r"Mean side-stratified CVaR$_{95}$ (bps)",
    )

    return finalize(
        fig,
        "Extreme Execution Risk: Held-Out Analysis",
        "Synthetic markets | Survival curves pool both sides | "
        "CVaR computed separately by side before averaging",
        "held_out_execution_tail_risk",
    )


def verify_cvar(data):
    archive = pd.read_csv(
        "research/archive/stage8_held_out/"
        "validation_strategy_summary.csv"
    ).set_index("config_id")

    for config_id in IDS:
        estimate = np.mean([
            stratified_cvar(
                data, environment, config_id
            )
            for environment in ENVIRONMENTS
        ])

        expected = archive.loc[
            config_id, "cvar_95"
        ]

        np.testing.assert_allclose(
            estimate,
            expected,
            atol=1e-6,
            rtol=1e-10,
        )

        print(
            f"PASS: ID {config_id} CVaR reconciled "
            f"({estimate:.6f} bps)"
        )


def main():
    data = load_data()

    verify_cvar(data)

    paths = [
        *plot_ecdf(data),
        *plot_tail_risk(data),
    ]

    for path in paths:
        assert path.stat().st_size > 0

        print(
            f"PASS: {path.name} "
            f"({path.stat().st_size / 1024:.1f} KiB)"
        )


if __name__ == "__main__":
    main()
