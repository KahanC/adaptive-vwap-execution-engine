"""Matched strategy ablation and development optimization diagnostics."""

import numpy as np
import matplotlib.pyplot as plt

from matplotlib.ticker import MaxNLocator, FormatStrFormatter

from research.visualization.plot_optimization import load_data
from research.visualization.style import (
    configure_style,
    export_figure,
    INK,
    MUTED,
)

BLUE = "#0072B2"
ORANGE = "#D55E00"
SKY = "#56B4E9"
GREEN = "#009E73"
GOLD = "#E69F00"
GRAY = "#8492A2"

ABLATION_IDS = [130, 182, 140, 192]
ABLATION_LABELS = [
    "Neither",
    "Feedback\nonly",
    "Urgency\nonly",
    "Both",
]
ABLATION_COLORS = [GRAY, SKY, GOLD, GREEN]

PRIMARY_ID = 229
PENALTY = 100.0
RISK_WEIGHT = 0.05


def save(fig, name):
    paths = export_figure(fig, name)

    for path in paths:
        assert path.exists()
        assert path.stat().st_size > 1000

        print(
            f"PASS: {path.name} "
            f"({path.stat().st_size / 1024:.1f} KiB)"
        )


def footer(fig, text):
    fig.text(
        0.5, 0.018, text,
        ha="center",
        fontsize=10,
        color=MUTED,
    )


def panel(ax, title, ylabel):
    ax.set_title(title, loc="left", fontweight="bold")
    ax.set_ylabel(ylabel)
    ax.yaxis.set_major_locator(MaxNLocator(nbins=5))
    ax.set_axisbelow(True)


def validate_ablation(initial):
    data = (
        initial.set_index("config_id")
        .loc[ABLATION_IDS]
        .reset_index()
    )

    assert len(data) == 4
    assert (data.n == 1000).all()

    for column in [
        "alpha",
        "beta",
        "reference_liquidity",
        "min_adjustment",
        "max_adjustment",
        "terminal_urgency",
    ]:
        assert data[column].nunique() == 1, column

    np.testing.assert_allclose(
        data.feedback, [0, 4, 0, 4]
    )

    np.testing.assert_allclose(
        data.urgency, [0, 0, 4, 4]
    )

    # The urgency exponent is inactive when urgency is zero.
    assert data.loc[data.urgency > 0, "power"].nunique() == 1

    expected = (
        data.mean_cost_bps
        + PENALTY * data.mean_excess_fraction
        + RISK_WEIGHT * data.cvar_95
    )

    np.testing.assert_allclose(
        expected,
        data.risk_adjusted_objective,
        rtol=1e-9,
        atol=1e-9,
    )

    print("PASS: Four matched ablation configurations")
    print("PASS: Inactive urgency exponent accounted for")
    print("PASS: Ablation objective decomposition reconciled")

    return data


def ablation_bar(ax, data, metric, title, ylabel, decimals):
    values = data[metric].to_numpy()

    bars = ax.bar(
        np.arange(4),
        values,
        width=0.65,
        color=ABLATION_COLORS,
        zorder=3,
    )

    ax.bar_label(
        bars,
        labels=[f"{v:,.{decimals}f}" for v in values],
        padding=5,
        fontsize=11,
    )

    ax.set_xticks(np.arange(4), ABLATION_LABELS)
    ax.set_ylim(0, max(values) * 1.19)

    panel(ax, title, ylabel)


def plot_ablation(initial):
    data = validate_ablation(initial)

    fig, axes = plt.subplots(
        3, 2,
        figsize=(13, 12),
    )

    fig.subplots_adjust(
        left=0.09,
        right=0.97,
        top=0.87,
        bottom=0.11,
        hspace=0.52,
        wspace=0.28,
    )

    fig.suptitle(
        "Adaptive Execution: Strategy Ablation",
        fontsize=23,
        fontweight="bold",
        y=0.965,
    )

    fig.text(
        0.5, 0.922,
        "Matched feedback and urgency enhancements",
        ha="center",
        fontsize=13,
        color=MUTED,
    )

    specifications = [
        (
            "mean_cost_bps",
            "(a) Implementation shortfall",
            "Mean cost (bps)", 3,
        ),
        (
            "completion_pct",
            "(b) Execution completion",
            "Completion (%)", 2,
        ),
        (
            "excess_shares",
            "(c) Excess unexecuted inventory",
            "Mean excess residual (shares)", 1,
        ),
        (
            "cvar_95",
            "(d) Execution tail risk",
            r"Mean stratified CVaR$_{95}$ (bps)", 2,
        ),
        (
            "risk_adjusted_objective",
            "(e) Composite objective",
            "Composite objective (bps)", 3,
        ),
    ]

    for ax, specification in zip(
        axes.flat, specifications
    ):
        ablation_bar(ax, data, *specification)

    axes[0, 1].set_ylim(0, 100)

    ax = axes[2, 1]
    x = np.arange(4)

    cost = data.mean_cost_bps.to_numpy()
    inventory = (
        PENALTY * data.mean_excess_fraction.to_numpy()
    )
    risk = RISK_WEIGHT * data.cvar_95.to_numpy()

    ax.bar(
        x, cost,
        width=0.65,
        color=BLUE,
        label="Mean cost",
        zorder=3,
    )

    ax.bar(
        x, inventory,
        bottom=cost,
        width=0.65,
        color=GOLD,
        label="Excess-inventory penalty",
        zorder=3,
    )

    ax.bar(
        x, risk,
        bottom=cost + inventory,
        width=0.65,
        color=GREEN,
        label="Tail-risk penalty",
        zorder=3,
    )

    ax.set_xticks(x, ABLATION_LABELS)
    ax.set_ylim(0, max(cost + inventory + risk) * 1.15)

    panel(
        ax,
        "(f) Objective decomposition",
        "Objective contribution (bps)",
    )

    ax.legend(
        loc="upper center",
        bbox_to_anchor=(0.5, -0.24),
        ncol=3,
        fontsize=9,
    )

    footer(
        fig,
        "Development data only | 1,000 seeds per regime | "
        "Matched pre-refinement configurations | "
        "Inventory penalty = 100 bps; risk weight = 0.05",
    )

    save(fig, "development_strategy_ablation")

    reduction = 100 * (
        1 - data.risk_adjusted_objective.iloc[-1]
        / data.risk_adjusted_objective.iloc[0]
    )

    excess_reduction = 100 * (
        1 - data.excess_shares.iloc[-1]
        / data.excess_shares.iloc[0]
    )

    print(f"Combined objective reduction: {reduction:.4f}%")
    print(f"Excess inventory reduction: {excess_reduction:.4f}%")


def matched_refinement(refined):
    data = refined.loc[
        (refined.config_id >= 0)
        & np.isclose(refined.alpha, 0.5)
        & np.isclose(refined.beta, 0)
        & np.isclose(refined.reference_liquidity, 200)
        & np.isclose(refined.power, 0.5)
        & np.isclose(refined.min_adjustment, 0.25)
        & np.isclose(refined.max_adjustment, 2)
        & np.isclose(refined.terminal_urgency, 1)
        & refined.feedback.isin([4, 8, 16])
        & refined.urgency.isin([4, 8, 16])
    ].copy()

    assert len(data) == 9
    assert not data.duplicated(
        ["feedback", "urgency"]
    ).any()

    assert PRIMARY_ID in data.config_id.to_numpy()

    print("PASS: Nine matched refinement configurations")

    return data


def plot_diagnostics(initial, refined):
    data = matched_refinement(refined)

    objective = "risk_adjusted_objective"

    ranked = (
        refined.loc[refined.config_id >= 0]
        .sort_values(objective)
        .head(9)
        .copy()
    )

    assert ranked.config_id.iloc[0] == PRIMARY_ID

    best = ranked[objective].iloc[0]

    ranked["objective_gap"] = (
        ranked[objective] - best
    )

    assert (ranked.objective_gap >= 0).all()

    fig, axes = plt.subplots(
        2, 2,
        figsize=(13, 9.5),
    )

    fig.subplots_adjust(
        left=0.11,
        right=0.97,
        top=0.85,
        bottom=0.13,
        hspace=0.43,
        wspace=0.30,
    )

    fig.suptitle(
        "Adaptive Execution: Optimization Diagnostics",
        fontsize=23,
        fontweight="bold",
        y=0.965,
    )

    fig.text(
        0.5, 0.92,
        "Local parameter sensitivity and boundary refinement",
        ha="center",
        fontsize=13,
        color=MUTED,
    )

    # (a) Near-optimal parameter plateau.
    ax = axes[0, 0]

    y = np.arange(len(ranked))
    gaps = ranked.objective_gap.to_numpy()

    colors = [
        GREEN if i == PRIMARY_ID else GRAY
        for i in ranked.config_id
    ]

    ax.barh(
        y, gaps,
        color=colors,
        height=0.6,
        zorder=3,
    )

    ax.scatter(
        [0], [0],
        marker="D",
        color=GREEN,
        s=55,
        zorder=5,
        clip_on=False,
    )

    ax.set_yticks(
        y,
        [f"ID {i}" for i in ranked.config_id],
    )

    ax.invert_yaxis()
    ax.set_xlim(0, max(gaps) * 1.42)
    ax.grid(axis="y", visible=False)
    ax.grid(axis="x", visible=True)

    for yi, gap in zip(y, gaps):
        ax.annotate(
            f"{gap:.6f}",
            (gap, yi),
            xytext=(5, 0),
            textcoords="offset points",
            va="center",
            fontsize=10,
        )

    ax.set_title(
        "(a) Near-optimal parameter plateau",
        loc="left",
        fontweight="bold",
    )

    ax.set_xlabel("Objective gap from ID 229 (bps)")

    # (b) Progressive urgency response.
    ax = axes[0, 1]

    for feedback, color, marker in zip(
        [4, 8, 16],
        [SKY, GOLD, GREEN],
        ["o", "s", "D"],
    ):
        subset = (
            data.loc[data.feedback == feedback]
            .sort_values("urgency")
        )

        ax.plot(
            subset.urgency,
            subset[objective],
            marker=marker,
            color=color,
            label=rf"$\eta={feedback}$",
            linewidth=2,
            markersize=6,
        )

    ax.set_xticks([4, 8, 16])
    ax.set_xlabel(r"Urgency strength $\kappa$")

    panel(
        ax,
        "(b) Progressive urgency response",
        "Composite objective (bps)",
    )

    ax.legend(title="Feedback strength")

    # (c) Inventory feedback sensitivity.
    ax = axes[1, 0]

    for urgency, color, marker in zip(
        [4, 8, 16],
        [SKY, GOLD, GREEN],
        ["o", "s", "D"],
    ):
        subset = (
            data.loc[data.urgency == urgency]
            .sort_values("feedback")
        )

        ax.plot(
            subset.feedback,
            subset.excess_shares,
            marker=marker,
            color=color,
            label=rf"$\kappa={urgency}$",
            linewidth=2,
            markersize=6,
        )

    ax.set_xticks([4, 8, 16])
    ax.set_xlabel(r"Inventory feedback strength $\eta$")

    panel(
        ax,
        "(c) Inventory feedback sensitivity",
        "Mean excess residual (shares)",
    )

    ax.legend(title="Urgency strength")

    # (d) Objective improvement after boundary refinement.
    ax = axes[1, 1]

    before = initial.loc[
        initial.config_id >= 0, objective
    ].min()

    after = refined.loc[
        refined.config_id >= 0, objective
    ].min()

    vwap = refined.loc[
        refined.config_id == -1, objective
    ].item()

    assert after <= before

    values = [vwap, before, after]

    bars = ax.bar(
        np.arange(3),
        values,
        width=0.62,
        color=[BLUE, GRAY, GREEN],
        zorder=3,
    )

    ax.bar_label(
        bars,
        labels=[f"{v:.3f}" for v in values],
        padding=5,
        fontsize=12,
    )

    ax.set_xticks(
        np.arange(3),
        ["VWAP", "Initial\nsearch", "Refined\nsearch"],
    )

    ax.set_ylim(0, max(values) * 1.22)

    panel(
        ax,
        "(d) Boundary refinement improvement",
        "Composite objective (bps)",
    )

    improvement = 100 * (1 - after / before)

    ax.text(
        0.5, 0.94,
        f"Refinement improvement: {improvement:.2f}%",
        transform=ax.transAxes,
        ha="center",
        color=GREEN,
        fontweight="bold",
        fontsize=11,
    )

    footer(
        fig,
        "Development data only | 1,000 seeds per regime | "
        "Matched sensitivity: alpha = 0.5, beta = 0, "
        "reference liquidity = 200, p = 0.5",
    )

    save(fig, "development_optimization_diagnostics")

    print(
        "Top-nine relative objective spread: "
        f"{100 * gaps.max() / best:.6f}%"
    )

    print(f"Initial search objective: {before:.6f}")
    print(f"Refined search objective: {after:.6f}")
    print(f"Refinement improvement: {improvement:.4f}%")


def main():
    configure_style()

    plt.rcParams.update({
        "font.size": 12,
        "axes.titlesize": 14,
        "axes.labelsize": 12,
        "xtick.labelsize": 11,
        "ytick.labelsize": 11,
        "legend.fontsize": 10,
        "axes.titleweight": "bold",
    })

    initial, refined = load_data()

    plot_ablation(initial)
    plot_diagnostics(initial, refined)

    print("PASS: Final development diagnostics complete")


if __name__ == "__main__":
    main()
