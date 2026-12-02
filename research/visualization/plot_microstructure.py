"""Market microstructure and execution under dynamic stress."""

import numpy as np
from matplotlib.lines import Line2D
from matplotlib.patches import Patch

from .style import (
    CONFIG_COLORS,
    create_figure,
    export_figure,
    format_axis,
    MUTED,
)

from .plot_trajectories import (
    load_scenario,
    shade_stress,
    START,
    END,
)


def main():
    market, trajectories = load_scenario(
        "dynamic_stress"
    )

    market = market.loc[
        (market["minute"] >= START)
        & (market["minute"] < END)
    ].sort_values("minute")

    x = market["minute"].to_numpy()

    np.testing.assert_array_equal(
        x, np.arange(START, END)
    )

    fig, axes = create_figure(
        3, 2,
        width=10.0,
        height=9.8,
        sharex=True,
    )

    # Panel A: price dynamics.
    ax = axes[0, 0]

    ax.plot(
        x, market["realized_midpoint"],
        color="#20252B",
        linewidth=1.3,
    )

    ax.plot(
        x, market["decision_midpoint"],
        color="#0072B2",
        linewidth=0.8,
        linestyle="--",
        alpha=0.8,
    )

    format_axis(
        ax,
        title="(a) Midpoint price evolution",
        ylabel="Price ($)",
    )

    ax.legend(
        ["Realized midpoint", "Decision midpoint"],
        loc="best",
        fontsize=8,
    )

    # Panel B: liquidity.
    ax = axes[0, 1]

    ax.plot(
        x, market["available_liquidity"],
        color="#009E73",
        linewidth=1.1,
    )

    ax.plot(
        x, market["observable_liquidity"],
        color="#0072B2",
        linestyle="--",
        linewidth=0.9,
    )

    format_axis(
        ax,
        title="(b) Liquidity availability",
        ylabel="Liquidity (shares)",
    )

    ax.legend(
        ["Realized", "Observable at decision"],
        loc="best",
        fontsize=8,
    )

    # Panel C: volatility.
    ax = axes[1, 0]

    ax.plot(
        x, market["latent_minute_volatility"] * 10000,
        color="#D55E00",
        linewidth=1.5,
    )

    ax.plot(
        x, market["trailing_volatility"] * 10000,
        color="#0072B2",
        linewidth=1.2,
    )

    format_axis(
        ax,
        title="(c) Volatility response",
        ylabel="Minute volatility (bps)",
    )

    ax.legend(
        ["Latent volatility", "Trailing EWMA"],
        loc="best",
        fontsize=8,
    )

    # Panel D: bid-ask spreads.
    ax = axes[1, 1]

    ax.plot(
        x, market["realized_spread_bps"],
        color="#CC79A7",
        linewidth=1.2,
    )

    format_axis(
        ax,
        title="(d) Transaction-cost environment",
        ylabel="Realized spread (bps)",
    )

    # Panel E: volume and executable capacity.
    ax = axes[2, 0]

    reference = trajectories.loc[
        trajectories["config_id"] == -1
    ].sort_values("minute")

    ax.fill_between(
        x, 0, market["traded_volume"],
        color="#64748B",
        alpha=0.20,
        linewidth=0,
    )

    ax.plot(
        x, reference["available_capacity"],
        color="#009E73",
        linewidth=1.3,
    )

    format_axis(
        ax,
        title="(e) Volume and execution capacity",
        ylabel="Shares per minute",
        xlabel="Trading-session minute",
    )

    ax.legend(
        handles=[
            Patch(
                facecolor="#64748B",
                alpha=0.20,
                label="Market volume",
            ),
            Line2D(
                [0], [0],
                color="#009E73",
                label="Executable capacity",
            ),
        ],
        loc="best",
        fontsize=8,
    )

    # Panel F: execution activity.
    ax = axes[2, 1]

    for config_id, label in [
        (-1, "VWAP"),
        (-2, "Original causal"),
        (229, "Enhanced causal"),
    ]:
        group = trajectories.loc[
            trajectories["config_id"] == config_id
        ].sort_values("minute")

        smoothed = group[
            "filled_quantity"
        ].rolling(
            window=5,
            min_periods=1,
        ).mean()

        ax.plot(
            x, smoothed,
            color=CONFIG_COLORS[config_id],
            linewidth=1.5,
            label=label,
        )

    format_axis(
        ax,
        title="(f) Execution activity",
        ylabel="Shares/min (5-min trailing mean)",
        xlabel="Trading-session minute",
    )

    ax.legend(
        loc="best",
        fontsize=8,
    )

    for ax in axes.flat:
        shade_stress(ax)
        ax.set_xlim(START, END)
        ax.set_xticks(
            [60, 120, 180, 240, 300, 330]
        )

    fig.suptitle(
        "Market Microstructure Under Dynamic Stress",
        fontsize=15,
    )

    fig.set_layout_engine(None)

    fig.subplots_adjust(
        left=0.10,
        right=0.98,
        top=0.91,
        bottom=0.15,
        wspace=0.28,
        hspace=0.35,
    )

    fig.legend(
        handles=[
            Line2D(
                [0], [0],
                color=MUTED,
                linestyle=":",
                label="Regime transition",
            ),
            Patch(
                facecolor="#D55E00",
                alpha=0.09,
                label="90% liquidity shock",
            ),
            Patch(
                facecolor="#E69F00",
                alpha=0.08,
                label="50% liquidity shock",
            ),
        ],
        loc="lower center",
        bbox_to_anchor=(0.5, 0.055),
        ncols=3,
        fontsize=9,
    )

    fig.text(
        0.5, 0.025,
        "Illustrative synthetic market | Seed 42 | "
        "Decision-time and realized information separated",
        ha="center",
        fontsize=9,
        color=MUTED,
    )

    paths = export_figure(
        fig, "dynamic_stress_microstructure"
    )

    for path in paths:
        assert path.stat().st_size > 0
        print(
            f"PASS: {path.name} "
            f"({path.stat().st_size / 1024:.1f} KiB)"
        )


if __name__ == "__main__":
    main()
