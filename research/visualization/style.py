"""Centralized publication-quality scientific plotting configuration."""

from pathlib import Path
import sys

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
from matplotlib.ticker import AutoMinorLocator, MaxNLocator


PROJECT_ROOT = Path(__file__).resolve().parents[2]

if str(PROJECT_ROOT) not in sys.path:
    sys.path.insert(0, str(PROJECT_ROOT))
FIGURE_DIR = PROJECT_ROOT / "figures"
ARCHIVE_DIR = PROJECT_ROOT / "research" / "archive"
RESULTS_DIR = PROJECT_ROOT / "results"

SINGLE_COLUMN = 3.55
DOUBLE_COLUMN = 7.25
WIDE_FIGURE = 10.0

COLORS = {
    "TWAP": "#64748B",
    "VWAP": "#0072B2",
    "Offline Adaptive VWAP": "#CC79A7",
    "Causal Adaptive VWAP": "#D55E00",
    "Original Causal": "#D55E00",
    "Enhanced Causal": "#009E73",
    "Calibrated Causal": "#56B4E9",
    "Dominance Candidate": "#E69F00",
}

CONFIG_COLORS = {
    -1: COLORS["VWAP"],
    -2: COLORS["Original Causal"],
    65: COLORS["Calibrated Causal"],
    229: COLORS["Enhanced Causal"],
    120: COLORS["Dominance Candidate"],
}

CONFIG_LABELS = {
    -1: "Conventional VWAP",
    -2: "Original causal",
    65: "Calibrated causal",
    192: "Pre-refinement candidate",
    229: "Enhanced causal (primary)",
    217: "Lower-feedback variant",
    247: "Lower-penalty variant",
    120: "Dominance candidate",
    117: "Inventory-only candidate",
    55: "Low-sensitivity candidate",
    52: "Simplified candidate",
}

REGIME_LABELS = {
    "normal": "Normal",
    "volatile": "Volatile",
    "illiquid": "Illiquid",
    "stressed": "Stressed",
    "dynamic_stress": "Dynamic stress",
}

REGIME_ORDER = tuple(REGIME_LABELS)

INK = "#20252B"
MUTED = "#667085"
GRID = "#DCE1E7"


def configure_style():
    """Apply a consistent, headless scientific plotting style."""

    plt.rcParams.update({
        "font.family": "serif",
        "font.serif": ["STIXGeneral", "DejaVu Serif"],
        "mathtext.fontset": "stix",
        "text.usetex": False,

        "font.size": 10,
        "axes.titlesize": 11,
        "axes.labelsize": 10,
        "axes.titleweight": "bold",
        "axes.titlepad": 9,

        "figure.titlesize": 14,
        "figure.titleweight": "bold",
        "figure.dpi": 120,
        "figure.facecolor": "white",

        "axes.facecolor": "white",
        "axes.edgecolor": INK,
        "axes.labelcolor": INK,
        "axes.linewidth": 0.75,
        "axes.spines.top": False,
        "axes.spines.right": False,
        "axes.axisbelow": True,

        "text.color": INK,
        "xtick.color": INK,
        "ytick.color": INK,
        "xtick.labelsize": 9,
        "ytick.labelsize": 9,
        "xtick.direction": "out",
        "ytick.direction": "out",
        "xtick.major.size": 3.5,
        "ytick.major.size": 3.5,
        "xtick.minor.size": 2,
        "ytick.minor.size": 2,

        "axes.grid": True,
        "axes.grid.axis": "y",
        "grid.color": GRID,
        "grid.alpha": 0.65,
        "grid.linewidth": 0.55,
        "grid.linestyle": "-",

        "lines.linewidth": 1.7,
        "lines.markersize": 4.5,

        "legend.fontsize": 9,
        "legend.frameon": False,
        "legend.handlelength": 2.2,

        "savefig.dpi": 300,
        "savefig.facecolor": "white",
        "savefig.transparent": False,
        "savefig.bbox": "tight",
        "savefig.pad_inches": 0.12,

        "pdf.fonttype": 42,
        "ps.fonttype": 42,
        "svg.fonttype": "path",
        "svg.hashsalt": "adaptive-vwap-research",
    })


def create_figure(
    nrows=1,
    ncols=1,
    *,
    width=DOUBLE_COLUMN,
    height=4.2,
    **kwargs,
):
    """Create a consistently formatted scientific figure."""

    configure_style()

    return plt.subplots(
        nrows,
        ncols,
        figsize=(width, height),
        layout="constrained",
        **kwargs,
    )


def format_axis(
    ax,
    *,
    xlabel=None,
    ylabel=None,
    title=None,
    minor_ticks=True,
    max_ticks=6,
):
    """Apply common axis formatting without changing data."""

    if xlabel is not None:
        ax.set_xlabel(xlabel)

    if ylabel is not None:
        ax.set_ylabel(ylabel)

    if title is not None:
        ax.set_title(title, loc="left")

    for axis in (ax.xaxis, ax.yaxis):
        if axis.get_scale() == "linear":
            axis.set_major_locator(MaxNLocator(nbins=max_ticks))

            if minor_ticks:
                axis.set_minor_locator(AutoMinorLocator(2))

    return ax


def panel_label(ax, label):
    """Add a publication-style panel identifier."""

    return ax.text(
        0.0,
        1.06,
        f"({label})",
        transform=ax.transAxes,
        fontsize=11,
        fontweight="bold",
        ha="left",
        va="bottom",
    )


def zero_reference(ax, *, vertical=False):
    """Add a neutral zero reference line."""

    draw = ax.axvline if vertical else ax.axhline

    return draw(
        0,
        color=MUTED,
        linewidth=0.8,
        linestyle="--",
        zorder=1,
    )


def export_figure(
    fig,
    name,
    *,
    directory=FIGURE_DIR,
    formats=("png", "pdf", "svg"),
    close=True,
):
    """Export one figure in raster and vector formats."""

    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)

    if Path(name).name != name or not name:
        raise ValueError("Figure name must be a simple filename stem.")

    paths = []

    for extension in formats:
        if extension not in {"png", "pdf", "svg"}:
            raise ValueError(f"Unsupported format: {extension}")

        path = directory / f"{name}.{extension}"

        metadata = {
            "png": {"Software": "Adaptive VWAP Research"},
            "pdf": {
                "Creator": "Adaptive VWAP Research",
                "CreationDate": None,
                "ModDate": None,
            },
            "svg": {
                "Creator": "Adaptive VWAP Research",
                "Date": None,
            },
        }[extension]

        fig.savefig(path, metadata=metadata)

        if extension == "svg":
            from scripts.normalize_svg import normalize
            normalize(path)
        paths.append(path)

    if close:
        plt.close(fig)

    return paths
