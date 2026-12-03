import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";

import {
    ExecutionEngine,
    CONFIGURATIONS
} from "../../web/js/simulation.mjs";

const directory = resolve(
    process.argv[2] || "build-wasm/browser"
);

const modulePath = resolve(
    directory,
    "execution_engine.mjs"
);

const wasmPath = resolve(
    directory,
    "execution_engine.wasm"
);

const { default: createExecutionEngine } =
    await import(pathToFileURL(modulePath).href);

const engine = new ExecutionEngine(
    createExecutionEngine,
    { wasmBinary: await readFile(wasmPath) }
);

assert.equal(engine.ready, false);

assert.throws(
    () => engine.simulate(),
    /not initialized/
);

await Promise.all([
    engine.initialize(),
    engine.initialize()
]);

assert.equal(engine.ready, true);

console.log("PASS: Module initialization");

function close(a, b, tolerance = 1e-8) {
    assert.ok(
        Math.abs(a - b) <=
        tolerance * Math.max(1, Math.abs(a), Math.abs(b)),
        `${a} != ${b}`
    );
}

function validate(result) {
    assert.equal(result.ok, true);
    assert.equal(result.schema_version, 1);
    assert.equal(result.market.length, 390);
    assert.equal(result.strategies.length, 5);

    const input = result.inputs;

    const market = new Map(
        result.market.map(row => [row.minute, row])
    );

    assert.equal(market.size, 390);

    assert.ok(Number.isFinite(result.runtime_ms));

    assert.deepEqual(
        result.strategies.map(s => s.id).sort(),
        [
            "adaptive_selected",
            "causal_original",
            "offline",
            "twap",
            "vwap"
        ].sort()
    );

    for (const strategy of result.strategies) {
        const m = strategy.metrics;
        const rows = strategy.trajectory;

        assert.equal(
            rows.length,
            input.end_minute - input.start_minute
        );

        let filled = 0;
        let capacity = 0;

        for (const [index, row] of rows.entries()) {
            assert.equal(
                row.minute,
                input.start_minute + index
            );

            const observation = market.get(row.minute);

            const expectedCapacity = Math.min(
                observation.available_liquidity,
                Math.floor(
                    input.participation *
                    observation.traded_volume
                )
            );

            assert.equal(row.capacity, expectedCapacity);

            assert.ok(Number.isInteger(row.filled_quantity));
            assert.ok(row.filled_quantity >= 0);
            assert.ok(row.filled_quantity <= row.capacity);
            assert.ok(
                row.filled_quantity <= input.quantity - filled
            );

            if (row.requested_quantity !== null) {
                assert.ok(
                    row.requested_quantity >= row.filled_quantity
                );

                assert.ok(
                    row.requested_quantity <= input.quantity - filled
                );
            }

            filled += row.filled_quantity;
            capacity += row.capacity;

            assert.equal(row.cumulative_filled, filled);
            assert.equal(
                row.remaining_quantity,
                input.quantity - filled
            );

            assert.equal(
                row.feasible_cumulative_fill,
                Math.min(input.quantity, capacity)
            );

            assert.equal(
                row.avoidable_residual_to_date,
                Math.min(input.quantity, capacity) - filled
            );
        }

        assert.equal(m.filled_quantity, filled);
        assert.equal(
            m.remaining_quantity,
            input.quantity - filled
        );

        close(m.completion_rate, filled / input.quantity);

        assert.equal(
            m.avoidable_residual,
            Math.min(input.quantity, capacity) - filled
        );

        close(
            m.total_implementation_shortfall,
            m.executed_shortfall +
            m.residual_opportunity_cost
        );

        close(
            m.implementation_shortfall_bps,
            m.total_implementation_shortfall /
            (input.quantity * result.prices.arrival) *
            10000
        );

        close(
            m.total_fees,
            filled * input.fee_per_share
        );

        for (const value of Object.values(m)) {
            if (typeof value === "number")
                assert.ok(Number.isFinite(value));
        }

        assert.equal(
            strategy.uses_future_information,
            strategy.id === "offline"
        );
    }
}

let count = 0;
const runtimes = [];

for (let environment = 0; environment < 5; environment++) {
    for (const side of [0, 1]) {
        for (const quantity of [1000, 50000, 250000]) {
            for (const participation of [0.05, 0.20, 0.40]) {
                const result = engine.simulate({
                    environment,
                    side,
                    quantity,
                    participation
                });

                validate(result);
                runtimes.push(result.runtime_ms);
                count++;
            }
        }
    }
}

console.log(`PASS: ${count} market/order scenarios`);

for (const adaptiveId of CONFIGURATIONS) {
    validate(engine.simulate({
        seed: 123,
        adaptiveId
    }));
    count++;
}

console.log("PASS: All frozen configurations");

for (const [startMinute, endMinute] of [
    [0, 390],
    [120, 180],
    [329, 330]
]) {
    validate(engine.simulate({
        environment: 0,
        side: 1,
        startMinute,
        endMinute
    }));

    count++;
}

console.log("PASS: Alternative execution horizons");

const first = engine.simulate();
const second = engine.simulate();

delete first.runtime_ms;
delete second.runtime_ms;

assert.deepEqual(first, second);

console.log("PASS: Deterministic WebAssembly reproduction");

for (const invalid of [
    { environment: 9 },
    { quantity: 0 },
    { side: 2 },
    { participation: 1.5 },
    { startMinute: 330, endMinute: 60 },
    { adaptiveId: 999 },
    { seed: -1 },
    { seed: 4294967296 }
]) {
    assert.throws(
        () => engine.simulate(invalid),
        RangeError
    );
}

console.log("PASS: JavaScript input validation");

const average = runtimes.reduce(
    (sum, value) => sum + value, 0
) / runtimes.length;

console.log(`\nValidated scenarios: ${count}`);
console.log(`Strategy evaluations: ${count * 5}`);
console.log(`Mean simulation latency: ${average.toFixed(3)} ms`);

console.log("\nPASS: WEBASSEMBLY INTEGRATION COMPLETE");
