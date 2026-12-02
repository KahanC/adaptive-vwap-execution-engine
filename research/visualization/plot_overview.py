"""Publication-quality overview of frozen held-out results."""

import numpy as np
import pandas as pd
from matplotlib.patches import Patch

from .style import (
    ARCHIVE_DIR,
    CONFIG_COLORS,
    CONFIG_LABELS,
    create_figure,
    export_figure,
    format_axis,
)


def main():
    source = (
        ARCHIVE_DIR
        / "stage8_held_out"
        / "validation_strategy_summary.csv"
    )

    data = pd.read_csv(source)

    assert len(data) == 11
    assert data["config_id"].is_unique

    ids = [-1, -2, 65, 229, 120]

    selected = data.set_index("config_id").loc[ids]

    labels = ["VWAP", "Original", "Calibrated", "ID 229", "ID 120"]
    colors = [CONFIG_COLORS[i] for i in ids]

    metrics = [
        (
            "mean_cost_bps",
            "(a) Implementation shortfall",
            "Mean cost (bps)",
            ".2f",
        ),
        (
            "completion_pct",
            "(b) Execution completion",
            "Completion (%)",
            ".2f",
        ),
        (
            "cvar_95",
            "(c) Execution tail risk",
            r"Mean stratified $\mathrm{CVaR}_{95}$ (bps)",
            ".1f",
        ),
        (
            "risk_adjusted_objective",
            "(d) Composite objective",
            "Risk-adjusted objective (bps)",
            ".2f",
        ),
    ]

    fig, axes = create_figure(
        2,
        2,
        width=10.0,
        height=7.8,
    )

    x = np.arange(len(ids))

    for ax, (column, title, ylabel, precision) in zip(
        axes.flat, metrics
    ):
        values = selected[column].to_numpy(dtype=float)

        assert np.isfinite(values).all()
        assert (values >= 0).all()

        bars = ax.bar(
            x,
            values,
            width=0.64,
            color=colors,
            edgecolor="white",
            linewidth=0.5,
            zorder=3,
        )

        format_axis(
            ax,
            title=title,
            ylabel=ylabel,
            minor_ticks=False,
        )

        ax.set_xticks(x, labels)
        ax.tick_params(axis="x", length=0)

        upper = (
            100
            if column == "completion_pct"
            else values.max() * 1.20
        )

        ax.set_ylim(0, upper)

        ax.bar_label(
            bars,
            labels=[format(v, precision) for v in values],
            padding=4,
            fontsize=9,
        )

    fig.suptitle(
        "Adaptive Execution: Held-Out Performance",
        fontsize=15,
    )

    handles = [
        Patch(
            facecolor=CONFIG_COLORS[i],
            label=CONFIG_LABELS[i],
        )
        for i in ids
    ]

    fig.set_layout_engine(None)

    fig.subplots_adjust(
        left=0.085,
        right=0.98,
        top=0.88,
        bottom=0.19,
        wspace=0.24,
        hspace=0.36,
    )

    fig.legend(
        handles=handles,
        loc="lower center",
        bbox_to_anchor=(0.5, 0.065),
        ncols=3,
        fontsize=9,
        columnspacing=1.8,
    )

    fig.text(
        0.5,
        0.025,
        "Synthetic markets | 50,000 market paths | "
        "10,000 seeds | Five regimes | Buy and sell orders",
        ha="center",
        va="center",
        fontsize=9,
        color="#667085",
    )

    paths = export_figure(fig, "held_out_performance_overview")

    print("PASS: Frozen held-out summary loaded")
    print("PASS: Five representative strategies validated")
    print("PASS: Four performance panels generated")

    for path in paths:
        assert path.is_file()
        assert path.stat().st_size > 0

        print(
            f"PASS: {path.name} "
            f"({path.stat().st_size / 1024:.1f} KiB)"
        )


if __name__ == "__main__":
    main()
