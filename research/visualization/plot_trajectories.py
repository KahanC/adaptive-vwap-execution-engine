"""Execution trajectories using frozen strategy configurations."""

import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D

from .style import (
    RESULTS_DIR,
    CONFIG_COLORS,
    CONFIG_LABELS,
    create_figure,
    export_figure,
    format_axis,
    MUTED,
)

SOURCE = RESULTS_DIR / "stage9_trajectories"
IDS = [-1, -2, 65, 229, 120]
Q = 50_000
START = 60
END = 330

SCENARIOS = [
    ("normal", "Normal market"),
    ("dynamic_stress", "Dynamic stress"),
]

LINESTYLES = {
    -1: "-",
    -2: "--",
    65: "-.",
    229: "-",
    120: ":",
}


def load_scenario(name):
    directory = SOURCE / name

    market = pd.read_csv(
        directory / "market_path.csv"
    )

    data = pd.read_csv(
        directory / "trajectories.csv"
    )

    assert len(market) == 390
    assert len(data) == 1350
    assert set(data["config_id"]) == set(IDS)

    assert not data.duplicated(
        ["config_id", "minute"]
    ).any()

    expected = np.arange(START, END)

    for config_id in IDS:
        group = data.loc[
            data["config_id"] == config_id
        ].sort_values("minute")

        np.testing.assert_array_equal(
            group["minute"], expected
        )

        filled = group["filled_quantity"].to_numpy()
        cumulative = group["cumulative_filled"].to_numpy()
        remaining = group["remaining_quantity"].to_numpy()
        capacity = group["available_capacity"].to_numpy()

        assert (filled >= 0).all()
        assert (filled <= capacity).all()
        assert (remaining >= 0).all()

        np.testing.assert_array_equal(
            cumulative, np.cumsum(filled)
        )

        np.testing.assert_array_equal(
            cumulative + remaining, Q
        )

        np.testing.assert_array_equal(
            group["feasible_cumulative_fill"],
            np.minimum(Q, np.cumsum(capacity))
        )

        np.testing.assert_allclose(
            group["completion_rate"],
            cumulative / Q,
            atol=1e-12,
            rtol=0,
        )

        assert (
            group["excess_unfilled_to_date"] >= 0
        ).all()

        if config_id == -1:
            assert group["requested_quantity"].isna().all()
        else:
            assert group["requested_quantity"].notna().all()
            assert (
                group["requested_quantity"] >= filled
            ).all()
            assert (
                group["requested_quantity"]
                <= group["remaining_before"]
            ).all()

    reference = data.loc[
        data["config_id"] == -1
    ].sort_values("minute")

    for config_id in IDS:
        group = data.loc[
            data["config_id"] == config_id
        ].sort_values("minute")

        np.testing.assert_array_equal(
            group["available_capacity"],
            reference["available_capacity"],
        )

    print(f"PASS: {name} trajectory invariants")

    return market, data


def shade_stress(ax):
    ax.axvspan(
        180, 210,
        color="#D55E00",
        alpha=0.09,
        linewidth=0,
        zorder=0,
    )

    ax.axvspan(
        210, 240,
        color="#E69F00",
        alpha=0.08,
        linewidth=0,
        zorder=0,
    )

    for minute in (120, 180, 270):
        ax.axvline(
            minute,
            color=MUTED,
            linewidth=0.7,
            linestyle=":",
            alpha=0.65,
            zorder=1,
        )


def plot_trajectories(datasets):
    fig, axes = create_figure(
        2, 2,
        width=10.0,
        height=7.8,
        sharex=True,
    )

    for col, (name, label) in enumerate(SCENARIOS):
        _, data = datasets[name]

        for config_id in IDS:
            group = data.loc[
                data["config_id"] == config_id
            ].sort_values("minute")

            x = np.r_[
                START,
                group["minute"].to_numpy() + 1
            ]

            completion = np.r_[
                0,
                group["completion_rate"].to_numpy() * 100
            ]

            remaining = np.r_[
                Q,
                group["remaining_quantity"].to_numpy()
            ] / 1000

            options = dict(
                color=CONFIG_COLORS[config_id],
                linestyle=LINESTYLES[config_id],
                linewidth=2.1 if config_id == 229 else 1.5,
                zorder=5 if config_id == 229 else 3,
            )

            axes[0, col].plot(
                x, completion, **options
            )

            axes[1, col].plot(
                x, remaining, **options
            )

        reference = data.loc[
            data["config_id"] == -1
        ].sort_values("minute")

        x = np.r_[
            START,
            reference["minute"].to_numpy() + 1
        ]

        ceiling = np.r_[
            0,
            reference["feasible_cumulative_fill"]
            .to_numpy()
        ]

        axes[0, col].plot(
            x, ceiling / Q * 100,
            color="#444444",
            linestyle=(0, (5, 3)),
            linewidth=1.3,
            zorder=2,
        )

        axes[1, col].plot(
            x, (Q - ceiling) / 1000,
            color="#444444",
            linestyle=(0, (5, 3)),
            linewidth=1.3,
            zorder=2,
        )

        format_axis(
            axes[0, col],
            title=f"({chr(97 + col)}) {label}",
            ylabel="Cumulative completion (%)",
        )

        format_axis(
            axes[1, col],
            title=f"({chr(99 + col)}) {label}",
            ylabel="Remaining inventory (thousand shares)",
            xlabel="Trading-session minute",
        )

        axes[0, col].set_ylim(0, 105)
        axes[1, col].set_ylim(0, 52)

        for ax in axes[:, col]:
            ax.set_xlim(START, END)
            ax.set_xticks(
                [60, 120, 180, 240, 300, 330]
            )

            if name == "dynamic_stress":
                shade_stress(ax)

    handles = [
        Line2D(
            [0], [0],
            color=CONFIG_COLORS[i],
            linestyle=LINESTYLES[i],
            linewidth=2,
            label=CONFIG_LABELS[i],
        )
        for i in IDS
    ]

    handles.append(
        Line2D(
            [0], [0],
            color="#444444",
            linestyle=(0, (5, 3)),
            label="Ex-post capacity bound",
        )
    )

    fig.suptitle(
        "Adaptive Execution: Inventory Dynamics",
        fontsize=15,
    )

    fig.set_layout_engine(None)

    fig.subplots_adjust(
        left=0.105,
        right=0.98,
        top=0.88,
        bottom=0.22,
        wspace=0.29,
        hspace=0.34,
    )

    fig.legend(
        handles=handles,
        loc="lower center",
        bbox_to_anchor=(0.5, 0.065),
        ncols=3,
        fontsize=9,
    )

    fig.text(
        0.5, 0.025,
        "Illustrative synthetic paths | Seed 42 | "
        "50,000-share buy order | 20% participation cap",
        ha="center",
        fontsize=9,
        color=MUTED,
    )

    return export_figure(
        fig, "execution_inventory_dynamics"
    )


def main():
    datasets = {
        name: load_scenario(name)
        for name, _ in SCENARIOS
    }

    paths = plot_trajectories(datasets)

    for path in paths:
        assert path.stat().st_size > 0
        print(
            f"PASS: {path.name} "
            f"({path.stat().st_size / 1024:.1f} KiB)"
        )


if __name__ == "__main__":
    main()
