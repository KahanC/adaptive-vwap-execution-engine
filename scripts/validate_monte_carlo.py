"""Independent financial and structural Monte Carlo validation."""

import csv
import math
import sys
from pathlib import Path


ENVIRONMENTS = (
    "normal",
    "volatile",
    "illiquid",
    "stressed",
    "dynamic_stress",
)

STRATEGIES = (
    "TWAP",
    "VWAP",
    "Offline Adaptive VWAP",
    "Causal Adaptive VWAP",
)

SIDES = ("buy", "sell")

COLUMNS = (
    "seed,environment,side,strategy,"
    "uses_future_information,market_return_bps,"
    "market_volume,executable_capacity,"
    "arrival_price,terminal_price,market_vwap_proxy,"
    "parent_quantity,filled_quantity,remaining_quantity,"
    "completion_rate,residual_fraction,"
    "average_execution_price,arrival_slippage_bps,"
    "vwap_slippage_bps,total_notional,total_fees,"
    "executed_shortfall,residual_opportunity_cost,"
    "total_implementation_shortfall,"
    "implementation_shortfall_bps"
).split(",")


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def close(actual, expected, label):
    require(
        math.isclose(
            float(actual),
            float(expected),
            rel_tol=1e-9,
            abs_tol=1e-7,
        ),
        f"{label}: {actual} != {expected}",
    )


def validate(directory):
    directory = Path(directory)

    with (directory / "monte_carlo_metadata.csv").open() as file:
        metadata_rows = list(csv.DictReader(file))

    metadata = {
        row["parameter"]: row["value"]
        for row in metadata_rows
    }

    require(
        len(metadata) == len(metadata_rows),
        "Duplicate metadata keys",
    )

    require(metadata["schema_version"] == "1", "Unknown schema")

    first_seed = int(metadata["first_seed"])
    seeds = int(metadata["seeds_per_environment"])
    quantity = int(metadata["parent_quantity"])
    fee = float(metadata["fee_per_share"])

    expected_paths = seeds * len(ENVIRONMENTS)
    expected_rows = expected_paths * len(SIDES) * len(STRATEGIES)

    require(seeds > 0 and quantity > 0, "Invalid experiment size")

    require(
        int(metadata["market_paths"]) == expected_paths,
        "Incorrect metadata path count",
    )

    require(
        int(metadata["strategy_evaluations"]) == expected_rows,
        "Incorrect metadata evaluation count",
    )

    print("PASS: Experiment metadata integrity")

    count = 0
    shared_market = None

    market_fields = (
        "arrival_price",
        "terminal_price",
        "market_vwap_proxy",
        "market_return_bps",
        "market_volume",
        "executable_capacity",
    )

    optional_fields = {
        "market_vwap_proxy",
        "average_execution_price",
        "arrival_slippage_bps",
        "vwap_slippage_bps",
    }

    numeric_fields = [
        field for field in COLUMNS
        if field not in {"environment", "side", "strategy"}
    ]

    with (directory / "monte_carlo_results.csv").open(
        newline=""
    ) as file:

        reader = csv.DictReader(file)

        require(
            reader.fieldnames == COLUMNS,
            "Incorrect CSV schema",
        )

        for row in reader:
            count += 1
            index = count - 1

            require(
                None not in row and None not in row.values(),
                f"Malformed row {count}",
            )

            require(
                index < expected_rows,
                "Unexpected additional observation",
            )

            for field in numeric_fields:
                if field in optional_fields and not row[field]:
                    continue

                require(
                    math.isfinite(float(row[field])),
                    f"Nonfinite value: {field}, row {count}",
                )

            task = index // 8
            position = index % 8

            expected_environment = ENVIRONMENTS[task // seeds]
            expected_seed = first_seed + task % seeds
            expected_side = SIDES[position // 4]
            expected_strategy = STRATEGIES[position % 4]

            require(
                (
                    row["environment"],
                    int(row["seed"]),
                    row["side"],
                    row["strategy"],
                ) == (
                    expected_environment,
                    expected_seed,
                    expected_side,
                    expected_strategy,
                ),
                f"Incorrect experiment ordering at row {count}",
            )

            require(
                int(row["uses_future_information"])
                == int(expected_strategy == "Offline Adaptive VWAP"),
                "Incorrect hindsight classification",
            )

            current_market = tuple(
                row[field] for field in market_fields
            )

            if position == 0:
                shared_market = current_market
            else:
                require(
                    current_market == shared_market,
                    "Strategies do not share identical market conditions",
                )

            parent = int(row["parent_quantity"])
            filled = int(row["filled_quantity"])
            remaining = int(row["remaining_quantity"])
            capacity = int(row["executable_capacity"])
            volume = int(row["market_volume"])

            require(parent == quantity, "Parent quantity mismatch")

            require(
                0 <= filled <= parent
                and 0 <= remaining <= parent
                and filled + remaining == parent,
                "Inventory conservation failure",
            )

            require(
                0 <= filled <= capacity <= volume,
                "Execution capacity violation",
            )

            close(
                row["completion_rate"],
                filled / parent,
                "Completion rate",
            )

            close(
                row["residual_fraction"],
                remaining / parent,
                "Residual fraction",
            )

            arrival = float(row["arrival_price"])
            terminal = float(row["terminal_price"])
            notional = float(row["total_notional"])
            fees = float(row["total_fees"])

            require(
                arrival > 0 and terminal > 0,
                "Invalid benchmark prices",
            )

            require(notional >= 0 and fees >= 0, "Invalid costs")

            direction = 1 if row["side"] == "buy" else -1

            close(
                row["market_return_bps"],
                (terminal / arrival - 1) * 10000,
                "Market return",
            )

            close(fees, filled * fee, "Transaction fees")

            executed = direction * (
                notional - arrival * filled
            ) + fees

            opportunity = direction * remaining * (
                terminal - arrival
            )

            total = executed + opportunity

            close(
                row["executed_shortfall"],
                executed,
                "Executed shortfall",
            )

            close(
                row["residual_opportunity_cost"],
                opportunity,
                "Residual opportunity cost",
            )

            close(
                row["total_implementation_shortfall"],
                total,
                "Total implementation shortfall",
            )

            close(
                row["implementation_shortfall_bps"],
                total / (parent * arrival) * 10000,
                "Implementation shortfall bps",
            )

            market_vwap = row["market_vwap_proxy"]

            if volume > 0:
                require(
                    market_vwap and float(market_vwap) > 0,
                    "Missing or invalid market VWAP",
                )
            else:
                require(not market_vwap, "Unexpected market VWAP")

            if filled > 0:
                average = notional / filled

                require(average > 0, "Invalid execution price")

                close(
                    row["average_execution_price"],
                    average,
                    "Average execution price",
                )

                close(
                    row["arrival_slippage_bps"],
                    direction * (average - arrival)
                    / arrival * 10000,
                    "Arrival slippage",
                )

                if market_vwap:
                    vwap = float(market_vwap)

                    close(
                        row["vwap_slippage_bps"],
                        direction * (average - vwap)
                        / vwap * 10000,
                        "VWAP slippage",
                    )
                else:
                    require(
                        not row["vwap_slippage_bps"],
                        "Unexpected VWAP slippage",
                    )

            else:
                close(notional, 0, "Zero-fill notional")
                close(fees, 0, "Zero-fill fees")

                for field in (
                    "average_execution_price",
                    "arrival_slippage_bps",
                    "vwap_slippage_bps",
                ):
                    require(
                        not row[field],
                        f"Unexpected zero-fill metric: {field}",
                    )

    require(count == expected_rows, "Incomplete dataset")

    print("PASS: CSV schema and observation count")
    print("PASS: Deterministic ordering and unique experiment keys")
    print("PASS: Shared market paths across strategies and sides")
    print("PASS: Hindsight classification")
    print("PASS: Finite numerical values")
    print("PASS: Inventory conservation and execution capacity")
    print("PASS: Independent transaction cost reconstruction")
    print("PASS: Residual-adjusted implementation shortfall")
    print("PASS: Execution prices and optional metric semantics")

    print(f"\nMarket paths validated: {expected_paths:,}")
    print(f"Strategy observations validated: {count:,}")
    print(f"Data fields validated: {count * len(COLUMNS):,}")
    print(f"ALL 10 VALIDATION GROUPS PASSED: {directory}\n")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(
            "Usage: python3 scripts/validate_monte_carlo.py DIRECTORY ..."
        )

    for argument in sys.argv[1:]:
        validate(argument)
