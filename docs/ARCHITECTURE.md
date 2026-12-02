# Software Architecture

## 1. Architectural overview

The execution research framework separates market simulation,
execution-policy decisions, constrained order execution,
financial benchmarking and statistical analysis.

The computational engine is implemented in C++17.
Python provides independent validation, statistical inference
and scientific visualization.

```mermaid
flowchart TD
    A[Experiment configuration] --> B[Synthetic market generator]
    B --> C[Historical volume profile]
    B --> D[Decision-time market state]
    B --> E[Realized market state]
    C --> F[Execution policies]
    D --> F
    F --> G[Requested execution]
    G --> H[Constrained execution simulator]
    E --> H
    H --> I[Execution fills]
    I --> J[Inventory feedback]
    J --> F
    I --> K[Financial benchmarking]
    K --> L[Monte Carlo datasets]
    L --> M[Independent Python validation]
    M --> N[Statistical inference]
    N --> O[Scientific visualization]
```

## 2. Design principles

- Explicit separation of observable and realized market state.
- Deterministic execution under fixed inputs.
- Independent validation of financial calculations.
- Shared market paths for matched strategy comparisons.
- Inventory conservation throughout execution.
- Separation of research configuration from execution logic.
- Reproducible experimental selection and evaluation.

## 3. Repository organization

| Component | Responsibility |
|---|---|
| `include/execution/` | Execution models and research engine |
| `src/` | Executable entry points |
| `tests/` | C++ regression and invariant tests |
| `scripts/` | Independent validation and publication utilities |
| `research/` | Statistical analysis and experimental protocols |
| `research/tests/` | Python statistical regression tests |
| `research/archive/` | Archived research summaries |
| `research/visualization/` | Scientific visualization pipeline |
| `figures/` | Publication-ready figures |
| `docs/` | Technical documentation |
| `.github/workflows/` | Continuous integration |

## 4. Execution engine

### 4.1 Domain models

The foundational domain layer represents parent orders,
child orders, market snapshots, execution schedules
and realized fills.

These components enforce quantity, timestamp and price
invariants before downstream calculations.

| Header | Responsibility |
|---|---|
| `order.hpp` | Parent and child order representation |
| `market.hpp` | Market snapshot representation |
| `market_sequence.hpp` | Temporal consistency |
| `schedule.hpp` | Execution schedule validation |
| `fill.hpp` | Realized execution fills |

### 4.2 Execution policies

Four benchmark policies are supported:

| Policy | Decision mechanism |
|---|---|
| TWAP | Approximately uniform time allocation |
| VWAP | Historical volume-profile allocation |
| Offline Adaptive VWAP | Realized liquidity and volatility adjustment |
| Causal Adaptive VWAP | Observable market state and inventory feedback |

The offline adaptive policy is explicitly identified
as a hindsight-informed comparator.

The causal adaptive policy maintains execution state
and updates its requested quantity following realized fills.

The enhanced policy incorporates cumulative inventory-deficit
feedback and progressive execution urgency.

See [Mathematical Methodology](METHODOLOGY.md)
for the corresponding mathematical specification.

## 5. Causal execution lifecycle

```mermaid
sequenceDiagram
    participant M as Market environment
    participant P as Execution policy
    participant S as Execution simulator
    M->>P: Observable market snapshot
    P->>S: Requested quantity
    M->>S: Realized interval conditions
    S->>S: Apply capacity and market impact
    S->>P: Realized execution feedback
    P->>P: Update remaining inventory
    Note over M,P: Advance to next interval
```

The decision-time market snapshot is distinct from
the subsequently realized market snapshot.

This prevents the policy from directly observing future
interval volume, liquidity or price movements.

The causal policy enforces a request-feedback lifecycle.
Execution feedback must correspond to the outstanding
request before the policy advances to the next interval.

## 6. Execution constraints

The simulator applies:

- Maximum market participation.
- Realized executable liquidity.
- Remaining parent-order inventory.
- Adverse bid-ask execution prices.
- Temporary square-root market impact.
- Per-share transaction fees.

Static execution schedules can carry unfilled scheduled
inventory into subsequent intervals.

The causal execution policy instead recalculates requests
from its updated remaining inventory.

The impact model accounts for cumulative execution within
an interval, avoiding artificial reductions in modeled
impact through child-order splitting.

## 7. Synthetic market generation

The market generator combines stochastic price dynamics
with time-varying market microstructure.

```mermaid
flowchart LR
    A[Seeded random engine] --> B[Price dynamics]
    A --> C[Volume innovations]
    A --> D[Liquidity innovations]
    E[Market regime] --> B
    E --> C
    E --> D
    F[Historical volume profile] --> C
    B --> G[Volatility estimation]
    C --> H[Executable liquidity]
    D --> H
    G --> I[Bid-ask spread]
    H --> I
    I --> J[Market snapshots]
    B --> J
    C --> J
    H --> J
```

The simulation supports five research environments:

- Normal.
- Volatile.
- Illiquid.
- Stressed.
- Dynamic stress.

Dynamic stress combines regime transitions with
temporary liquidity shocks.

The simulated market path is exogenous to the execution
policy. Temporary transaction impact affects execution
prices without permanently changing the market trajectory.

## 8. Unified financial benchmarking

All benchmark strategies operate under a common parent
order, execution horizon and simulated market path.

The benchmarking layer calculates:

- Executed quantity and residual inventory.
- Completion rate.
- Average execution price.
- Arrival-price slippage.
- Market VWAP proxy slippage.
- Transaction fees.
- Executed implementation shortfall.
- Residual opportunity cost.
- Total implementation shortfall.

Including residual opportunity cost prevents the evaluation
from considering only successfully executed inventory.

Capacity-adjusted residual inventory is subsequently
derived in the research pipeline.

## 9. Parallel Monte Carlo architecture

The Monte Carlo engine partitions work into independent
market-path evaluation tasks.

Each task is identified by a market environment and seed.

Within a task, the generated market path is reused
across benchmark strategies and trade directions.

```mermaid
flowchart TD
    A[Experiment configuration] --> B[Task inventory]
    B --> C[Atomic task dispatcher]
    C --> D[Worker 1]
    C --> E[Worker 2]
    C --> F[Worker 3]
    C --> G[Worker 4]
    D --> H[Preallocated result storage]
    E --> H
    F --> H
    G --> H
    H --> I[Deterministically ordered results]
    I --> J[CSV export]
```

Workers claim independent tasks through an atomic dispatcher.

Result storage is preallocated, with tasks writing
to disjoint result positions.

This avoids concurrent mutation of shared result records
and preserves deterministic output ordering.

Worker failures are propagated to the controlling thread.

### 9.1 Reproducibility

Serial and parallel executions have been verified
to produce byte-identical result CSV files under
the same local toolchain and experimental configuration.

Exact stochastic reproducibility across different
standard-library implementations is not guaranteed.

### 9.2 Measured computational performance

The following measurements were obtained during the
development profiling experiment using an Apple M1 system.

| Workers | Evaluations per second | Speedup |
|---:|---:|---:|
| 1 | 18,477 | 1.00x |
| 2 | 37,074 | 2.01x |
| 4 | 69,540 | 3.76x |
| 8 | 80,174 | 4.34x |

Each profiling run evaluated 40,000 strategy observations.

Four workers provided a practical balance between
throughput and parallel efficiency on the tested hardware.

These are hardware-specific development measurements,
not universal performance guarantees.

## 10. Research executables

| Executable | Purpose |
|---|---|
| `execution_engine` | Individual execution experiments |
| `monte_carlo_engine` | Parallel baseline strategy evaluation |
| `parameter_sweep` | Initial adaptive parameter exploration |
| `enhanced_parameter_sweep` | Enhanced policy research and evaluation |
| `trajectory_export` | Detailed execution trajectory datasets |

All five executables are registered as CMake targets.

Production-only builds exclude regression-test executables.

## 11. Python research pipeline

The analytical layer operates independently of the
C++ execution implementation.

```mermaid
flowchart LR
    A[Raw CSV] --> B[Independent validation]
    B --> C[Typed research dataset]
    C --> D[Derived execution metrics]
    D --> E[Distribution analysis]
    D --> F[Paired inference]
    D --> G[Tail-risk analysis]
    D --> H[Completion analysis]
    E --> I[Research summaries]
    F --> I
    G --> I
    H --> I
    I --> J[Publication figures]
```

The pipeline supports:

- Explicit dataset schemas and numerical validation.
- Inventory and capacity reconciliation.
- Independent financial metric reconstruction.
- Compressed Parquet research datasets.
- Matched strategy comparisons.
- Paired bootstrap inference.
- Multiple-testing correction.
- Completion-penalty sensitivity analysis.
- Multi-objective parameter comparisons.

The final held-out evaluation uses a frozen candidate
shortlist and predefined statistical protocol.

## 12. Scientific visualization

The visualization suite separates development diagnostics
from final held-out performance analysis.

Eleven figures are provided in three formats:

| Format | Intended use |
|---|---|
| PNG | GitHub previews and presentations |
| PDF | Research reports and print |
| SVG | Scalable publication graphics |

The visualization layer does not participate in
execution decisions or parameter selection.

## 13. Validation architecture

The project employs multiple validation layers.

| Layer | Coverage |
|---|---|
| C++ regression | 28 registered CTest tests |
| Python regression | 33 statistical and validation tests |
| Synthetic integration | Independent market and execution reconciliation |
| Monte Carlo integration | Dataset and financial invariant validation |
| Parallel reproducibility | Byte-identical result comparison |
| Research provenance | 44 historical source fingerprints |
| Publication integrity | SVG parsing and whitespace validation |

The original frozen research manifest remains preserved.

Two reviewed post-freeze changes are separately documented:
a build-system modification and a whitespace-only correction.

## 14. Continuous integration

The GitHub Actions workflow is configured to perform:

- Linux and macOS C++ builds.
- Debug and Release regression testing.
- Python dependency and regression validation.
- Production-only build verification.
- Synthetic baseline and stress integration tests.
- Serial and parallel Monte Carlo comparisons.
- Frozen research provenance verification.
- Repository and publication asset checks.

Local validation has passed. Hosted cross-platform
execution must be verified after repository publication.

CI smoke tests use a separate seed population and do
not repeat full-scale parameter optimization.

## 15. Architectural limitations

This framework is a synthetic execution research engine,
not a production exchange-connected execution system.

It does not implement live market-data connectivity,
exchange gateways, order-book queue simulation,
network latency modeling or persistent market impact.

The architecture prioritizes experimental control,
causal correctness, numerical validation and reproducibility.

## Related documentation

- [Mathematical methodology](METHODOLOGY.md)
- [Research findings](../research/RESEARCH_FINDINGS.md)
- [Build configuration](../CMakeLists.txt)
- [Continuous integration](../.github/workflows/ci.yml)
- [Research provenance](../research/post_freeze_changes.json)
