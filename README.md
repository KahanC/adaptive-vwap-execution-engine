# Adaptive VWAP Execution Engine

**Causal execution optimization, market microstructure simulation and statistical evaluation in C++17.**

![C++](https://img.shields.io/badge/C%2B%2B-17-00599C)
![Python](https://img.shields.io/badge/Python-3.11-3776AB)
![CMake](https://img.shields.io/badge/Build-CMake-064F8C)
![Research](https://img.shields.io/badge/Research-Frozen%20Protocol-334155)
![Tests](https://img.shields.io/badge/Local%20Tests-61%20Passing-15803D)
![License](https://img.shields.io/badge/License-MIT-64748B)

An execution research platform investigating how causal,
liquidity-aware scheduling and dynamic inventory control
can improve the trade-off between implementation shortfall,
order completion and execution tail risk.

The platform combines a C++17 execution engine, stochastic
market microstructure simulation, parallel Monte Carlo
experimentation and a Python statistical research pipeline.

Rather than optimizing execution cost in isolation, the
research investigates the consequences of incomplete
execution, liquidity constraints and adverse market regimes.

[Research findings](research/RESEARCH_FINDINGS.md) |
[Methodology](docs/METHODOLOGY.md) |
[Architecture](docs/ARCHITECTURE.md) |
[Reproducibility](docs/REPRODUCIBILITY.md)

---

## Research highlights

<table>
<tr>
<td align="center" width="33%">
<h2>1.1M</h2>
Held-out strategy evaluations
</td>
<td align="center" width="33%">
<h2>50,000</h2>
Held-out synthetic market paths
</td>
<td align="center" width="33%">
<h2>246</h2>
Adaptive candidate IDs explored
</td>
</tr>
<tr>
<td align="center">
<h2>10.85%</h2>
Lower composite execution objective
</td>
<td align="center">
<h2>97.27%</h2>
Less avoidable unexecuted inventory
</td>
<td align="center">
<h2>17.06%</h2>
Lower mean stratified CVaR
</td>
</tr>
</table>

The optimized causal strategy improves inventory management
and upper-tail execution risk relative to conventional VWAP,
while accepting a modest increase in mean implementation
shortfall.

All reported improvements are measured under a frozen
synthetic research protocol, not live-market trading.

<p align="center">
<img src="figures/held_out_performance_overview.svg"
     width="100%"
     alt="Held-out execution performance across representative strategies">
</p>

---

## 1. Research question

Conventional VWAP distributes a parent order according
to an expected intraday volume profile. However, realized
liquidity, volatility and executable capacity can diverge
substantially from that profile.

An execution policy that minimizes immediate trading
costs may defer too much inventory, leaving the order
exposed to terminal price movements and incomplete execution.

This project investigates three questions:

- Can causal adaptation improve execution outcomes without
  access to future market information?
- Can inventory feedback and progressive urgency reduce
  avoidable residual inventory and execution tail risk?
- Do optimized policies retain their advantages on
  independent market paths and across different regimes?

The resulting framework treats execution as a constrained,
multi-objective sequential decision problem.

## 2. Held-out research results

The final experiment evaluates eleven strategies on
10,000 independent seed identifiers across five market
environments and both order directions.

The primary configuration, **ID 229**, was selected using
development data and frozen before independent validation
and held-out evaluation.

| Metric | Conventional VWAP | Optimized causal VWAP | Change |
|:---|---:|---:|---:|
| Mean implementation shortfall | 9.4914 bps | 9.8456 bps | +0.3542 bps |
| Mean completion rate | 80.9064% | 81.2471% | +0.3407 pp |
| Mean avoidable residual inventory | 175.14 shares | 4.79 shares | -97.27% |
| Mean stratified CVaR at 95% | 348.7398 bps | 289.2603 bps | -17.06% |
| Composite execution objective | 27.2786 | 24.3182 | -10.85% |

The primary strategy does not minimize every metric.
It accepts slightly higher average implementation
shortfall in exchange for materially lower avoidable
residual inventory and upper-tail execution risk.

### Statistical evidence

The held-out difference in the composite objective is

$$
\Delta J = -2.9604
$$

with a paired bootstrap 95% confidence interval of

$$
[-3.0389,\;-2.8837].
$$

The one-sided bootstrap p-value is approximately 0.0005,
at the resolution of the 2,000-resample procedure.

The research also identifies three alternative
configurations, IDs 120, 55 and 52, exhibiting statistically
supported joint aggregate improvements in execution cost,
completion and tail risk in both validation and held-out
experiments.

<p align="center">
<img src="figures/held_out_statistical_inference.svg"
     width="100%"
     alt="Paired statistical inference for held-out strategy comparisons">
</p>

These results describe performance under the specified
synthetic data-generating process and research objective.
They do not establish live-market superiority.

## 3. Execution engine

The engine separates market generation, strategy decisions,
execution constraints, fill simulation and performance
measurement.

Four principal execution policies are implemented:

| Strategy | Scheduling mechanism | Future market information |
|:---|:---|:---:|
| TWAP | Time-weighted allocation | No |
| VWAP | Expected intraday volume profile | No |
| Offline adaptive VWAP | Realized liquidity and volatility adjustment | Yes |
| Causal adaptive VWAP | Observable market state and inventory feedback | No |

The offline adaptive policy is a hindsight reference,
not a deployable causal strategy or a guaranteed
performance upper bound.

### Causal scheduling

The causal strategy combines:

- Expected intraday volume allocation.
- Observable liquidity adjustment.
- Trailing volatility adjustment.
- Inventory feedback relative to the remaining schedule.
- Progressive urgency as the execution horizon approaches.
- Terminal inventory handling.
- Realized fill feedback.

A decision is made using information available at the
beginning of an interval. Realized market conditions are
then used to determine executable quantity and fill price.

This ordering prevents realized interval information from
entering the preceding execution decision.

### Execution constraints

For realized available liquidity $L_t$, traded volume
$V_t$ and maximum participation rate $\rho$, executable
capacity is bounded by

$$
C_t = \min\left(L_t,\left\lfloor\rho V_t\right\rfloor\right).
$$

Executed quantity is further constrained by requested
quantity and remaining parent-order inventory.

The simulator incorporates bid-ask spreads, per-share
transaction fees, participation limits, partial fills,
carry-forward execution for static schedules and
square-root market impact.

The relative market-impact model follows the form

$$
I_t(q) = \eta \sigma_t
\sqrt{\frac{q}{V_t}},
$$

where $\eta$ is the impact coefficient and $\sigma_t$
is interval volatility.

Impact accounting uses cumulative interval execution
to prevent artificial cost reductions through order
splitting within the same interval.

<p align="center">
<img src="figures/execution_inventory_dynamics.svg"
     width="100%"
     alt="Illustrative inventory trajectories under normal and stressed markets">
</p>

## 4. Synthetic market microstructure

The market simulator generates stochastic intraday
price paths and execution conditions.

Its components include:

- Geometric Brownian motion price dynamics.
- EWMA trailing volatility estimation.
- U-shaped intraday volume seasonality.
- Stochastic traded volume and available liquidity.
- Volatility- and liquidity-sensitive bid-ask spreads.
- Scheduled regime transitions and liquidity shocks.
- Explicit separation of decision-time and realized
  market information.

Five environments are evaluated:

| Environment | Market characteristics |
|:---|:---|
| Normal | Baseline volatility and liquidity |
| Volatile | Elevated price uncertainty |
| Illiquid | Reduced executable liquidity |
| Stressed | High volatility and impaired liquidity |
| Dynamic stress | Intraday regime transitions and liquidity shocks |

<p align="center">
<img src="figures/dynamic_stress_microstructure.svg"
     width="100%"
     alt="Synthetic dynamic stress market and microstructure conditions">
</p>

The synthetic framework provides controlled experiments
with known assumptions and reproducible random seeds.
It is not calibrated to a historical limit-order-book dataset.

## 5. Execution objectives and optimization

Implementation shortfall incorporates both executed
trading costs and the opportunity cost of remaining
inventory.

For parent quantity $Q$, arrival price $P_0$, terminal
price $P_T$, executed quantities $q_i$, execution prices
$P_i$, remaining quantity $R$, total fees $F$ and order
direction $s \in \{-1,1\}$,

$$
IS_{\mathrm{bps}}
=
\frac{10^4}{QP_0}
\left[
s\sum_i q_i(P_i-P_0)
+
sR(P_T-P_0)
+
F
\right].
$$

### Capacity-aware inventory measurement

Incomplete execution is not necessarily a strategy failure.
Market liquidity can make full completion impossible.

Given aggregate executable capacity $C$, the minimum
unavoidable residual is

$$
R_{\min}=\max(0,Q-C).
$$

Avoidable residual inventory is defined as

$$
R_{\mathrm{excess}}=R-R_{\min}.
$$

This separates policy-related underexecution from
inventory that cannot be executed under the modeled
market constraints.

### Composite research objective

The frozen selection objective combines expected
implementation shortfall, avoidable residual inventory
and upper-tail execution risk:

$$
J =
\mathbb{E}[IS_{\mathrm{bps}}]
+
100\,\mathbb{E}
\left[\frac{R_{\mathrm{excess}}}{Q}\right]
+
0.05\,\overline{\mathrm{CVaR}}_{0.95}.
$$

The CVaR term is computed within environment and
order-direction strata and then averaged.

The objective weights are illustrative research
preferences, not empirically estimated institutional
execution mandates.

### Parameter exploration

The development process explores liquidity sensitivity,
volatility sensitivity, reference liquidity, inventory
feedback and progressive urgency.

Across enhanced development and boundary refinement,
246 distinct adaptive candidate IDs and two controls
are evaluated.

The selected configuration is:

| Parameter | Value |
|:---|---:|
| Configuration ID | 229 |
| Liquidity sensitivity | 0.5 |
| Volatility sensitivity | 0 |
| Reference liquidity | 200 |
| Inventory feedback strength | 16 |
| Progressive urgency strength | 16 |
| Progressive urgency power | 0.5 |
| Minimum adjustment | 0.25 |
| Maximum adjustment | 2.0 |
| Terminal urgency | Enabled |

<p align="center">
<img src="figures/development_pareto_optimization.svg"
     width="100%"
     alt="Development-stage multi-objective Pareto optimization">
</p>

Parameter selection is based on development results only.
The tested parameter grid does not establish a global
optimum, and Pareto efficiency is descriptive rather
than a statistical guarantee.

## 6. Experimental design and statistical robustness

The research separates exploration, independent
validation and final held-out evaluation.

| Phase | Seed identifiers | Purpose |
|:---|:---|:---|
| Enhanced development and refinement | 100000-100999 | Candidate selection |
| Independent validation | 200000-204999 | Generalization assessment |
| Final held-out evaluation | 300000-309999 | Frozen performance evaluation |

The final held-out experiment comprises:

$$
10{,}000 \times 5 \times 2 \times 11
=
1{,}100{,}000
$$

strategy evaluations.

The same simulated market paths are used for matched
strategy comparisons. Buy and sell orders are evaluated
on each path.

The independent resampling unit is the seed identifier,
preserving dependence across strategies, order directions
and environments.

The statistical pipeline incorporates:

- Paired comparisons using common random numbers.
- Seed-balanced aggregation.
- Empirical upper-tail CVaR estimation.
- Paired bootstrap confidence intervals.
- Holm multiple-testing correction.
- Joint statistical dominance tests.
- Regime-specific robustness analysis.
- Matched policy-component ablations.

### Regime dependence

The primary optimized policy produces its largest
composite-objective improvement in dynamic stress,
followed by volatile markets.

Its advantage is substantially smaller in illiquid
and stressed environments, where executable capacity
can dominate scheduling decisions.

<p align="center">
<img src="figures/held_out_regime_robustness.svg"
     width="100%"
     alt="Regime-specific robustness of optimized execution policies">
</p>

Aggregate statistical dominance should not be interpreted
as superiority in every environment or on every order.

The frozen protocol, candidate shortlist and original
research results are retained in the repository:

- [Validation protocol](research/validation_protocol.json)
- [Frozen candidate shortlist](research/frozen_shortlist.csv)
- [Detailed research findings](research/RESEARCH_FINDINGS.md)
- [Research archive](research/archive/)
- [Dataset fingerprints](research/archive/dataset_checksums.json)

## 7. Computational performance

The Monte Carlo engine uses deterministic task indexing,
parallel market-path evaluation and preallocated result
storage.

Independent workers evaluate market paths while preserving
the canonical output order. Serial and parallel executions
were verified to produce identical observation CSVs
under the same local toolchain.

### Local parallel scaling benchmark

Measured on an Apple M1 MacBook Air using a Release build,
with 5,000 market paths and 40,000 strategy evaluations
per run:

| Workers | Simulation time | Evaluations/sec | Speedup |
|---:|---:|---:|---:|
| 1 | 2.165 s | 18,477 | 1.00x |
| 2 | 1.079 s | 37,074 | 2.01x |
| 4 | 0.575 s | 69,540 | 3.76x |
| 8 | 0.499 s | 80,174 | 4.34x |

Four workers achieved approximately 94% parallel efficiency
relative to the single-worker baseline.

The full frozen held-out experiment completed simulation
and observation export in approximately **18.25 seconds**
on the same local machine using four workers.

These are local research-throughput measurements, not
exchange connectivity, order-routing or production
low-latency benchmarks.

## 8. Software architecture

```mermaid
flowchart TD
    A[Experiment configuration] --> B[Synthetic market generator]
    B --> C[Decision-time market state]
    B --> D[Realized market state]
    C --> E[Execution strategy]
    E --> F[Requested child quantity]
    F --> G[Constrained execution simulator]
    D --> G
    G --> H[Execution fills and costs]
    H --> I[Inventory feedback]
    I --> E
    H --> J[Benchmark metrics]
    J --> K[Parallel research engine]
    K --> L[Structured experiment datasets]
    L --> M[Python statistical analysis]
    M --> N[Research archive and figures]
```

The implementation uses modular C++17 components for
market generation, execution policies, constraint
enforcement, metrics and parallel experimentation.

The Python layer provides typed dataset preparation,
Parquet conversion, statistical estimation, hypothesis
testing and scientific visualization.

### Engineering verification

| Verification layer | Local status |
|:---|:---|
| C++ unit and integration tests | 28 passing |
| Python regression tests | 33 passing |
| Serial/parallel observation consistency | Verified |
| Archived research checksums | 27 verified |
| Historical source fingerprints | 44 authenticated |
| Publication assets | 33 preserved |

GitHub Actions workflows define Linux and macOS C++
builds, Python regression testing, integration checks
and research-provenance validation.

Hosted workflow results are pending repository publication.

See [Software architecture](docs/ARCHITECTURE.md)
for implementation details and component interfaces.

## 9. Quick start

### Requirements

- C++17-compatible compiler.
- CMake.
- Python 3.11 for statistical analysis and visualization.
- Git.

### Build the engine

From the repository root:

```bash
cmake -S . -B build-release \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=ON

cmake --build build-release --parallel 4

ctest --test-dir build-release --output-on-failure
```

### Configure the research environment

```bash
python3.11 -m venv .venv-research
source .venv-research/bin/activate

python -m pip install --upgrade pip
python -m pip install -r research/requirements-lock.txt

python -m pip check
python -m pytest -q
```

### Run a small Monte Carlo experiment

```bash
./build-release/monte_carlo_engine \
    --seeds 32 \
    --first-seed 900000 \
    --workers 4 \
    --output-dir results/quickstart
```

Validate the generated experiment:

```bash
python scripts/validate_monte_carlo.py results/quickstart
```

Prepare the research dataset and baseline summaries:

```bash
python research/analyze_baseline.py results/quickstart
```

Experiment executables reject existing output directories
to protect previously generated research data.

### Regenerate the main research figure

The primary held-out performance overview can be
regenerated directly from archived summaries:

```bash
python -m research.visualization.plot_overview
```

Verify SVG integrity:

```bash
python scripts/normalize_svg.py --check
```

Figure regeneration overwrites the corresponding
publication assets.

For full experiment commands, dataset requirements and
reproduction limitations, see the
[Reproducibility guide](docs/REPRODUCIBILITY.md).

## 10. Repository structure

```text
adaptive-vwap-execution-engine/
├── include/execution/       # Execution and simulation components
├── src/                     # Executable entry points
├── tests/                   # C++ verification
├── research/
│   ├── archive/             # Frozen research summaries
│   ├── tests/               # Statistical regression tests
│   ├── visualization/       # Scientific plotting pipeline
│   ├── data.py              # Dataset preparation
│   ├── estimators.py        # Statistical estimators
│   ├── requirements.txt    # Research dependencies
│   ├── requirements-lock.txt # Pinned dependencies
│   └── RESEARCH_FINDINGS.md # Detailed research conclusions
├── scripts/                 # Independent validation utilities
├── figures/                 # PNG, PDF and SVG research assets
├── docs/
│   ├── ARCHITECTURE.md
│   ├── METHODOLOGY.md
│   └── REPRODUCIBILITY.md
├── .github/workflows/       # Continuous integration
└── CMakeLists.txt
```

### Technical documentation

| Document | Scope |
|:---|:---|
| [Research methodology](docs/METHODOLOGY.md) | Mathematical models, execution mechanics, experimental design and statistical estimators |
| [Software architecture](docs/ARCHITECTURE.md) | Component boundaries, execution lifecycle, data flow and parallel research infrastructure |
| [Reproducibility guide](docs/REPRODUCIBILITY.md) | Environment setup, experiment commands, integrity verification and figure regeneration |
| [Research findings](research/RESEARCH_FINDINGS.md) | Frozen results, statistical evidence and interpretation |
| [Publication figures](figures/) | Eleven research figures in raster and vector formats |

## 11. Limitations and future research

The project is a controlled quantitative execution
research environment, not a production trading system.

Important limitations include:

- Synthetic market dynamics rather than historical
  tick-level or limit-order-book calibration.
- Simplified interval-level execution and market impact.
- No explicit exchange queue-position, latency or
  order-book replenishment model.
- Illustrative execution-objective weights.
- Finite parameter-grid exploration.
- Equal-weight aggregation across modeled environments.
- No guarantee of performance outside the simulated
  data-generating process.

The original boundary-refinement summaries are archived,
but their complete aggregation procedure is not packaged
as a standalone tracked analysis script.

Raw observation datasets are excluded from version
control because of their size. Frozen summaries,
dataset fingerprints, experiment configurations and
source provenance are retained.

Potential extensions include historical market-data
calibration, event-driven limit-order-book simulation,
alternative impact models, constrained stochastic control
and execution policies that adapt to changing market regimes.

---

**Research focus:** Quantitative execution, market microstructure,
stochastic simulation, statistical inference and high-performance
research engineering.

## License

Released under the [MIT License](LICENSE).
