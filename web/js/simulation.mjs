export const ENVIRONMENTS = Object.freeze([
    "Normal",
    "Volatile",
    "Illiquid",
    "Stressed",
    "Dynamic stress"
]);

export const CONFIGURATIONS = Object.freeze([
    -2, 65, 192, 229, 217,
    247, 120, 117, 55, 52
]);

export const DEFAULT_INPUTS = Object.freeze({
    environment: 4,
    seed: 42,
    quantity: 50000,
    side: 0,
    participation: 0.20,
    startMinute: 60,
    endMinute: 330,
    adaptiveId: 229
});

function validateInputs(input) {
    const integer = (value, min, max) =>
        Number.isInteger(value) &&
        value >= min &&
        value <= max;

    if (!integer(input.environment, 0, 4))
        throw new RangeError("Invalid market environment");

    if (!integer(input.seed, 0, 4294967295))
        throw new RangeError("Invalid random seed");

    if (!integer(input.quantity, 1000, 250000))
        throw new RangeError("Invalid parent order quantity");

    if (!integer(input.side, 0, 1))
        throw new RangeError("Invalid order direction");

    if (!Number.isFinite(input.participation) ||
        input.participation < 0.01 ||
        input.participation > 1)
        throw new RangeError("Invalid participation rate");

    if (!integer(input.startMinute, 0, 389) ||
        !integer(input.endMinute, 1, 390) ||
        input.startMinute >= input.endMinute)
        throw new RangeError("Invalid execution horizon");

    if (!CONFIGURATIONS.includes(input.adaptiveId))
        throw new RangeError("Unknown adaptive configuration");
}

export class ExecutionEngine {
    #module = null;
    #simulate = null;
    #initialization = null;

    constructor(moduleFactory, moduleOptions = {}) {
        this.moduleFactory = moduleFactory;
        this.moduleOptions = moduleOptions;
    }

    async initialize() {
        if (this.#simulate)
            return this;

        if (!this.#initialization) {
            this.#initialization = this.#load().catch(error => {
                this.#initialization = null;
                throw error;
            });
        }

        return this.#initialization;
    }

    async #load() {
        this.#module = await this.moduleFactory(
            this.moduleOptions
        );

        this.#simulate = this.#module.cwrap(
            "simulate_execution",
            "string",
            Array(8).fill("number")
        );

        return this;
    }

    get ready() {
        return this.#simulate !== null;
    }

    simulate(overrides = {}) {
        if (!this.ready)
            throw new Error("Execution engine not initialized");

        const input = {
            ...DEFAULT_INPUTS,
            ...overrides
        };

        validateInputs(input);

        const started = performance.now();

        const raw = this.#simulate(
            input.environment,
            input.seed,
            input.quantity,
            input.side,
            input.participation,
            input.startMinute,
            input.endMinute,
            input.adaptiveId
        );

        const result = JSON.parse(raw);

        if (!result.ok)
            throw new Error(
                result.error || "Simulation failed"
            );

        if (result.schema_version !== 1)
            throw new Error("Unsupported simulation schema");

        if (!Array.isArray(result.market) ||
            !Array.isArray(result.strategies) ||
            result.strategies.length !== 5)
            throw new Error("Invalid simulation response");

        return {
            ...result,
            runtime_ms: performance.now() - started
        };
    }
}
