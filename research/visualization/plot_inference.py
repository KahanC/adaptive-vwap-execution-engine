"""Held-out statistical inference and regime robustness figures."""

import numpy as np
import pandas as pd

from .style import (
    ARCHIVE_DIR,
    CONFIG_COLORS,
    CONFIG_LABELS,
    REGIME_LABELS,
    REGIME_ORDER,
    INK,
    MUTED,
    configure_style,
    export_figure,
    zero_reference,
)

import matplotlib.pyplot as plt
from matplotlib.colors import TwoSlopeNorm
from matplotlib.ticker import MaxNLocator


SOURCE = ARCHIVE_DIR / "stage8_held_out"

ORDER = [229, 217, 247, 192, 120, 117, 55, 52, 65, -2]

LABELS = {
    229: "229 | Primary",
    217: "217 | Lower feedback",
    247: "247 | Lower penalty",
    192: "192 | Pre-refinement",
    120: "120 | Dominance",
    117: "117 | Inventory only",
    55: "55 | Low sensitivity",
    52: "52 | Simplified",
    65: "65 | Calibrated",
    -2: "Original causal",
}

METRICS = [
    (
        "cost_delta_bps",
        "Implementation shortfall",
        "Cost difference (bps)",
        1.0,
    ),
    (
        "excess_delta_fraction",
        "Excess unexecuted inventory",
        "Excess residual difference (shares)",
        50000.0,
    ),
    (
        "cvar95_delta_bps",
        "Execution tail risk",
        r"$\Delta$CVaR$_{95}$ (bps)",
        1.0,
    ),
    (
        "objective_delta",
        "Composite objective",
        "Objective difference (bps)",
        1.0,
    ),
]


def candidate_color(config_id):
    return CONFIG_COLORS.get(config_id, "#8291A3")


def load_inputs():
    paired = pd.read_csv(
        SOURCE / "validation_paired_bootstrap.csv"
    )

    regimes = pd.read_csv(
        SOURCE / "validation_regime_comparisons.csv"
    )

    dominance = pd.read_csv(
        SOURCE / "validation_dominance_tests.csv"
    )

    assert len(paired) == 10
    assert len(regimes) == 50
    assert len(dominance) == 4

    assert set(paired.config_id) == set(ORDER)
    assert set(regimes.config_id) == set(ORDER)
    assert set(regimes.environment) == set(REGIME_ORDER)

    assert not paired.config_id.duplicated().any()

    assert not regimes.duplicated(
        ["config_id", "environment"]
    ).any()

    assert regimes["n"].eq(10000).all()

    for metric, _, _, _ in METRICS:
        values = paired[
            [
                metric,
                f"{metric}_ci_lower",
                f"{metric}_ci_upper",
            ]
        ].to_numpy()

        assert np.isfinite(values).all()
        assert (values[:, 1] <= values[:, 0]).all()
        assert (values[:, 0] <= values[:, 2]).all()

    assert np.isfinite(
        regimes.select_dtypes(include="number").to_numpy()
    ).all()

    print("PASS: Held-out statistical inputs validated")
    print("PASS: Ten candidates and fifty regime comparisons")
    print("PASS: All bootstrap intervals validated")

    return paired, regimes, dominance


def plot_forest(paired):
    configure_style()

    data = paired.set_index("config_id").loc[ORDER]
    positions = np.arange(len(ORDER))

    fig, axes = plt.subplots(
        2, 2,
        figsize=(11.5, 8.2),
    )

    fig.subplots_adjust(
        left=0.20,
        right=0.97,
        top=0.87,
        bottom=0.13,
        hspace=0.42,
        wspace=0.22,
    )

    fig.suptitle(
        "Held-Out Statistical Inference",
        fontsize=17,
        y=0.97,
    )

    fig.text(
        0.5, 0.925,
        "Paired differences relative to conventional VWAP",
        ha="center",
        color=MUTED,
        fontsize=11,
    )

    for index, (ax, metric_spec) in enumerate(
        zip(axes.flat, METRICS)
    ):
        metric, title, xlabel, scale = metric_spec

        means = data[metric].to_numpy() * scale
        lower = data[f"{metric}_ci_lower"].to_numpy() * scale
        upper = data[f"{metric}_ci_upper"].to_numpy() * scale

        ax.axhspan(
            -0.5, 0.5,
            color="#009E73",
            alpha=0.055,
            zorder=0,
        )

        zero_reference(ax, vertical=True)

        for i, config_id in enumerate(ORDER):
            ax.errorbar(
                means[i],
                positions[i],
                xerr=[
                    [means[i] - lower[i]],
                    [upper[i] - means[i]],
                ],
                fmt="D" if config_id == 229 else "o",
                color=candidate_color(config_id),
                markersize=5.8 if config_id == 229 else 4.5,
                elinewidth=1.4,
                capsize=2.8,
                zorder=3,
            )

        ax.set_yticks(positions)

        if index % 2 == 0:
            ax.set_yticklabels([LABELS[c] for c in ORDER])
        else:
            ax.tick_params(axis="y", labelleft=False)

        ax.set_ylim(len(ORDER) - 0.5, -0.5)
        ax.set_xlabel(xlabel)

        ax.set_title(
            f"({chr(97 + index)}) {title}",
            loc="left",
        )

        ax.xaxis.set_major_locator(MaxNLocator(5))
        ax.grid(False, axis="y")
        ax.grid(True, axis="x", alpha=0.55)

        ax.margins(x=0.12)

    fig.text(
        0.5, 0.065,
        "Negative differences favor the candidate in every panel.",
        ha="center",
        fontsize=10,
        color=INK,
    )

    fig.text(
        0.5, 0.032,
        "Synthetic markets | 10,000 held-out seeds | "
        "2,000 paired bootstrap replications | "
        "Pointwise 95% intervals",
        ha="center",
        fontsize=9,
        color=MUTED,
    )

    paths = export_figure(
        fig,
        "held_out_statistical_inference",
    )

    for path in paths:
        print(
            f"PASS: {path.name} "
            f"({path.stat().st_size / 1024:.1f} KiB)"
        )


def plot_regimes(regimes):
    configure_style()

    specs = [
        (
            "cost_delta_bps",
            "Implementation shortfall",
            "Cost difference (bps)",
            False,
            3,
        ),
        (
            "completion_delta_pp",
            "Execution completion",
            "Completion difference (pp)",
            True,
            3,
        ),
        (
            "cvar95_delta_bps",
            "Execution tail risk",
            r"$\Delta$CVaR$_{95}$ (bps)",
            False,
            2,
        ),
        (
            "objective_delta",
            "Composite objective",
            "Objective difference (bps)",
            False,
            3,
        ),
    ]

    fig, axes = plt.subplots(
        2, 2,
        figsize=(12.5, 9.2),
    )

    fig.subplots_adjust(
        left=0.18,
        right=0.96,
        top=0.88,
        bottom=0.13,
        hspace=0.48,
        wspace=0.28,
    )

    fig.suptitle(
        "Adaptive Execution: Regime Robustness",
        fontsize=17,
        y=0.97,
    )

    fig.text(
        0.5, 0.925,
        "Held-out performance differences relative to VWAP",
        ha="center",
        fontsize=11,
        color=MUTED,
    )

    for index, (ax, spec) in enumerate(
        zip(axes.flat, specs)
    ):
        metric, title, units, positive_better, precision = spec

        matrix = (
            regimes.pivot(
                index="config_id",
                columns="environment",
                values=metric,
            )
            .reindex(index=ORDER, columns=REGIME_ORDER)
            .to_numpy()
        )

        assert matrix.shape == (10, 5)
        assert np.isfinite(matrix).all()

        limit = max(np.abs(matrix).max(), 1e-12)

        norm = TwoSlopeNorm(
            vmin=-limit,
            vcenter=0.0,
            vmax=limit,
        )

        cmap = "RdYlGn" if positive_better else "RdYlGn_r"

        image = ax.imshow(
            matrix,
            cmap=cmap,
            norm=norm,
            aspect="auto",
            interpolation="nearest",
        )

        ax.set_xticks(np.arange(len(REGIME_ORDER)))

        ax.set_xticklabels(
            [
                REGIME_LABELS[r].replace(" ", "\n")
                for r in REGIME_ORDER
            ],
            fontsize=9,
        )

        ax.set_yticks(np.arange(len(ORDER)))

        if index % 2 == 0:
            ax.set_yticklabels(
                [LABELS[c] for c in ORDER],
                fontsize=9,
            )
        else:
            ax.tick_params(axis="y", labelleft=False)

        for row in range(matrix.shape[0]):
            for col in range(matrix.shape[1]):
                value = matrix[row, col]

                rgba = image.cmap(image.norm(value))
                luminance = (
                    0.2126 * rgba[0]
                    + 0.7152 * rgba[1]
                    + 0.0722 * rgba[2]
                )

                text_color = (
                    "white" if luminance < 0.42 else INK
                )

                ax.text(
                    col,
                    row,
                    f"{value:+.{precision}f}",
                    ha="center",
                    va="center",
                    fontsize=8,
                    color=text_color,
                    fontweight="bold" if row == 0 else "normal",
                )

        ax.add_patch(
            plt.Rectangle(
                (-0.5, -0.5),
                matrix.shape[1],
                1,
                fill=False,
                edgecolor=INK,
                linewidth=1.5,
                clip_on=False,
            )
        )

        ax.set_title(
            f"({chr(97 + index)}) {title}",
            loc="left",
        )

        ax.grid(False)
        ax.tick_params(length=0)

        for spine in ax.spines.values():
            spine.set_visible(False)

        colorbar = fig.colorbar(
            image,
            ax=ax,
            fraction=0.035,
            pad=0.035,
        )

        colorbar.set_label(units, fontsize=9)
        colorbar.locator = MaxNLocator(5)
        colorbar.update_ticks()
        colorbar.outline.set_linewidth(0.5)

    fig.text(
        0.5, 0.065,
        "Green = improvement | Red = deterioration | "
        "Outlined row = frozen primary candidate",
        ha="center",
        fontsize=10,
        color=INK,
    )

    fig.text(
        0.5, 0.032,
        "Synthetic markets | 10,000 seeds per regime | "
        "Buy and sell equally weighted | "
        "Descriptive point estimates",
        ha="center",
        fontsize=9,
        color=MUTED,
    )

    paths = export_figure(
        fig,
        "held_out_regime_robustness",
    )

    for path in paths:
        print(
            f"PASS: {path.name} "
            f"({path.stat().st_size / 1024:.1f} KiB)"
        )


def main():
    paired, regimes, dominance = load_inputs()

    plot_forest(paired)
    plot_regimes(regimes)

    print("\n===== STATISTICAL DOMINANCE =====")

    print(
        dominance[
            [
                "config_id",
                "joint_p_holm",
                "statistical_dominance",
            ]
        ].to_string(index=False)
    )

    print("\nPASS: Statistical visualization complete")


if __name__ == "__main__":
    main()
