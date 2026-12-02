"""Independent validation of exported execution experiments."""

import csv
import math
import sys
from collections import defaultdict
from pathlib import Path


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


def read_csv(directory, filename):
    with (directory / filename).open(newline="") as file:
        reader = csv.DictReader(file)
        rows = list(reader)

        for row in rows:
            require(
                None not in row and None not in row.values(),
                f"Malformed CSV row in {filename}",
            )

        return rows


def validate(directory):
    directory = Path(directory)

    metadata = {
        row["parameter"]: row["value"]
        for row in read_csv(directory, "experiment.csv")
    }

    benchmark = read_csv(directory, "benchmark.csv")
    market = read_csv(directory, "market_path.csv")
    fills = read_csv(directory, "fills.csv")
    inventory = read_csv(directory, "inventory.csv")
    decisions = read_csv(directory, "causal_decisions.csv")

    quantity = int(metadata["parent_quantity"])
    start = int(metadata["start_minute"])
    end = int(metadata["end_minute_exclusive"])
    duration = end - start
    participation = float(metadata["max_participation_rate"])
    direction = 1 if metadata["side"] == "buy" else -1

    strategies = {
        "TWAP",
        "VWAP",
        "Offline Adaptive VWAP",
        "Causal Adaptive VWAP",
    }

    require(len(benchmark) == 4, "Invalid benchmark size")
    require(
        {r["strategy"] for r in benchmark} == strategies,
        "Invalid strategy set",
    )
    require(
        len(market) == int(metadata["trading_minutes_per_day"]),
        "Invalid market session length",
    )
    require(len(inventory) == 4 * duration, "Invalid inventory size")
    require(len(decisions) == duration, "Invalid decision count")

    print("PASS: CSV structure and dataset dimensions")

    market_by_minute = {
        int(row["minute"]): row for row in market
    }

    require(
        [int(r["minute"]) for r in market] == list(range(len(market))),
        "Invalid market timestamps",
    )

    window = [
        market_by_minute[minute]
        for minute in range(start, end)
    ]

    for row in market:
        minute = int(row["minute"])

        require(
            int(row["in_execution_window"])
            == int(start <= minute < end),
            "Invalid execution window flag",
        )

        for prefix in ("decision", "realized"):
            bid = float(row[f"{prefix}_bid"])
            ask = float(row[f"{prefix}_ask"])

            require(0 < bid <= ask, "Invalid market quotes")

            close(
                row[f"{prefix}_midpoint"],
                (bid + ask) / 2,
                "Midpoint reconciliation",
            )

        require(
            0 <= int(row["available_liquidity"])
            <= int(row["traded_volume"]),
            "Invalid market liquidity",
        )

        close(
            row["realized_spread_bps"],
            (
                float(row["realized_ask"])
                - float(row["realized_bid"])
            ) / float(row["realized_midpoint"]) * 10000,
            "Spread reconciliation",
        )

    print("PASS: Market timestamps, quotes and liquidity")

    decay = float(metadata["volatility_ewma_decay"])

    for previous, current in zip(market, market[1:]):
        close(
            current["decision_midpoint"],
            previous["realized_midpoint"],
            "Observable midpoint propagation",
        )

        require(
            current["observable_liquidity"]
            == previous["available_liquidity"],
            "Observable liquidity propagation failed",
        )

        expected_volatility = math.sqrt(
            decay * float(previous["trailing_volatility"]) ** 2
            + (1 - decay)
            * float(previous["realized_log_return"]) ** 2
        )

        close(
            current["trailing_volatility"],
            expected_volatility,
            "EWMA reconstruction",
        )

    for row in market:
        close(
            math.log(
                float(row["realized_midpoint"])
                / float(row["decision_midpoint"])
            ),
            row["realized_log_return"],
            "Price transition reconciliation",
        )

    print("PASS: Causal state propagation and EWMA reconstruction")

    arrival = float(window[0]["decision_midpoint"])
    terminal = float(window[-1]["realized_midpoint"])

    volume = sum(int(row["traded_volume"]) for row in window)

    market_vwap = (
        sum(
            float(row["realized_midpoint"])
            * int(row["traded_volume"])
            for row in window
        ) / volume
        if volume else None
    )

    fills_by_strategy = defaultdict(list)
    interval_fills = defaultdict(int)

    for fill in fills:
        strategy = fill["strategy"]
        minute = int(fill["minute"])
        shares = int(fill["quantity"])
        price = float(fill["price"])
        fee = float(fill["fee_per_share"])

        require(strategy in strategies, "Unknown fill strategy")
        require(start <= minute < end, "Fill outside window")
        require(shares > 0 and price > 0, "Invalid fill")
        require(fee >= 0, "Negative fee")

        close(
            fee,
            metadata["fee_per_share"],
            "Configured fee",
        )
        close(fill["notional"], shares * price, "Fill notional")
        close(fill["total_fees"], shares * fee, "Fill fees")

        fills_by_strategy[strategy].append(fill)
        interval_fills[strategy, minute] += shares

    for (strategy, minute), shares in interval_fills.items():
        row = market_by_minute[minute]

        capacity = min(
            int(row["available_liquidity"]),
            math.floor(
                participation * int(row["traded_volume"])
            ),
        )

        require(
            shares <= capacity,
            f"{strategy}: participation capacity exceeded",
        )

    print("PASS: Fill integrity and aggregate participation limits")

    benchmark_by_strategy = {
        row["strategy"]: row for row in benchmark
    }

    for row in benchmark:
        strategy = row["strategy"]
        records = fills_by_strategy[strategy]

        filled = sum(int(f["quantity"]) for f in records)
        residual = quantity - filled

        require(residual >= 0, "Parent order overfilled")

        notional = sum(
            int(f["quantity"]) * float(f["price"])
            for f in records
        )

        fees = sum(
            int(f["quantity"]) * float(f["fee_per_share"])
            for f in records
        )

        executed = direction * (
            notional - arrival * filled
        ) + fees

        opportunity = direction * residual * (
            terminal - arrival
        )

        total_is = executed + opportunity
        is_bps = total_is / (quantity * arrival) * 10000

        expected = {
            "parent_quantity": quantity,
            "filled_quantity": filled,
            "remaining_quantity": residual,
            "completion_rate": filled / quantity,
            "arrival_price": arrival,
            "terminal_price": terminal,
            "total_notional": notional,
            "total_fees": fees,
            "executed_shortfall": executed,
            "residual_opportunity_cost": opportunity,
            "total_implementation_shortfall": total_is,
            "implementation_shortfall_bps": is_bps,
        }

        for field, value in expected.items():
            close(row[field], value, f"{strategy}: {field}")

        if market_vwap is not None:
            close(row["market_vwap_proxy"], market_vwap, "VWAP")
        else:
            require(not row["market_vwap_proxy"], "Unexpected VWAP")

        if filled:
            average = notional / filled

            close(
                row["average_execution_price"],
                average,
                "Average execution price",
            )

            close(
                row["arrival_slippage_bps"],
                direction * (average - arrival) / arrival * 10000,
                "Arrival slippage",
            )

            if market_vwap is not None:
                close(
                    row["vwap_slippage_bps"],
                    direction * (average - market_vwap)
                    / market_vwap * 10000,
                    "VWAP slippage",
                )
            else:
                require(
                    not row["vwap_slippage_bps"],
                    "Unexpected VWAP slippage",
                )
        else:
            for field in (
                "average_execution_price",
                "arrival_slippage_bps",
                "vwap_slippage_bps",
            ):
                require(not row[field], f"Unexpected {field}")

        require(
            int(row["uses_future_information"])
            == int(strategy == "Offline Adaptive VWAP"),
            "Incorrect hindsight classification",
        )

    print("PASS: Independent financial metric reconstruction")

    for strategy in strategies:
        records = [
            row for row in inventory
            if row["strategy"] == strategy
        ]

        require(
            [int(r["minute"]) for r in records]
            == list(range(start, end)),
            "Invalid inventory timestamps",
        )

        cumulative = 0

        for row in records:
            minute = int(row["minute"])
            shares = interval_fills[strategy, minute]

            cumulative += shares

            close(row["filled_this_interval"], shares, "Interval fill")
            close(row["cumulative_filled"], cumulative, "Cumulative fill")
            close(row["remaining_quantity"], quantity - cumulative, "Inventory")
            close(row["completion_rate"], cumulative / quantity, "Completion")

        close(
            cumulative,
            benchmark_by_strategy[strategy]["filled_quantity"],
            "Final inventory reconciliation",
        )

    print("PASS: Complete inventory trajectory reconciliation")

    remaining = quantity

    require(
        [int(r["minute"]) for r in decisions]
        == list(range(start, end)),
        "Invalid causal decision timestamps",
    )

    for row in decisions:
        minute = int(row["minute"])
        requested = int(row["requested_quantity"])
        filled = int(row["filled_quantity"])
        capacity = int(row["available_capacity"])

        market_row = market_by_minute[minute]

        expected_capacity = min(
            int(market_row["available_liquidity"]),
            math.floor(
                participation * int(market_row["traded_volume"])
            ),
        )

        require(capacity == expected_capacity, "Capacity mismatch")
        require(0 <= requested <= remaining, "Invalid request")
        require(filled == min(requested, capacity), "Invalid fill")

        close(row["remaining_before"], remaining, "Prior inventory")

        require(
            filled == interval_fills["Causal Adaptive VWAP", minute],
            "Causal fill reconciliation failed",
        )

        remaining -= filled

        close(row["remaining_after"], remaining, "Updated inventory")

    close(
        remaining,
        benchmark_by_strategy["Causal Adaptive VWAP"]["remaining_quantity"],
        "Final causal inventory",
    )

    print("PASS: Causal execution feedback reconciliation")
    print(f"ALL 7 VALIDATION GROUPS PASSED: {directory}\n")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(
            "Usage: python3 scripts/validate_experiment.py DIRECTORY ..."
        )

    for argument in sys.argv[1:]:
        validate(argument)
