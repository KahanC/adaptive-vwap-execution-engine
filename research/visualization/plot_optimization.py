from pathlib import Path
import sys

PROJECT_ROOT = Path(__file__).resolve().parents[2]

if str(PROJECT_ROOT) not in sys.path:
    sys.path.insert(0, str(PROJECT_ROOT))

from scripts.normalize_svg import normalize

import matplotlib
matplotlib.use("Agg")

import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

from matplotlib.lines import Line2D
from matplotlib.colors import Normalize
from matplotlib.ticker import FuncFormatter


ROOT = Path("research/archive")
OUTPUT = Path("figures")

BLUE = "#0072B2"
ORANGE = "#D55E00"
SKY = "#56B4E9"
GREEN = "#009E73"
GOLD = "#E69F00"
GRAY = "#8492A2"
INK = "#202428"

plt.rcParams.update({
    "font.family": "STIXGeneral",
    "mathtext.fontset": "stix",
    "font.size": 12,
    "axes.titlesize": 14,
    "axes.titleweight": "bold",
    "axes.labelsize": 12,
    "axes.spines.top": False,
    "axes.spines.right": False,
    "axes.edgecolor": INK,
    "axes.linewidth": 0.8,
    "axes.grid": True,
    "axes.axisbelow": True,
    "grid.color": "#DDE2E6",
    "grid.alpha": 0.7,
    "grid.linewidth": 0.6,
    "legend.frameon": False,
    "figure.facecolor": "white",
    "axes.facecolor": "white",
    "savefig.facecolor": "white",
    "savefig.dpi": 300,
    "pdf.fonttype": 42,
    "svg.fonttype": "path",
})


def load_data():
    initial = pd.read_csv(
        ROOT / "stage8_enhanced_development"
        / "enhanced_parameter_summary.csv"
    )

    refined = pd.read_csv(
        ROOT / "stage8_boundary_refinement"
        / "combined_parameter_summary.csv"
    )

    assert len(initial) == 197
    assert len(refined) == 248
    assert initial.config_id.is_unique
    assert refined.config_id.is_unique
    assert set(initial.config_id).issubset(
        set(refined.config_id)
    )
    assert (refined.n == 1000).all()

    metrics = [
        "mean_cost_bps",
        "mean_excess_fraction",
        "excess_shares",
        "cvar_95",
        "completion_pct",
        "risk_adjusted_objective",
    ]

    assert np.isfinite(
        refined[metrics].to_numpy()
    ).all()

    assert (refined.excess_shares >= 0).all()

    np.testing.assert_allclose(
        refined.excess_shares,
        refined.mean_excess_fraction * 50000,
        rtol=1e-8,
        atol=1e-8,
    )

    expected = (
        refined.mean_cost_bps
        + 100 * refined.mean_excess_fraction
        + 0.05 * refined.cvar_95
    )

    np.testing.assert_allclose(
        refined.risk_adjusted_objective,
        expected,
        rtol=1e-9,
        atol=1e-9,
    )

    assert refined.loc[
        refined.risk_adjusted_objective.idxmin(),
        "config_id"
    ] == 229

    print("PASS: Development archives validated")
    print("PASS: 248 unique configurations")
    print("PASS: Composite objective reconciled")
    print("PASS: Frozen primary candidate reproduced")

    return initial, refined


def pareto_mask(values):
    values = np.asarray(values, dtype=float)
    efficient = np.ones(len(values), dtype=bool)

    for i, point in enumerate(values):
        dominates = (
            np.all(values <= point, axis=1)
            & np.any(values < point, axis=1)
        )
        efficient[i] = not dominates.any()

    return efficient


def save_figure(fig, name):
    OUTPUT.mkdir(parents=True, exist_ok=True)

    for extension in ("png", "pdf", "svg"):
        path = OUTPUT / f"{name}.{extension}"

        fig.savefig(
            path,
            bbox_inches="tight",
            pad_inches=0.18,
        )

        if extension == "svg":
            normalize(path)

        assert path.stat().st_size > 1000

        print(
            f"PASS: {path.name} "
            f"({path.stat().st_size / 1024:.1f} KiB)"
        )

    plt.close(fig)


def footer(fig, message):
    fig.text(
        0.5, 0.018, message,
        ha="center",
        color="#526078",
        fontsize=10,
    )


def parameter_slice(data, alpha):
    return data.loc[
        (data.config_id >= 0)
        & np.isclose(data.alpha, alpha)
        & np.isclose(data.beta, 0)
        & np.isclose(data.reference_liquidity, 200)
        & np.isclose(data.power, 0.5)
        & np.isclose(data.min_adjustment, 0.25)
        & np.isclose(data.max_adjustment, 2)
        & np.isclose(data.terminal_urgency, 1)
    ].copy()


def heatmap(ax, data, metric, title, norm, cmap):
    assert not data.empty

    assert not data.duplicated(
        ["feedback", "urgency"]
    ).any(), "Ambiguous parameter slice"

    matrix = data.pivot(
        index="feedback",
        columns="urgency",
        values=metric,
    ).sort_index().sort_index(axis=1)

    values = matrix.to_numpy()

    image = ax.imshow(
        np.ma.masked_invalid(values),
        origin="lower",
        aspect="auto",
        cmap=cmap,
        norm=norm,
    )

    ax.grid(False)
    ax.set_title(title, loc="left", pad=12)

    ax.set_xticks(
        np.arange(len(matrix.columns)),
        [f"{v:g}" for v in matrix.columns],
    )

    ax.set_yticks(
        np.arange(len(matrix.index)),
        [f"{v:g}" for v in matrix.index],
    )

    ax.set_xlabel("Urgency strength")
    ax.set_ylabel("Inventory feedback strength")

    for i in range(values.shape[0]):
        for j in range(values.shape[1]):
            value = values[i, j]

            if not np.isfinite(value):
                ax.text(
                    j, i, "—",
                    ha="center",
                    va="center",
                    color=GRAY,
                )
                continue

            r, g, b, _ = image.cmap(norm(value))
            luminance = (
                0.2126 * r
                + 0.7152 * g
                + 0.0722 * b
            )

            ax.text(
                j, i, f"{value:.3f}" if metric == "risk_adjusted_objective" else f"{value:.2f}",
                ha="center",
                va="center",
                fontsize=10,
                color="white" if luminance < 0.48 else INK,
            )

    primary = data.loc[data.config_id == 229]

    if not primary.empty:
        row = primary.iloc[0]
        i = matrix.index.get_loc(row.feedback)
        j = matrix.columns.get_loc(row.urgency)

        ax.add_patch(
            plt.Rectangle(
                (j - 0.5, i - 0.5),
                1, 1,
                fill=False,
                edgecolor=INK,
                linewidth=2.2,
            )
        )

    return image


def plot_sensitivity(data):
    alphas = [0.25, 0.5, 1.0]
    slices = [
        parameter_slice(data, alpha)
        for alpha in alphas
    ]

    for alpha, subset in zip(alphas, slices):
        assert not subset.empty
        print(
            f"PASS: Alpha {alpha:g} sensitivity slice "
            f"({len(subset)} evaluated points)"
        )

    pooled = pd.concat(slices, ignore_index=True)

    metrics = [
        (
            "risk_adjusted_objective",
            "Composite objective (bps)",
        ),
        (
            "cvar_95",
            r"Mean stratified CVaR$_{95}$ (bps)",
        ),
    ]

    fig, axes = plt.subplots(
        2, 3,
        figsize=(16, 10),
    )

    fig.subplots_adjust(
        left=0.07,
        right=0.88,
        bottom=0.16,
        top=0.85,
        wspace=0.38,
        hspace=0.48,
    )

    fig.suptitle(
        "Adaptive Execution: Parameter Sensitivity",
        fontsize=22,
        fontweight="bold",
        y=0.97,
    )

    fig.text(
        0.5, 0.925,
        r"Fixed urgency exponent $p=0.5$"
        r"  |  Reference liquidity = 200 shares"
        r"  |  $\beta=0$",
        ha="center",
        fontsize=13,
        color="#526078",
    )

    for row, (metric, label) in enumerate(metrics):
        norm = Normalize(
            vmin=pooled[metric].min(),
            vmax=pooled[metric].max(),
        )

        for col, (alpha, subset) in enumerate(
            zip(alphas, slices)
        ):
            panel = chr(97 + row * 3 + col)

            image = heatmap(
                axes[row, col],
                subset,
                metric,
                rf"({panel}) $\alpha={alpha:g}$",
                norm,
                "viridis_r",
            )

        cbar = fig.colorbar(
            image,
            ax=axes[row, :].tolist(),
            fraction=0.025,
            pad=0.035,
        )

        cbar.set_label(label)
        cbar.outline.set_linewidth(0.6)

    fig.text(
        0.5, 0.055,
        "Lower values are preferred | "
        "Outlined cell = frozen primary candidate (ID 229)",
        ha="center",
        fontsize=11,
    )

    footer(
        fig,
        "Development data only | 1,000 seeds per regime | "
        "Discrete evaluated combinations; no interpolation",
    )

    save_figure(fig, "development_parameter_sensitivity")


def highlight(ax, data, x, y):
    styles = {
        -1: (BLUE, "s"),
        -2: (ORANGE, "X"),
        65: (SKY, "^"),
        192: (GRAY, "P"),
        229: (GREEN, "D"),
        120: (GOLD, "o"),
    }

    for config_id, (color, marker) in styles.items():
        row = data.loc[data.config_id == config_id].iloc[0]

        ax.scatter(
            row[x],
            row[y],
            color=color,
            marker=marker,
            s=85,
            edgecolor="white",
            linewidth=0.7,
            zorder=6,
        )


def tradeoff(ax, data, x, y, title, xlabel, ylabel):
    ax.scatter(
        data[x],
        data[y],
        color=GRAY,
        alpha=0.35,
        s=20,
        linewidth=0,
        label="Evaluated configurations",
    )

    efficient = pareto_mask(
        data[[x, y]].to_numpy()
    )

    front = data.loc[efficient].sort_values(x)

    ax.plot(
        front[x],
        front[y],
        color=GREEN,
        linewidth=1.4,
        linestyle="--",
        zorder=3,
    )

    ax.scatter(
        front[x],
        front[y],
        facecolor="none",
        edgecolor=GREEN,
        s=42,
        linewidth=0.9,
        zorder=4,
    )

    highlight(ax, data, x, y)

    ax.set_xscale("symlog", linthresh=10)
    ax.set_title(title, loc="left", pad=12)
    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)

    print(
        f"PASS: {title} — "
        f"{efficient.sum()} two-objective efficient points"
    )


def plot_pareto(initial, data):
    fig, axes = plt.subplots(
        2, 2,
        figsize=(14, 11),
    )

    fig.subplots_adjust(
        left=0.09,
        right=0.96,
        top=0.87,
        bottom=0.17,
        hspace=0.48,
        wspace=0.30,
    )

    fig.suptitle(
        "Adaptive Execution: Multi-Objective Optimization",
        fontsize=22,
        fontweight="bold",
        y=0.97,
    )

    fig.text(
        0.5, 0.925,
        "Development search and boundary refinement",
        ha="center",
        fontsize=13,
        color="#526078",
    )

    tradeoff(
        axes[0, 0],
        data,
        "excess_shares",
        "mean_cost_bps",
        "(a) Cost–completion trade-off",
        "Mean excess residual (shares; symlog scale)",
        "Mean implementation shortfall (bps)",
    )

    tradeoff(
        axes[0, 1],
        data,
        "excess_shares",
        "cvar_95",
        "(b) Risk–completion trade-off",
        "Mean excess residual (shares; symlog scale)",
        r"Mean stratified CVaR$_{95}$ (bps)",
    )

    ax = axes[1, 0]

    efficient = pareto_mask(
        data[[
            "mean_cost_bps",
            "excess_shares",
            "cvar_95",
        ]].to_numpy()
    )

    ax.scatter(
        data.mean_cost_bps,
        data.cvar_95,
        s=20,
        color=GRAY,
        alpha=0.30,
        linewidth=0,
    )

    front = data.loc[efficient]

    ax.scatter(
        front.mean_cost_bps,
        front.cvar_95,
        s=48,
        facecolor="none",
        edgecolor=GREEN,
        linewidth=1,
    )

    highlight(
        ax, data,
        "mean_cost_bps",
        "cvar_95",
    )

    ax.set_title(
        "(c) Three-objective efficient set",
        loc="left",
        pad=12,
    )

    ax.set_xlabel("Mean implementation shortfall (bps)")
    ax.set_ylabel(r"Mean stratified CVaR$_{95}$ (bps)")

    print(
        f"PASS: {efficient.sum()} "
        "three-objective efficient configurations"
    )

    ax = axes[1, 1]

    penalties = np.array([0, 25, 50, 100, 200, 500])

    def objectives(frame):
        return np.column_stack([
            frame.mean_cost_bps
            + penalty * frame.mean_excess_fraction
            + 0.05 * frame.cvar_95
            for penalty in penalties
        ])

    initial_scores = objectives(initial)
    combined_scores = objectives(data)

    ax.plot(
        penalties,
        initial_scores.min(axis=0),
        color=GRAY,
        marker="o",
        linewidth=1.8,
        label="Initial search minimum",
    )

    ax.plot(
        penalties,
        combined_scores.min(axis=0),
        color=GREEN,
        marker="D",
        linewidth=2,
        label="Refined search minimum",
    )

    vwap = data.loc[data.config_id == -1]

    ax.plot(
        penalties,
        objectives(vwap)[0],
        color=BLUE,
        linestyle="--",
        linewidth=1.6,
        label="VWAP control",
    )

    ax.axvline(
        100,
        color=INK,
        linestyle=":",
        linewidth=1,
    )

    ax.set_title(
        "(d) Boundary refinement improvement",
        loc="left",
        pad=12,
    )

    ax.set_xlabel("Excess-inventory penalty (bps)")
    ax.set_ylabel("Minimum composite objective (bps)")
    ax.legend(fontsize=10, loc="best")

    assert np.all(
        combined_scores.min(axis=0)
        <= initial_scores.min(axis=0) + 1e-9
    )

    print("PASS: Refined objective envelope validated")

    handles = [
        Line2D(
            [0], [0], marker="s", color=BLUE,
            linestyle="none", label="VWAP",
        ),
        Line2D(
            [0], [0], marker="X", color=ORANGE,
            linestyle="none", label="Original causal",
        ),
        Line2D(
            [0], [0], marker="^", color=SKY,
            linestyle="none", label="Calibrated causal",
        ),
        Line2D(
            [0], [0], marker="P", color=GRAY,
            linestyle="none", label="Pre-refinement winner",
        ),
        Line2D(
            [0], [0], marker="D", color=GREEN,
            linestyle="none", label="Primary candidate",
        ),
        Line2D(
            [0], [0], marker="o", color=GOLD,
            linestyle="none", label="Dominance candidate",
        ),
        Line2D(
            [0], [0], marker="o",
            markerfacecolor="none",
            markeredgecolor=GREEN,
            color=GREEN,
            linestyle="none",
            label="Pareto-efficient point",
        ),
        Line2D(
            [0], [0], marker="o", color=GRAY,
            alpha=0.4,
            linestyle="none",
            label="Evaluated configuration",
        ),
    ]

    fig.legend(
        handles=handles,
        loc="lower center",
        bbox_to_anchor=(0.5, 0.055),
        ncol=4,
        fontsize=10,
    )

    footer(
        fig,
        "Development data only | 248 configurations | "
        "1,000 seeds per regime | "
        "Pareto efficiency is descriptive, not statistical",
    )

    save_figure(fig, "development_pareto_optimization")


def main():
    initial, data = load_data()
    plot_sensitivity(data)
    plot_pareto(initial, data)

    print("PASS: Optimization visualization complete")


if __name__ == "__main__":
    main()
