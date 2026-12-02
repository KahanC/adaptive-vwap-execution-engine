"""Typed Monte Carlo research data and derived execution metrics."""

from pathlib import Path

import numpy as np
import pandas as pd


ENVIRONMENTS = [
    "normal",
    "volatile",
    "illiquid",
    "stressed",
    "dynamic_stress",
]

STRATEGIES = [
    "TWAP",
    "VWAP",
    "Offline Adaptive VWAP",
    "Causal Adaptive VWAP",
]

SIDES = ["buy", "sell"]

KEYS = ["seed", "environment", "side", "strategy"]

CATEGORIES = {
    "environment": ENVIRONMENTS,
    "strategy": STRATEGIES,
    "side": SIDES,
}


def load_metadata(directory):
    metadata = pd.read_csv(
        Path(directory) / "monte_carlo_metadata.csv",
        dtype=str,
    )

    if metadata["parameter"].duplicated().any():
        raise ValueError("Duplicate metadata parameters")

    return dict(zip(metadata["parameter"], metadata["value"]))


def load_results(directory):
    directory = Path(directory)

    data = pd.read_csv(
        directory / "monte_carlo_results.csv",
        dtype={
            "seed": "uint64",
            "environment": "category",
            "side": "category",
            "strategy": "category",
            "uses_future_information": "int8",
            "parent_quantity": "int64",
            "filled_quantity": "int64",
            "remaining_quantity": "int64",
            "market_volume": "int64",
            "executable_capacity": "int64",
        },
        float_precision="round_trip",
    )

    metadata = load_metadata(directory)

    expected = int(metadata["strategy_evaluations"])

    if len(data) != expected:
        raise ValueError("Incorrect dataset dimensions")

    if data.duplicated(KEYS).any():
        raise ValueError("Duplicate experiment identifiers")

    for column, categories in CATEGORIES.items():
        if set(data[column].unique()) != set(categories):
            raise ValueError(f"Invalid categories: {column}")

        data[column] = pd.Categorical(
            data[column],
            categories=categories,
            ordered=True,
        )

    return data


def derive_metrics(data):
    result = data.copy()

    quantity = result["parent_quantity"]
    filled = result["filled_quantity"]
    capacity = result["executable_capacity"]

    result["minimum_residual_quantity"] = (
        quantity - capacity
    ).clip(lower=0)

    result["excess_residual_quantity"] = (
        result["remaining_quantity"]
        - result["minimum_residual_quantity"]
    )

    result["excess_residual_fraction"] = (
        result["excess_residual_quantity"] / quantity
    )

    result["maximum_feasible_fill"] = np.minimum(
        quantity,
        capacity,
    )

    result["maximum_feasible_completion"] = (
        result["maximum_feasible_fill"] / quantity
    )

    result["capacity_utilization"] = np.divide(
        filled.to_numpy(dtype=float),
        capacity.to_numpy(dtype=float),
        out=np.full(len(result), np.nan),
        where=capacity.to_numpy() > 0,
    )

    feasible_fill = result["maximum_feasible_fill"].to_numpy()

    result["feasible_fill_efficiency"] = np.divide(
        filled.to_numpy(dtype=float),
        feasible_fill,
        out=np.full(len(result), np.nan),
        where=feasible_fill > 0,
    )

    result["full_completion"] = (
        result["remaining_quantity"] == 0
    )

    result["full_completion_feasible"] = (
        capacity >= quantity
    )

    result["maximum_feasible_fill_achieved"] = (
        result["excess_residual_quantity"] == 0
    )

    denominator = (
        quantity * result["arrival_price"]
    )

    result["executed_shortfall_bps"] = (
        result["executed_shortfall"] / denominator * 10000
    )

    result["residual_opportunity_cost_bps"] = (
        result["residual_opportunity_cost"]
        / denominator * 10000
    )

    result["transaction_fee_bps"] = (
        result["total_fees"] / denominator * 10000
    )

    validate_derived_metrics(result)

    return result


def validate_derived_metrics(data):
    if (data["excess_residual_quantity"] < 0).any():
        raise ValueError("Residual below theoretical lower bound")

    if (
        data["filled_quantity"]
        > data["maximum_feasible_fill"]
    ).any():
        raise ValueError("Feasible execution bound exceeded")

    for column in [
        "capacity_utilization",
        "feasible_fill_efficiency",
        "maximum_feasible_completion",
        "excess_residual_fraction",
    ]:
        values = data[column].dropna()

        if not values.between(0, 1).all():
            raise ValueError(f"Invalid derived metric: {column}")

    np.testing.assert_allclose(
        data["executed_shortfall_bps"]
        + data["residual_opportunity_cost_bps"],
        data["implementation_shortfall_bps"],
        rtol=1e-9,
        atol=1e-7,
    )

    np.testing.assert_array_equal(
        data["minimum_residual_quantity"]
        + data["excess_residual_quantity"],
        data["remaining_quantity"],
    )


def prepare_dataset(directory):
    directory = Path(directory)

    data = derive_metrics(load_results(directory))

    output = directory / "research_dataset.parquet"

    data.to_parquet(
        output,
        engine="pyarrow",
        compression="zstd",
        index=False,
    )

    restored = pd.read_parquet(output)

    pd.testing.assert_frame_equal(
        data,
        restored,
        check_exact=True,
    )

    return data, output
